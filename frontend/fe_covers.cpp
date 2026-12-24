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
#include <set>
#include <thread>

#include "fe_info.h"
#include "fe_library.h"

#ifndef FE_COVER_API
#define FE_COVER_API  "https://api.github.com/repos/libretro-thumbnails/"
#define FE_COVER_FILE "https://raw.githubusercontent.com/libretro-thumbnails/"
#endif
#ifndef FE_COVER_TMP
#define FE_COVER_TMP  "/tmp/frontend_covers/"
#endif
#ifndef FE_COVER_RETRY
#define FE_COVER_RETRY 20 // seconds without asking after a failure
#endif
#define FE_COVER_REST  400 // the cursor stays this long on a game, ms
#ifndef FE_COVER_FREE
#define FE_COVER_FREE  (1000LL << 20) // stays free on the card
#endif
#define FE_COVER_LOG   FE_DATA "covers_downloaded.txt" // size and file, for the uninstaller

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
static std::atomic<int> kind{FE_GET_COVERS};
static std::string want_folder, want_game;
static bool want_scene = false;
static unsigned want_count = 0;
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

struct Get { std::string url, file; int code; };

// One curl for all of them: a new connection takes this CPU longer than the picture does
static std::atomic<bool> never{false};
static bool fetch(std::vector<Get> &all, const std::string &as = "", const std::atomic<bool> &leave = ::leave)
{
	const std::string tmp = FE_COVER_TMP + as; // of its own files
	std::string cfg = "silent\nlocation\ncompressed\nfail\ngloboff\nconnect-timeout = 15\nspeed-limit = 500\nspeed-time = 20\nwrite-out = \"%{http_code}\\n\"\n";
	for (auto *c : { "/media/fat/Scripts/.config/downloader/cacert.pem", "/etc/ssl/certs/cacert.pem" })
		if (!access(c, R_OK)) { cfg += std::string("cacert = \"") + c + "\"\n"; break; }
	for (auto &g : all) { g.code = 0; unlink(g.file.c_str()); cfg += "url = \"" + g.url + "\"\noutput = \"" + g.file + "\"\n"; }
	if (!as.empty()) cfg += "max-time = 30\n"; // a small one
	if (!fe_write_file(tmp + "get", cfg)) return false;
#ifdef __linux__
	const std::string get = tmp + "get", codes_file = tmp + "codes";
	const char *arg[] = { "curl", "-K", get.c_str(), nullptr };
	posix_spawn_file_actions_t a;
	posix_spawn_file_actions_init(&a);
	posix_spawn_file_actions_addopen(&a, 0, "/dev/null", O_RDONLY, 0);
	posix_spawn_file_actions_addopen(&a, 1, codes_file.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
	posix_spawn_file_actions_addopen(&a, 2, "/dev/null", O_WRONLY, 0);
	// Name servers of some providers drop a question now and then: ask again after 1 second, not 5
	static char quick[] = "RES_OPTIONS=timeout:1 attempts:5";
	std::vector<char*> env(1, quick);
	for (char **e = environ; *e; e++) if (strncmp(*e, "RES_OPTIONS=", 12)) env.push_back(*e);
	env.push_back(nullptr);
	pid_t pid = 0;
	const int bad = posix_spawnp(&pid, arg[0], &a, nullptr, (char**)arg, env.data());
	posix_spawn_file_actions_destroy(&a);
	if (bad) return false;
	setpriority(PRIO_PROCESS, pid, 15);
	fe_write_file(tmp + "pid", std::to_string(pid));
	while (true)
	{
		const pid_t r = waitpid(pid, nullptr, WNOHANG);
		if (r == pid || (r < 0 && errno != EINTR)) break;
		if (leave) { kill(pid, SIGKILL); waitpid(pid, nullptr, 0); break; }
		usleep(50000);
	}
	unlink((tmp + "pid").c_str());
#else
	if (system(("curl -K \"" + tmp + "get\" > \"" + tmp + "codes\"").c_str()) < 0) return false;
#endif
	const std::string codes = fe_read_file(tmp + "codes");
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
	for (auto *file : { FE_COVER_TMP "pid", FE_COVER_TMP "newspid" })
	{
		const int pid = atoi(fe_read_file(file, 32).c_str());
		if (pid <= 1) continue;
		unlink(file);
		if (!fe_read_file("/proc/" + std::to_string(pid) + "/comm", 32).compare(0, 4, "curl")) kill(pid, SIGKILL);
	}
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

// 0 ok, or the state that tells what is wrong
static int read_list(const char *const *sources, const char *type, FeCoverList &list)
{
	for (int s = 0; s < 3 && sources[s]; s++)
	{
		const std::string kept = std::string(FE_COVER_TMP) + sources[s] + type + ".txt"; // in memory, until the power goes off
		std::string t = fe_read_file(kept);
		if (t.empty())
		{
			std::vector<Get> g(1);
			g[0].url = std::string(FE_COVER_API) + sources[s] + "/git/trees/master:" + type;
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
		for (size_t p = 0, e; (e = t.find('\n', p)) != std::string::npos; p = e + 1) if (e > p) list.add(t.substr(p, e - p), s);
	}
	return 0;
}

static bool whole_png(const std::string &d) { return d.size() > 64 && !d.compare(0, 4, "\x89PNG") && d.find("IEND", d.size() - 32) != std::string::npos; }

// 0 done, or what is wrong
// only: this kind, whatever the player has or has chosen
static int get_cover(const std::string &root, const std::string &folder, const std::string &game, int only)
{
	static FeCoverDir have, screens;
	static std::set<std::string> ours; // downloaded, not put there by the player
	static bool ours_known = false;
	static FeCoverList list;
	static std::string listed;
	const char *const *sources = nullptr;
	const std::string system = folder == "Mame" ? "Arcade" : folder;
	for (auto &p : places) if (!strcasecmp(p.folder, system.c_str())) sources = p.sources;
	if (!sources) return 0;
	const bool screen = (only ? only : (int)kind) == FE_GET_SCREENS;
	const char *type = screen ? "Named_Snaps" : "Named_Boxarts";
	const std::string dir = FE_COVERS + folder, screen_dir = FE_SCREENS + folder;
	if (have.dir != dir) have.read(dir);
	if (screens.dir != screen_dir) screens.read(screen_dir);
	if (!ours_known)
	{
		const std::string t = fe_read_file(FE_COVER_LOG);
		for (size_t p = 0, e; (e = t.find('\n', p)) != std::string::npos; p = e + 1)
		{
			const size_t b = t.find(' ', p);
			if (b < e) ours.insert(t.substr(b + 1, e - b - 1));
		}
		ours_known = true;
	}
	// A picture of the player is enough; a downloaded cover is not when the game itself is wanted
	const auto there = [&](const std::string &n)
	{
		const std::string f = have.find(n);
		return screen ? !screens.find(n).empty() || (!only && !f.empty() && !ours.count(folder + "/" + f)) : !f.empty();
	};
	if (there(game)) return 0;

	// The full name of a Neo Geo set, the short one of an arcade game
	std::string name = game, save = game;
	if (auto lib = fe_library()) for (auto &g : lib->games)
	{
		if (g.base != game || strcasecmp(fe_sys_folder(g.sys), system.c_str())) continue;
		name = g.name;
		const std::string set = g.sys < 0 ? fe_mra_setname(root + "/" + g.path) : "";
		if (!set.empty()) save = set; // how arcade covers are named
		break;
	}
	if (there(save)) return 0;
	if (!room_left()) return FE_COVERS_FULL;
	if (listed != type + folder)
	{
		list = FeCoverList();
		listed.clear();
		const int bad = read_list(sources, type, list);
		if (bad) return bad;
		listed = type + folder;
	}
	const FeCoverList::Item *item = list.find(name);
	if (!item && name != game) item = list.find(game);
	if (!item) return 0;

	std::vector<Get> g(1);
	g[0].file = FE_COVER_TMP "picture";
	std::string file = item->file, data;
	for (int turn = 0; turn < 3; turn++) // some are links: they hold the name of another one
	{
		g[0].url = std::string(FE_COVER_FILE) + sources[item->source] + "/master/" + type + "/" + escaped(file);
		if (!fetch(g)) return leave ? -1 : FE_COVERS_OFFLINE;
		if (g[0].code == 403 || g[0].code == 429 || g[0].code >= 500) return FE_COVERS_BUSY;
		if (!g[0].code) return FE_COVERS_OFFLINE;
		if (g[0].code != 200) return 0;
		data = fe_read_file(g[0].file);
		unlink(g[0].file.c_str());
		if (data.size() > 512 || data.size() < 5 || !is_picture(data)) break;
		file = data.substr(data.find_last_of('/') == std::string::npos ? 0 : data.find_last_of('/') + 1);
	}
	if (!whole_png(data)) return FE_COVERS_OFFLINE;
	make_dir(FE_COVERS);
	if (screen) make_dir(FE_SCREENS);
	const std::string under = (screen ? "screens/" : "") + folder;
	make_dir(FE_COVERS + under);
	const std::string to = FE_COVERS + under + "/" + save + ".png";
	if (!access(to.c_str(), F_OK) || !fe_write_file(to, data)) return 0;
	if (FILE *f = fopen(FE_COVER_LOG, "ab")) { fprintf(f, "%d %s/%s.png\n", (int)data.size(), under.c_str(), save.c_str()); fclose(f); }
	ours.insert(under + "/" + save + ".png");
	(screen ? screens : have).add(save + ".png");
	{ std::lock_guard<std::mutex> l(lock); status.got++; }
	if (report) report(under, game, save + ".png");
	return 0;
}

static void covers_thread(std::string root)
{
	cpu_set_t set; CPU_ZERO(&set); CPU_SET(0, &set); // the main loop has core 1
	pthread_setaffinity_np(pthread_self(), sizeof(set), &set);
#ifdef __linux__
	setpriority(PRIO_PROCESS, syscall(SYS_gettid), 15);
#endif
	unsigned done = 0;
	const auto finished = [&](unsigned n) { done = n; std::lock_guard<std::mutex> l(lock); status.asking = want_count != n; };
	auto closed = std::chrono::steady_clock::now(); // no questions before this
	set_state(FE_COVERS_READY);
	while (true)
	{
		std::string folder, game;
		unsigned count;
		bool scene;
		{
			std::unique_lock<std::mutex> l(lock);
			wake.wait(l, [&] { return on && !halted && want_count != done; });
			leave = false;
			count = want_count;
			if (wake.wait_for(l, std::chrono::milliseconds(FE_COVER_REST), [&] { return leave || want_count != count; })) continue; // still moving
			folder = want_folder;
			game = want_game;
			scene = want_scene;
		}
		if (!game.empty())
		{
			const auto wait = closed - std::chrono::steady_clock::now();
			if (wait.count() > 0)
			{
				std::unique_lock<std::mutex> l(lock);
				wake.wait_for(l, wait, [&] { return leave || want_count != count; });
				continue;
			}
			set_state(FE_COVERS_LOADING);
			int bad = get_cover(root, folder, game, scene ? FE_GET_SCREENS : 0);
			if (scene && !bad) bad = get_cover(root, folder, game, FE_GET_COVERS);
			if (bad < 0) { set_state(FE_COVERS_READY); continue; }
			set_state(bad ? bad : (int)FE_COVERS_READY);
			if (bad)
			{
				closed = std::chrono::steady_clock::now() + std::chrono::seconds(bad == FE_COVERS_BUSY ? 15 * 60 : FE_COVER_RETRY);
				continue; // the same one again, if the cursor is still there
			}
		}
		finished(count);
	}
}

int fe_fetch(const std::string &url, const std::string &name, std::string &text, size_t most)
{
	make_dir(FE_COVER_TMP);
	std::vector<Get> g(1);
	g[0].url = url;
	g[0].file = FE_COVER_TMP + name;
	text.clear();
	if (!fetch(g, name, never)) return 0;
	if (g[0].code == 200) text = fe_read_file(g[0].file, most);
	unlink(g[0].file.c_str());
	return g[0].code;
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

void fe_covers_set(int what)
{
	if (what && kind != what)
	{
		std::lock_guard<std::mutex> l(lock);
		kind = what;
		want_count++; // the game under the cursor may lack this one
	}
	changed(on, what != FE_GET_NOTHING);
}
void fe_covers_pause(bool v) { changed(halted, v); }

void fe_covers_want(const std::string &folder, const std::string &game, bool scene)
{
	{
		std::lock_guard<std::mutex> l(lock);
		if (want_folder == folder && want_game == game && want_scene == scene) return;
		want_folder = folder;
		want_game = game;
		want_scene = scene;
		want_count++;
		status.asking = !game.empty();
	}
	wake.notify_all();
}
