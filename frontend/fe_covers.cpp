#include "fe_covers.h"

#include <ctype.h>
#include <dirent.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#ifdef __linux__
#include <fcntl.h>
#include <spawn.h>
#include <sys/resource.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <sys/wait.h>
extern char **environ;
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

#include "fe_filter.h"
#include "fe_info.h"
#include "fe_library.h"

#ifndef FE_COVER_API
#define FE_COVER_API  "https://api.github.com/repos/libretro-thumbnails/"
#define FE_COVER_FILE "https://raw.githubusercontent.com/libretro-thumbnails/"
#endif
#ifndef FE_COVER_TMP
#define FE_COVER_TMP  "/tmp/frontend_covers/"
#endif
#ifndef FE_COVER_WAIT
#define FE_COVER_WAIT 1000 // between two batches, ms
#endif
#ifndef FE_COVER_RETRY
#define FE_COVER_RETRY 30000
#endif
#define FE_COVER_BATCH 4
#ifndef FE_COVER_FREE
#define FE_COVER_FREE  (1000LL << 20) // stays free on the card
#endif
#define FE_COVER_DAYS  14             // before asking again for what was not there
#define FE_COVER_DONE  FE_DATA "covers_checked.txt"

static const struct { const char *folder, *sources[3]; } places[] =
{
	{ "Arcade", { "MAME", "FBNeo_-_Arcade_Games" } },
	{ "3DO", { "The_3DO_Company_-_3DO" } },
	{ "AVision", { "Entex_-_Adventure_Vision" } },
	{ "Arcadia", { "Emerson_-_Arcadia_2001" } },
	{ "Atari2600", { "Atari_-_2600" } },
	{ "ATARI5200", { "Atari_-_5200" } },
	{ "ATARI7800", { "Atari_-_7800" } },
	{ "AtariLynx", { "Atari_-_Lynx" } },
	{ "Casio_PV-1000", { "Casio_-_PV-1000" } },
	{ "CD-i", { "Philips_-_CD-i" } },
	{ "ChannelF", { "Fairchild_-_Channel_F" } },
	{ "Coleco", { "Coleco_-_ColecoVision" } },
	{ "CreatiVision", { "VTech_-_CreatiVision" } },
	{ "GAMEBOY", { "Nintendo_-_Game_Boy", "Nintendo_-_Game_Boy_Color" } },
	{ "GAMEBOY2P", { "Nintendo_-_Game_Boy", "Nintendo_-_Game_Boy_Color" } },
	{ "SGB", { "Nintendo_-_Game_Boy", "Nintendo_-_Game_Boy_Color" } },
	{ "GBC", { "Nintendo_-_Game_Boy_Color" } },
	{ "GameGear", { "Sega_-_Game_Gear" } },
	{ "GameNWatch", { "Handheld_Electronic_Game" } },
	{ "GBA", { "Nintendo_-_Game_Boy_Advance" } },
	{ "GBA2P", { "Nintendo_-_Game_Boy_Advance" } },
	{ "MegaDrive", { "Sega_-_Mega_Drive_-_Genesis" } },
	{ "Genesis", { "Sega_-_Mega_Drive_-_Genesis" } },
	{ "Intellivision", { "Mattel_-_Intellivision" } },
	{ "Jaguar", { "Atari_-_Jaguar" } },
	{ "SMS", { "Sega_-_Master_System_-_Mark_III" } },
	{ "MegaCD", { "Sega_-_Mega-CD_-_Sega_CD" } },
	{ "NEOGEO", { "SNK_-_Neo_Geo", "MAME", "FBNeo_-_Arcade_Games" } },
	{ "NeoGeo-CD", { "SNK_-_Neo_Geo_CD" } },
	{ "NES", { "Nintendo_-_Nintendo_Entertainment_System" } },
	{ "N64", { "Nintendo_-_Nintendo_64" } },
	{ "ODYSSEY2", { "Magnavox_-_Odyssey2" } },
	{ "PokemonMini", { "Nintendo_-_Pokemon_Mini" } },
	{ "PSX", { "Sony_-_PlayStation" } },
	{ "S32X", { "Sega_-_32X" } },
	{ "SuperVision", { "Watara_-_Supervision" } },
	{ "Saturn", { "Sega_-_Saturn" } },
	{ "SNES", { "Nintendo_-_Super_Nintendo_Entertainment_System" } },
	{ "TGFX16", { "NEC_-_PC_Engine_-_TurboGrafx_16", "NEC_-_PC_Engine_SuperGrafx" } },
	{ "TGFX16-CD", { "NEC_-_PC_Engine_CD_-_TurboGrafx-CD" } },
	{ "VECTREX", { "GCE_-_Vectrex" } },
	{ "WonderSwan", { "Bandai_-_WonderSwan" } },
	{ "WonderSwanColor", { "Bandai_-_WonderSwan_Color" } },
};

static std::string lower(std::string s) { for (auto &c : s) c = tolower((unsigned char)c); return s; }
static std::string stem_of(const std::string &f) { const size_t n = f.find_last_of('.'); return n && n != std::string::npos ? f.substr(0, n) : f; }

static bool is_picture(const std::string &n)
{
	const size_t d = n.find_last_of('.');
	const char *e = d == std::string::npos ? "" : n.c_str() + d;
	return !strcasecmp(e, ".png") || !strcasecmp(e, ".jpg") || !strcasecmp(e, ".jpeg");
}

// --- On the card ---------------------------------------------------------------------
void FeCoverDir::read(const std::string &d)
{
	dir = d;
	exact.clear(); title.clear();
	if (DIR *h = opendir(d.c_str()))
	{
		while (struct dirent *e = readdir(h)) if (e->d_name[0] != '.' && is_picture(e->d_name)) add(e->d_name);
		closedir(h);
	}
}

void FeCoverDir::add(const std::string &file)
{
	exact[lower(stem_of(file))] = file;
	const std::string t = fe_title_of(stem_of(file));
	if (!t.empty()) title.insert({ t, file });
}

std::string FeCoverDir::find(const std::string &name) const
{
	auto i = exact.find(lower(name));
	if (i != exact.end()) return i->second;
	i = title.find(fe_title_of(name));
	return i == title.end() ? "" : i->second;
}

// --- On the server -------------------------------------------------------------------
// These cannot be in the name of a file there
static std::string safe(std::string s) { for (auto &c : s) if (strchr("&*/:`<>?\\|\"", c)) c = '_'; return lower(s); }

// "Lion King, The" and "The Lion King" are the same
static std::string title_of(std::string s)
{
	const size_t c = s.find(", The");
	if (c != std::string::npos && (c + 5 == s.size() || !isalnum((unsigned char)s[c + 5]))) s = "The " + s.substr(0, c) + s.substr(c + 5);
	return fe_title_of(s);
}

void FeCoverList::add(const std::string &file, int source)
{
	const std::string n = stem_of(file);
	const int at = (int)items.size();
	items.push_back({ file, source });
	exact.insert({ safe(n), at }); // the first source wins
	const std::string t = title_of(n);
	if (!t.empty()) title.insert({ t, at });
	// "3 Count Bout _ Fire Suplex (set 1)": the names of one game in different countries
	const std::string head = n.substr(0, n.find(" ("));
	for (size_t p = 0, e; head.find(" _ ") != std::string::npos && p < head.size(); p = e + 3)
	{
		e = std::min(head.size(), head.find(" _ ", p));
		const std::string part = title_of(head.substr(p, e - p));
		if (part.size() > 2) title.insert({ part, at });
		if (e == head.size()) break;
	}
}

static std::string region_of(const std::string &name)
{
	for (auto &i : fe_game_info(name, "", "")) if (!i.compare(0, 6, "Region")) return i.substr(8);
	return "";
}

const FeCoverList::Item *FeCoverList::find(const std::string &name) const
{
	const auto e = exact.find(safe(name));
	if (e != exact.end()) return &items[e->second];
	const auto r = title.equal_range(title_of(name));
	const std::string region = region_of(name);
	const Item *best = nullptr;
	int most = 0;
	for (auto i = r.first; i != r.second; ++i)
	{
		const Item &m = items[i->second];
		const std::string theirs = region_of(stem_of(m.file));
		int score = 100 - m.source * 2;
		if (!region.empty() && !theirs.empty())
		{
			if (region == theirs) score += 10;
			else if (theirs.find(region) != std::string::npos || region.find(theirs) != std::string::npos) score += 8;
		}
		if (theirs.find("USA") != std::string::npos || theirs.find("World") != std::string::npos) score += 5;
		else if (theirs.find("Europe") != std::string::npos) score += 4;
		for (auto *bad : { "(Beta", "(Proto", "(Demo", "(Sample", "(Hack", "(Pirate", "bootleg" }) if (strcasestr(m.file.c_str(), bad)) score -= 20;
		if (score > most) { most = score; best = &m; }
	}
	return best;
}

static void utf8(std::string &o, unsigned c)
{
	if (c < 0x80) o += (char)c;
	else if (c < 0x800) { o += (char)(0xC0 | c >> 6); o += (char)(0x80 | (c & 63)); }
	else { o += (char)(0xE0 | c >> 12); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); }
}

std::vector<std::string> fe_cover_names(const std::string &j)
{
	std::vector<std::string> o;
	for (size_t p = 0; (p = j.find("\"path\"", p)) != std::string::npos;)
	{
		p = j.find('"', j.find(':', p + 6));
		if (p == std::string::npos) break;
		std::string n;
		for (p++; p < j.size() && j[p] != '"'; p++)
		{
			if (j[p] != '\\' || p + 1 >= j.size()) { n += j[p]; continue; }
			if (j[++p] == 'u' && p + 4 < j.size()) { utf8(n, strtoul(j.substr(p + 1, 4).c_str(), 0, 16)); p += 4; }
			else n += j[p];
		}
		if (n.size() > 4 && is_picture(n)) o.push_back(n);
	}
	return o;
}

// --- The thread ----------------------------------------------------------------------
static std::mutex lock;
static std::condition_variable wake;
static std::atomic<bool> on{false}, halted{false}, leave{true}; // leave: drop what you are doing
static std::string near_folder, near_game;
static unsigned near_count = 0;
static FeCoverStatus status;
static void (*report)(const std::string&, const std::string&, const std::string&);

static void set_state(int s) { std::lock_guard<std::mutex> l(lock); status.state = s; }

FeCoverStatus fe_covers_status()
{
	std::lock_guard<std::mutex> l(lock);
	FeCoverStatus s = status;
	if (!on) s.state = FE_COVERS_OFF;
	else if (halted) s.state = FE_COVERS_PAUSED;
	return s;
}

// False: it is time to leave
static bool rest(int ms)
{
	std::unique_lock<std::mutex> l(lock);
	return !wake.wait_for(l, std::chrono::milliseconds(ms), [] { return leave.load(); });
}

struct Get { std::string url, file; int code; };

// One curl for all of them: a new connection takes this CPU longer than the picture does
static bool fetch(std::vector<Get> &all)
{
	std::string cfg = "silent\nlocation\ncompressed\nfail\ngloboff\nconnect-timeout = 15\nspeed-limit = 500\nspeed-time = 20\nwrite-out = \"%{http_code}\\n\"\n";
	for (auto *c : { "/media/fat/Scripts/.config/downloader/cacert.pem", "/etc/ssl/certs/cacert.pem" })
		if (!access(c, R_OK)) { cfg += std::string("cacert = \"") + c + "\"\n"; break; }
	for (auto &g : all) { g.code = 0; unlink(g.file.c_str()); cfg += "url = \"" + g.url + "\"\noutput = \"" + g.file + "\"\n"; }
	if (!fe_write_file(FE_COVER_TMP "get", cfg)) return false;
#ifdef __linux__
	const char *arg[] = { "curl", "-K", FE_COVER_TMP "get", nullptr };
	posix_spawn_file_actions_t a;
	posix_spawn_file_actions_init(&a);
	posix_spawn_file_actions_addopen(&a, 0, "/dev/null", O_RDONLY, 0);
	posix_spawn_file_actions_addopen(&a, 1, FE_COVER_TMP "codes", O_WRONLY | O_CREAT | O_TRUNC, 0644);
	posix_spawn_file_actions_addopen(&a, 2, "/dev/null", O_WRONLY, 0);
	pid_t pid = 0;
	const int bad = posix_spawnp(&pid, arg[0], &a, nullptr, (char**)arg, environ);
	posix_spawn_file_actions_destroy(&a);
	if (bad) return false;
	setpriority(PRIO_PROCESS, pid, 15);
	fe_write_file(FE_COVER_TMP "pid", std::to_string(pid));
	while (true)
	{
		const pid_t r = waitpid(pid, nullptr, WNOHANG);
		if (r == pid || (r < 0 && errno != EINTR)) break;
		if (leave) { kill(pid, SIGKILL); waitpid(pid, nullptr, 0); break; }
		usleep(50000);
	}
	unlink(FE_COVER_TMP "pid");
#else
	if (system("curl -K \"" FE_COVER_TMP "get\" > \"" FE_COVER_TMP "codes\"") < 0) return false;
#endif
	const std::string codes = fe_read_file(FE_COVER_TMP "codes");
	size_t p = 0;
	for (auto &g : all)
	{
		if (p >= codes.size()) break;
		g.code = atoi(codes.c_str() + p);
		p = codes.find('\n', p);
		if (p == std::string::npos) break;
		p++;
	}
	return !leave;
}

void fe_covers_stop_old()
{
#ifdef __linux__
	const int pid = atoi(fe_read_file(FE_COVER_TMP "pid", 32).c_str());
	if (pid <= 1) return;
	unlink(FE_COVER_TMP "pid");
	if (!fe_read_file("/proc/" + std::to_string(pid) + "/comm", 32).compare(0, 4, "curl")) kill(pid, SIGKILL);
#endif
}

static std::string escaped(const std::string &s)
{
	std::string o;
	char b[4];
	for (unsigned char c : s) if (isalnum(c) || strchr("-_.~", c)) o += (char)c; else { snprintf(b, sizeof(b), "%%%02X", c); o += b; }
	return o;
}

static bool room_left()
{
#ifdef __linux__
	struct statvfs v;
	if (!statvfs(FE_DATA, &v)) return (long long)v.f_bavail * v.f_frsize > FE_COVER_FREE;
#endif
	return true;
}

static void make_dir(const std::string &d)
{
#ifdef __linux__
	mkdir(d.c_str(), 0755);
#else
	mkdir(d.c_str());
#endif
}

struct Want { std::string game, save; const FeCoverList::Item *item; };
struct Console
{
	int sys = 0;
	std::string folder;          // in covers/
	const char *const *sources = nullptr;
	FeCoverList list;
	std::vector<Want> todo;
	bool known = false;
	std::string mark;            // what is missing, when it was last asked for
};

// 0 ok, or the state that tells what is wrong
static int read_list(Console &c)
{
	for (int s = 0; s < 3 && c.sources[s]; s++)
	{
		const std::string kept = std::string(FE_COVER_TMP) + c.sources[s] + ".txt"; // until the power goes off
		std::string t = fe_read_file(kept);
		if (t.empty())
		{
			std::vector<Get> g(1);
			g[0].url = std::string(FE_COVER_API) + c.sources[s] + "/git/trees/master:Named_Boxarts";
			g[0].file = FE_COVER_TMP "list";
			if (!fetch(g)) return leave ? -1 : FE_COVERS_OFFLINE;
			if (g[0].code == 403 || g[0].code == 429 || g[0].code >= 500) return FE_COVERS_BUSY;
			if (g[0].code != 200 && g[0].code != 404) return FE_COVERS_OFFLINE;
			if (g[0].code == 200)
			{
				const std::string j = fe_read_file(g[0].file);
				if (j.size() < 3 || j.find_last_of('}') == std::string::npos) return FE_COVERS_OFFLINE;
				for (auto &n : fe_cover_names(j)) t += n + "\n";
			}
			unlink(g[0].file.c_str());
			fe_write_file(kept, t.empty() ? "\n" : t);
		}
		for (size_t p = 0, e; (e = t.find('\n', p)) != std::string::npos; p = e + 1) if (e > p) c.list.add(t.substr(p, e - p), s);
	}
	return 0;
}

static std::map<std::string, std::string> marks()
{
	std::map<std::string, std::string> m;
	const std::string t = fe_read_file(FE_COVER_DONE);
	for (size_t p = 0, e; (e = t.find('\n', p)) != std::string::npos; p = e + 1)
	{
		const std::string l = t.substr(p, e - p);
		const size_t a = l.find('\t');
		if (a != std::string::npos) m[l.substr(0, a)] = l.substr(a + 1);
	}
	return m;
}

static void set_mark(const Console &c)
{
	auto m = marks();
	m[c.folder] = c.mark + "\t" + std::to_string((long long)time(0));
	std::string t;
	for (auto &i : m) t += i.first + "\t" + i.second + "\n";
	fe_write_file(FE_COVER_DONE, t);
}

static bool asked_lately(const Console &c)
{
	const auto m = marks();
	const auto i = m.find(c.folder);
	if (i == m.end()) return false;
	const size_t a = i->second.find('\t');
	if (a == std::string::npos || i->second.substr(0, a) != c.mark) return false;
	const long long then = atoll(i->second.c_str() + a + 1), now = (long long)time(0);
	return now < then + FE_COVER_DAYS * 86400LL; // also while the clock is not set
}

// What the card lacks and the server has. 0 ok, or what is wrong
static int look(Console &c, const std::string &root, const FeLibrary &lib)
{
	FeCoverDir have;
	have.read(FE_COVERS + c.folder);
	std::map<std::string, FeRaw> arcade;
	if (c.sys < 0) arcade = fe_arcade_info(root, lib, &leave, nullptr);
	if (leave) return -1;
	struct Missing { std::string game, save, name; };
	std::vector<Missing> missing;
	uint32_t hash = 2166136261u;
	for (auto &g : lib.games)
	{
		if (g.sys != c.sys || !have.find(g.base).empty()) continue;
		std::string save = g.base;
		if (c.sys < 0)
		{
			auto a = arcade.find(g.path);
			if (a != arcade.end() && !a->second.set.empty()) save = a->second.set; // how arcade covers are named
			if (!have.find(save).empty()) continue;
		}
		missing.push_back({ g.base, save, g.name });
		for (unsigned char ch : g.base + "\n") hash = (hash ^ ch) * 16777619u;
	}
	c.mark = std::to_string(hash);
	c.known = true;
	if (missing.empty() || asked_lately(c)) return 0;
	const int bad = read_list(c);
	if (bad) { c.known = false; c.list = FeCoverList(); return bad; }
	std::map<const FeCoverList::Item*, std::string> taken;
	for (auto &m : missing)
	{
		const FeCoverList::Item *i = c.list.find(m.name);
		if (!i && m.name != m.game) i = c.list.find(m.game);
		if (!i) continue;
		const std::string title = fe_title_of(m.save);
		auto t = taken.insert({ i, title });
		if (!t.second && t.first->second == title) continue; // another version of this game will show the same file
		c.todo.push_back({ m.game, m.save, i });
	}
	if (c.todo.empty()) set_mark(c);
	return 0;
}

static bool whole_png(const std::string &d) { return d.size() > 64 && !d.compare(0, 4, "\x89PNG") && d.find("IEND", d.size() - 32) != std::string::npos; }

// 0 ok, or what is wrong
static int load_some(Console &c)
{
	{
		std::lock_guard<std::mutex> l(lock);
		// on from the game on screen, as this is where the player is looking
		if (near_folder == c.folder && !near_game.empty())
			for (size_t i = 1; i < c.todo.size(); i++) if (!strcasecmp(c.todo[i].game.c_str(), near_game.c_str())) { std::rotate(c.todo.begin(), c.todo.begin() + i, c.todo.end()); break; }
	}
	const std::string dir = FE_COVERS + c.folder + "/";
	make_dir(FE_COVERS);
	make_dir(dir);
	std::vector<Want> now(c.todo.begin(), c.todo.begin() + std::min(c.todo.size(), (size_t)FE_COVER_BATCH));
	std::vector<Get> g(now.size());
	const auto address = [&](const std::string &file, int source) { return std::string(FE_COVER_FILE) + c.sources[source] + "/master/Named_Boxarts/" + escaped(file); };
	for (size_t i = 0; i < now.size(); i++) g[i] = { address(now[i].item->file, now[i].item->source), dir + ".new" + std::to_string(i), 0 };
	int bad = 0;
	bool ok = fetch(g);
	for (int turn = 0; turn < 2 && ok; turn++) // some are links: they hold the name of another one
	{
		std::vector<Get> more;
		for (size_t i = 0; i < g.size(); i++)
		{
			if (g[i].code != 200) continue;
			std::string t = fe_read_file(g[i].file, 1024);
			if (t.size() > 512 || t.size() < 5 || !is_picture(t)) continue;
			t.erase(0, t.find_last_of('/') == std::string::npos ? 0 : t.find_last_of('/') + 1);
			more.push_back({ address(t, now[i].item->source), g[i].file, 0 });
		}
		if (more.empty()) break;
		ok = fetch(more);
		for (auto &m : more) for (auto &o : g) if (o.file == m.file) o.code = m.code;
	}
	size_t handled = 0;
	for (size_t i = 0; i < g.size() && !bad; i++)
	{
		if (g[i].code == 403 || g[i].code == 429 || g[i].code >= 500) bad = FE_COVERS_BUSY;
		else if (!g[i].code) bad = leave ? -1 : FE_COVERS_OFFLINE;
		else if (g[i].code == 200 && whole_png(fe_read_file(g[i].file)))
		{
			const std::string to = dir + now[i].save + ".png";
			if (access(to.c_str(), F_OK) && !rename(g[i].file.c_str(), to.c_str()))
			{
				{ std::lock_guard<std::mutex> l(lock); status.got++; }
				if (report) report(c.folder, now[i].game, now[i].save + ".png");
			}
		}
		else if (g[i].code == 200 && fe_read_file(g[i].file, 1024).empty()) bad = FE_COVERS_OFFLINE;
		if (!bad) handled = i + 1; // one try each
	}
	for (auto &i : g) unlink(i.file.c_str());
	c.todo.erase(c.todo.begin(), c.todo.begin() + handled);
	if (!bad && c.todo.empty()) c.known = false; // look again: other versions may be content with these, then note what is left
	return bad;
}

static void covers_thread(std::string root)
{
	cpu_set_t set; CPU_ZERO(&set); CPU_SET(0, &set); // the main loop has core 1
	pthread_setaffinity_np(pthread_self(), sizeof(set), &set);
#ifdef __linux__
	setpriority(PRIO_PROCESS, syscall(SYS_gettid), 15);
#endif
	std::shared_ptr<const FeLibrary> lib;
	std::vector<Console> all;
	std::map<int, int> rounds;
	while (true)
	{
		{ std::unique_lock<std::mutex> l(lock); wake.wait(l, [] { return on && !halted; }); leave = false; }
		if (lib != fe_library())
		{
			lib = fe_library();
			all.clear();
			rounds.clear();
			for (auto &p : places)
			{
				int sys = -2;
				if (!strcmp(p.folder, "Arcade")) sys = -1;
				else for (int i = 0; i < (int)(sizeof(fe_systems) / sizeof(*fe_systems)); i++) if (!strcmp(fe_systems[i].folder, p.folder)) sys = i;
				if (sys < -1 || !(sys < 0 ? lib->count.back() : lib->count[sys])) continue;
				Console c;
				c.sys = sys;
				c.folder = sys < 0 ? "Mame" : p.folder;
				c.sources = p.sources;
				all.push_back(std::move(c));
			}
		}
		if (!lib) { set_state(FE_COVERS_LOOKING); rest(1000); continue; }
		std::string first;
		unsigned count;
		{ std::lock_guard<std::mutex> l(lock); first = near_folder; count = near_count; }
		Console *c = nullptr;
		for (auto &i : all) if ((!i.known || !i.todo.empty()) && (!c || i.folder == first)) c = &i;
		if (!c)
		{
			set_state(FE_COVERS_DONE);
			std::unique_lock<std::mutex> l(lock);
			wake.wait_for(l, std::chrono::seconds(10), [] { return leave.load(); });
			continue;
		}
		int bad = 0;
		if (!room_left()) bad = FE_COVERS_FULL;
		else if (!c->known)
		{
			{ std::lock_guard<std::mutex> l(lock); status.sys = c->sys; status.left = 0; status.state = FE_COVERS_LOOKING; }
			c->todo.clear();
			c->list = FeCoverList();
			if (rounds[c->sys]++ > 3) c->known = true; // files that cannot be saved
			else bad = look(*c, root, *lib);
			rest(200);
		}
		else
		{
			{ std::lock_guard<std::mutex> l(lock); status.sys = c->sys; status.left = (int)c->todo.size(); status.state = FE_COVERS_LOADING; }
			bad = load_some(*c);
			{ std::lock_guard<std::mutex> l(lock); status.left = (int)c->todo.size(); }
			if (!bad)
			{
				std::unique_lock<std::mutex> l(lock);
				wake.wait_for(l, std::chrono::milliseconds(FE_COVER_WAIT), [&] { return leave || near_count != count; });
			}
		}
		if (bad > 0)
		{
			set_state(bad);
			rest(bad == FE_COVERS_BUSY ? 15 * 60000 : FE_COVER_RETRY);
		}
	}
}

void fe_covers_start(const std::string &root, void (*got)(const std::string&, const std::string&, const std::string&))
{
	report = got;
	make_dir(FE_COVER_TMP);
	std::thread(covers_thread, root).detach();
}

static void changed(std::atomic<bool> &what, bool v)
{
	if (what == v) return; // the usual case, on every pass of the main loop
	{
		std::lock_guard<std::mutex> l(lock);
		what = v;
		if (!on || halted) leave = true;
	}
	wake.notify_all();
}

void fe_covers_set(bool v) { changed(on, v); }
void fe_covers_pause(bool v) { changed(halted, v); }

void fe_covers_near(const std::string &folder, const std::string &game)
{
	{
		std::lock_guard<std::mutex> l(lock);
		if (near_folder == folder && near_game == game) return;
		near_folder = folder;
		near_game = game;
		near_count++;
	}
	wake.notify_all();
}
