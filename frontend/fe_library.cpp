#include "fe_library.h"
#include "fe_info.h"

#include <algorithm>
#include <future>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <ctype.h>
#include <dirent.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/resource.h>
#include <sys/syscall.h>
#endif

#define FE_LIBRARY   FE_DATA "library.txt"
#define FE_LAST      FE_DATA "last.txt"
#define FE_RECENTS   FE_DATA "recent.txt" // <path><tab><name>
#define FE_FAVORITES "_Favorites"

static const int SYSTEMS = sizeof(fe_systems) / sizeof(*fe_systems);

static std::string lower(std::string s) { for (auto &c : s) c = tolower((unsigned char)c); return s; }
static std::string file_of(const std::string &p) { return p.substr(p.find_last_of('/') + 1); }
static std::string dir_of(const std::string &p) { size_t n = p.find_last_of('/'); return n == std::string::npos ? "" : p.substr(0, n); }
static std::string stem_of(const std::string &f) { size_t n = f.find_last_of('.'); return n && n != std::string::npos ? f.substr(0, n) : f; }
static bool ends(const std::string &s, const char *e) { size_t n = strlen(e); return s.size() > n && !strcasecmp(s.c_str() + s.size() - n, e); }
static std::string plain_of(const std::string &s) { std::string o; for (unsigned char c : fe_fold(s)) if (isalnum(c) || c > 127) o += (char)tolower(c); return o; }

const char *fe_sys_folder(int sys) { return sys < 0 || sys >= SYSTEMS ? "Arcade" : fe_systems[sys].folder; }

const char *fe_sys_title(int sys)
{
	static const char *names[][2] =
	{
		{ "AVision", "Adventure Vision" }, { "Arcadia", "Arcadia 2001" }, { "Atari2600", "Atari 2600" }, { "ATARI5200", "Atari 5200" },
		{ "ATARI7800", "Atari 7800" }, { "AtariLynx", "Atari Lynx" }, { "Casio_PV-1000", "Casio PV-1000" }, { "ChannelF", "Channel F" },
		{ "Coleco", "ColecoVision" }, { "GAMEBOY", "Game Boy" }, { "GBC", "Game Boy Color" }, { "GAMEBOY2P", "Game Boy (2 players)" },
		{ "MegaDuck", "Mega Duck" }, { "GameGear", "Game Gear" }, { "GameNWatch", "Game & Watch" }, { "GBA", "Game Boy Advance" },
		{ "GBA2P", "GBA (2 players)" }, { "MegaDrive", "Mega Drive" }, { "Jaguar", "Atari Jaguar" }, { "SMS", "Master System" },
		{ "MegaCD", "Mega CD" }, { "NEOGEO", "Neo Geo" }, { "NeoGeo-CD", "Neo Geo CD" }, { "N64", "Nintendo 64" }, { "ODYSSEY2", "Odyssey 2" },
		{ "PokemonMini", "Pokemon Mini" }, { "PSX", "PlayStation" }, { "S32X", "32X" }, { "SGB", "Super Game Boy" },
		{ "SNES", "Super Nintendo" }, { "TGFX16", "TurboGrafx-16" }, { "TGFX16-CD", "TurboGrafx CD" }, { "VECTREX", "Vectrex" },
		{ "WonderSwanColor", "WonderSwan Color" },
	};
	const char *f = fe_sys_folder(sys);
	for (auto &n : names) if (!strcmp(n[0], f)) return n[1];
	return f;
}

// Where the folder of a system begins in a path, or npos
static size_t folder_at(const std::string &path)
{
	const char *g = strcasestr(path.c_str(), "games/");
	if (g) return g - path.c_str() + 6;
	// the old layout has the systems at the top of a disk
	size_t p = 0;
	if (!strncasecmp(path.c_str(), "../usb", 6) || !strncasecmp(path.c_str(), "../network/", 11)) p = path.find('/', 3) + 1;
	else if (!strncasecmp(path.c_str(), "cifs/", 5)) p = 5;
	return p ? p : path[0] == '/' || path[0] == '.' ? std::string::npos : 0;
}

int fe_sys_of(const std::string &path)
{
	const size_t at = folder_at(path);
	if (at == std::string::npos) return -1;
	const char *g = path.c_str() + at;
	const size_t n = strcspn(g, "/");
	for (int i = 0; i < SYSTEMS; i++) if (strlen(fe_systems[i].folder) == n && !strncasecmp(fe_systems[i].folder, g, n)) return i;
	return -1;
}

static bool is_dir(const std::string &p) { struct stat s; return !stat(p.c_str(), &s) && S_ISDIR(s.st_mode); }

std::vector<std::string> fe_homes(const std::string &root, int sys)
{
	std::vector<std::string> o, disks;
	const std::string self = "../" + file_of(root); // the MiSTer may run from a USB disk
	for (int i = 0; i < 6; i++) disks.push_back("../usb" + std::to_string(i));
	disks.push_back("../network");
	disks.push_back("cifs");
	for (auto &d : disks) if (d != self && is_dir(root + "/" + d))
		for (auto *in : { "/", "/games/" }) if (is_dir(root + "/" + d + in + fe_systems[sys].folder)) o.push_back(d + in + fe_systems[sys].folder);
	for (auto *in : { "", "games/" }) if (is_dir(root + "/" + in + fe_systems[sys].folder)) o.push_back(std::string(in) + fe_systems[sys].folder);
	return o;
}

std::string fe_home_in(const std::string &path)
{
	return fe_sys_of(path) < 0 ? "" : path.substr(0, path.find('/', folder_at(path)));
}

std::string fe_home_best(const std::string &root, int sys)
{
	std::map<std::string, int> n;
	if (auto l = fe_library()) for (auto &g : l->games) if (g.sys == sys) n[lower(fe_home_in(g.path))]++;
	std::string best = std::string("games/") + fe_systems[sys].folder;
	int most = -1;
	for (auto &h : fe_homes(root, sys)) if (n[lower(h)] > most) { most = n[lower(h)]; best = h; }
	return best;
}

bool fe_sys_loads(int sys, const std::string &file)
{
	if (sys < 0) return ends(file, ".mra");
	const char *dot = strrchr(file.c_str(), '.');
	if (!dot || !dot[1] || strlen(dot + 1) > 3) return false;
	char x[4];
	snprintf(x, sizeof(x), "%-3s", dot + 1);
	for (const char *e = fe_systems[sys].ext; strlen(e) >= 3; e += 3) if (!strncasecmp(e, x, 3)) return true;
	return false;
}

static bool discs(int sys) { return sys >= 0 && strstr(fe_systems[sys].ext, "CUE"); }

// --- The card -----------------------------------------------------------------
static std::map<std::string, std::string> neogeo_names(const std::string &dir)
{
	std::map<std::string, std::string> m;
	FILE *f = fopen((dir + "/romsets.xml").c_str(), "r");
	if (!f) return m;
	char b[2048];
	while (fgets(b, sizeof(b), f))
	{
		const auto value = [&](const char *key) -> std::string
		{
			const char *p = strstr(b, key);
			if (!p) return "";
			p += strlen(key);
			return std::string(p, strcspn(p, "\""));
		};
		const std::string n = value(" name=\""), a = value(" altname=\"");
		if (n.empty() || a.empty()) continue;
		std::string t = a;
		for (size_t p; (p = t.find("&amp;")) != std::string::npos;) t.erase(p + 1, 4);
		m[lower(n)] = t;
	}
	fclose(f);
	return m;
}

// Files of the system: boot.rom, boot1.rom, bios.bin; not "Boot Hill"
static bool hidden(const std::string &n, int sys)
{
	if (n[0] == '.') return true;
	const std::string s = lower(stem_of(n));
	return sys >= 0 && (!s.compare(0, 4, "boot") || !s.compare(0, 4, "bios")) && s.find_first_not_of("0123456789", 4) == std::string::npos;
}

// Links, and disks that do not tell what an entry is
static bool folder_entry(const std::string &path, const struct dirent *e)
{
	if (e->d_type == DT_DIR || e->d_type == DT_REG) return e->d_type == DT_DIR;
	return is_dir(path);
}

static bool neogeo(int sys) { return sys >= 0 && !strcmp(fe_systems[sys].folder, "NEOGEO"); }

static void scan_dir(const std::string &root, const std::string &dir, int sys, int depth, const std::map<std::string, std::string> &names, std::vector<FeGame> &out)
{
	DIR *h = opendir((root + "/" + dir).c_str());
	if (!h) return;
	std::vector<std::string> sub;
	const size_t from = out.size();
	while (struct dirent *e = readdir(h))
	{
		const std::string n = e->d_name;
		if (hidden(n, sys)) continue;
		const bool folder = folder_entry(root + "/" + dir + "/" + n, e), set = folder && neogeo(sys) && names.count(lower(n)); // the chips of a Neo Geo game
		if (folder && !set) { sub.push_back(n); continue; }
		if (!set && !fe_sys_loads(sys, n) && (discs(sys) || sys < 0 || !ends(n, ".zip"))) continue;
		FeGame g;
		g.path = dir + "/" + n;
		g.base = g.name = set ? n : stem_of(n);
		g.sys = sys;
		auto a = names.find(lower(g.base));
		if (a != names.end()) g.name = a->second;
		out.push_back(g);
	}
	closedir(h);
	if (discs(sys) && depth && out.size() == from + 1) out[from].name = out[from].base = file_of(dir); // a folder with a disc is a game
	if (sys >= 0 && depth < 4) for (auto &n : sub) scan_dir(root, dir + "/" + n, sys, depth + 1, names, out);
}

FeLibrary fe_library_scan(const std::string &root)
{
	FeLibrary l;
	scan_dir(root, "_Arcade", -1, 0, {}, l.games);
	for (int i = 0; i < SYSTEMS; i++)
	{
		for (auto &d : fe_homes(root, i))
			scan_dir(root, d, i, 0, neogeo(i) ? neogeo_names(root + "/" + d) : std::map<std::string, std::string>(), l.games);
	}
	fe_library_index(l);
	return l;
}

void fe_library_index(FeLibrary &l)
{
	std::vector<std::pair<std::string, size_t>> order;
	for (size_t i = 0; i < l.games.size(); i++) order.push_back({ lower(l.games[i].name) + "\t" + l.games[i].path, i });
	std::sort(order.begin(), order.end());
	std::vector<FeGame> g;
	g.reserve(order.size());
	for (auto &o : order) g.push_back(std::move(l.games[o.second]));
	l.games.swap(g);
	l.plain.clear();
	l.count.assign(SYSTEMS + 1, 0);
	for (auto &i : l.games)
	{
		l.plain.push_back(plain_of(i.name));
		l.count[i.sys < 0 ? SYSTEMS : i.sys]++;
	}
}

static std::mutex lib_lock;
static std::shared_ptr<const FeLibrary> lib;

std::shared_ptr<const FeLibrary> fe_library() { std::lock_guard<std::mutex> l(lib_lock); return lib; }

static std::string text_of(const FeLibrary &l)
{
	std::string o;
	for (auto &g : l.games) o += std::to_string(g.sys < 0 ? -1 : 0) + "\t" + fe_sys_folder(g.sys) + "\t" + g.path + "\t" + g.name + "\t" + g.base + "\n";
	return o;
}

// A file is complete or not there at all
bool fe_write_file(const std::string &name, const std::string &text)
{
	const std::string t = name + ".new";
	FILE *f = fopen(t.c_str(), "wb");
	if (!f) return false;
	const bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
	if (fclose(f) || !ok) { unlink(t.c_str()); return false; }
#ifndef __linux__
	unlink(name.c_str());
#endif
	return !rename(t.c_str(), name.c_str());
}

std::string fe_read_file(const std::string &name, size_t most)
{
	std::string o;
	if (FILE *f = fopen(name.c_str(), "rb"))
	{
		static thread_local char b[16384];
		size_t n;
		while (o.size() < most && (n = fread(b, 1, sizeof(b), f)) > 0) o.append(b, n);
		fclose(f);
	}
	return o;
}

// A file that is there but cannot be read, or only a part of it, is not an empty one
bool fe_damaged(const std::string &name, const std::string &read)
{
	struct stat s;
	return !stat(name.c_str(), &s) && (size_t)s.st_size != read.size();
}

static bool parse(const std::string &t, FeLibrary &l)
{
	std::map<std::string, int> sys;
	for (int i = 0; i < SYSTEMS; i++) sys[fe_systems[i].folder] = i;
	for (size_t p = 0, e; (e = t.find('\n', p)) != std::string::npos; p = e + 1)
	{
		std::string f[5];
		size_t a = p;
		int n = 0;
		for (; n < 5; n++)
		{
			size_t b = std::min(e, t.find('\t', a));
			f[n] = t.substr(a, b - a);
			if (b == e) { n++; break; }
			a = b + 1;
		}
		if (n < 5) continue;
		FeGame g;
		g.path = f[2]; g.name = f[3]; g.base = f[4];
		if (f[0] != "-1")
		{
			auto s = sys.find(f[1]);
			if (s == sys.end()) continue;
			g.sys = s->second;
		}
		l.games.push_back(g);
	}
	fe_library_index(l);
	return !l.games.empty();
}

// Which disks are there
static std::string mounted(const std::string &root)
{
	std::string o;
	for (auto *d : { "../usb0", "../usb1", "../usb2", "../usb3", "../usb4", "../usb5", "../network", "cifs" })
	{
		struct stat s;
		o += (stat((root + "/" + d).c_str(), &s) ? "-" : std::to_string((long long)s.st_dev)) + " ";
	}
	return o;
}

static void library_thread(std::string root, bool look)
{
	cpu_set_t set; CPU_ZERO(&set); CPU_SET(0, &set); // the main loop has core 1
	pthread_setaffinity_np(pthread_self(), sizeof(set), &set);
#ifdef __linux__
	setpriority(PRIO_PROCESS, syscall(SYS_gettid), 15);
#endif
	const std::string old = fe_read_file(FE_LIBRARY);
	auto l = std::make_shared<FeLibrary>();
	const bool known = parse(old, *l);
	if (known) { std::lock_guard<std::mutex> g(lib_lock); lib = l; }
	if (known && !look) return;
	if (known) sleep(8); // the start of the menu goes first
	std::string was = old;
	while (true)
	{
		const std::string disks = mounted(root);
		auto n = std::make_shared<FeLibrary>(fe_library_scan(root));
		const std::string t = text_of(*n);
		if (t != was || !fe_library())
		{
			{ std::lock_guard<std::mutex> g(lib_lock); lib = n; }
			fe_write_file(FE_LIBRARY, t);
			was = t;
		}
		do sleep(5); while (mounted(root) == disks); // a USB disk may take longer than the menu to be ready
	}
}

void fe_library_start(const std::string &root, bool look) { std::thread(library_thread, root, look).detach(); }

std::vector<int> fe_search(const FeLibrary &l, const std::string &query)
{
	std::vector<int> rank[2];
	const std::string q = plain_of(query);
	if (!q.empty()) for (size_t i = 0; i < l.plain.size(); i++)
	{
		const size_t at = l.plain[i].find(q);
		if (at != std::string::npos) rank[at ? 1 : 0].push_back((int)i);
	}
	rank[0].insert(rank[0].end(), rank[1].begin(), rank[1].end());
	return rank[0];
}

// --- One game -----------------------------------------------------------------
static bool is_file(const std::string &p) { struct stat s; return !stat(p.c_str(), &s) && S_ISREG(s.st_mode); }

// The only disc image in a folder
static std::string one_disc(const std::string &dir, int sys)
{
	std::string one;
	int n = 0;
	if (DIR *h = opendir(dir.c_str()))
	{
		while (struct dirent *e = readdir(h)) if (e->d_name[0] != '.' && fe_sys_loads(sys, e->d_name)) { one = e->d_name; n++; }
		closedir(h);
	}
	return n == 1 ? one : "";
}

static std::string relative(const std::string &root, std::string p)
{
	if (p.compare(0, root.size() + 1, root + "/") == 0) p.erase(0, root.size() + 1);
	const std::string media = dir_of(root) + "/"; // a USB disk is next to it
	if (media.size() > 1 && p.compare(0, media.size(), media) == 0) p = "../" + p.substr(media.size());
	const size_t z = lower(p).find(".zip/"); // the zip stands for the game in it
	if (z != std::string::npos) p.resize(z + 4);
	return p;
}

bool fe_game_from(const std::string &root, const std::string &path, FeGame &g)
{
	g.path = relative(root, path);
	const bool arcade = ends(g.path, ".mra");
	g.sys = arcade ? -1 : fe_sys_of(g.path);
	if (!arcade && g.sys < 0) return false;
	std::string full = g.path[0] == '/' ? g.path : root + "/" + g.path;
	if (arcade && !strncasecmp(g.path.c_str(), FE_FAVORITES "/", sizeof(FE_FAVORITES)))
	{
		// a favorite is a copy, and may be taken away
		const std::string own = "_Arcade/" + file_of(g.path), text = fe_read_file(root + "/" + own);
		if (!text.empty() && text == fe_read_file(full)) { g.path = own; full = root + "/" + own; }
	}
	const std::string home = neogeo(g.sys) ? fe_home_in(g.path) : "";
	const bool set = !home.empty() && home != g.path && is_dir(full) && neogeo_names(home[0] == '/' ? home : root + "/" + home).count(lower(file_of(g.path)));
	if (discs(g.sys) && is_dir(full))
	{
		const std::string d = one_disc(full, g.sys);
		if (d.empty()) return false;
		g.path += "/" + d;
		full += "/" + d;
	}
	if (!set && (!is_file(full) || (!fe_sys_loads(g.sys, g.path) && !(ends(g.path, ".zip") && !discs(g.sys))))) return false;
	g.base = set ? file_of(g.path) : stem_of(file_of(g.path));
	const std::string d = dir_of(g.path);
	if (discs(g.sys) && lower(d) != lower(fe_home_in(g.path)) && !one_disc(dir_of(full), g.sys).empty()) g.base = file_of(d);
	g.name = g.base;
	if (auto l = fe_library()) for (auto &i : l->games) if (i.path == g.path) { g.name = i.name; break; }
	return true;
}

// Three lines: the name without what stands in brackets, the console, and where a picture of it may be: folder/file/title
std::string fe_playing_text(const std::string &root, const FeGame &g)
{
	std::string name = g.name;
	for (const char *b : { " (", " [" }) { const size_t p = name.find(b); if (p && p != std::string::npos) name.resize(p); }
	const std::string set = g.sys < 0 ? fe_mra_setname(g.path[0] == '/' ? g.path : root + "/" + g.path) : "";
	std::string r = name + "\n" + (g.sys < 0 ? "Arcade" : fe_sys_title(g.sys)) + "\n" + (g.sys < 0 ? "Mame" : fe_sys_folder(g.sys)) + "/" + (set.empty() ? g.base : set) + "/" + (g.sys < 0 ? g.base : g.name) + "\n";
	return r.size() > 1000 ? std::string() : r;
}

std::string fe_game_key(const std::string &path)
{
	if (ends(path, ".mra")) return "arcade/" + lower(file_of(path));
	std::string p = lower(path);
	const size_t z = p.find(".zip/"), g = p.find("games/");
	if (z != std::string::npos) p.resize(z + 4);
	return g == std::string::npos ? p : p.substr(g + 6);
}

std::string fe_file_in_zip(const std::string &zip, int sys)
{
	FILE *f = fopen(zip.c_str(), "rb");
	if (!f) return "";
	std::string one, tail;
	int n = 0;
	fseek(f, 0, SEEK_END);
	const long size = ftell(f), part = std::min(size, 65557L);
	tail.resize(part);
	fseek(f, size - part, SEEK_SET);
	const auto u16 = [](const unsigned char *p) { return (uint32_t)p[0] | p[1] << 8; };
	const auto u32 = [](const unsigned char *p) { return (uint32_t)p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; };
	if (part >= 22 && fread(&tail[0], 1, part, f) == (size_t)part)
	{
		long e = part - 22;
		const unsigned char *t = (const unsigned char*)tail.data();
		while (e >= 0 && u32(t + e) != 0x06054b50) e--;
		const uint32_t len = e < 0 ? 0 : u32(t + e + 12), at = e < 0 ? 0 : u32(t + e + 16);
		std::string dir;
		if (len && len < (4 << 20) && (long)at < size)
		{
			dir.resize(len);
			fseek(f, at, SEEK_SET);
			if (fread(&dir[0], 1, len, f) != len) dir.clear();
		}
		const unsigned char *d = (const unsigned char*)dir.data();
		for (size_t p = 0; p + 46 <= dir.size() && u32(d + p) == 0x02014b50;)
		{
			const size_t ln = u16(d + p + 28);
			if (p + 46 + ln > dir.size()) break;
			const std::string name(dir, p + 46, ln);
			if (fe_sys_loads(sys, name)) { one = name; n++; }
			p += 46 + ln + u16(d + p + 30) + u16(d + p + 32);
		}
	}
	fclose(f);
	return n == 1 ? one : "";
}

static std::string xml_text(const std::string &s)
{
	std::string x;
	for (char c : s) x += c == '&' ? "&amp;" : c == '<' ? "&lt;" : c == '"' ? "&quot;" : std::string(1, c);
	return x;
}

static std::string xml_plain(std::string s)
{
	static const char *codes[][2] = { { "&lt;", "<" }, { "&gt;", ">" }, { "&quot;", "\"" }, { "&apos;", "'" }, { "&amp;", "&" } };
	for (auto &c : codes) for (size_t p = 0; (p = s.find(c[0], p)) != std::string::npos; p++) s.replace(p, strlen(c[0]), c[1]);
	return s;
}

std::string fe_mgl(const FeGame &g, const std::string &file)
{
	const FeSystem &y = fe_systems[g.sys];
	std::string o = "<mistergamedescription>\n<rbf>" + (g.rbf.empty() ? std::string("_Console/") + y.rbf : xml_text(g.rbf)) + "</rbf>\n";
	if (y.setname[0]) o += std::string("<setname>") + y.setname + "</setname>\n";
	return o + "<file delay=\"" + std::to_string(y.delay) + "\" type=\"" + y.type + "\" index=\"" + std::to_string(y.index) + "\" path=\"" + xml_text(file) + "\"/>\n</mistergamedescription>\n";
}

void fe_last_save(const std::string &path, const std::string &rbf)
{
	const std::string t = path + "\n" + (rbf.empty() ? "" : rbf + "\n");
	if (fe_read_file(FE_LAST, 4096) != t) fe_write_file(FE_LAST, t);
}

std::vector<FeRecent> fe_recent_load()
{
	std::vector<FeRecent> o;
	const std::string t = fe_read_file(FE_RECENTS, 1 << 16);
	for (size_t a = 0, e; (e = t.find('\n', a)) != std::string::npos && o.size() < 16; a = e + 1)
	{
		const size_t tab = t.find('\t', a);
		if (tab < e && tab > a) o.push_back({ t.substr(a, tab - a), t.substr(tab + 1, e - tab - 1) });
	}
	return o;
}

void fe_recent_add(const std::string &path, const std::string &label)
{
	if (path.empty() || (path + label).find_first_of("\t\r\n") != std::string::npos) return;
	std::vector<FeRecent> l = fe_recent_load();
	// a favorite is an .mgl file: its core tells about the game in it a moment later
	if (!l.empty() && ends(l[0].path, ".mgl") && !ends(path, ".mgl") && lower(l[0].label) == lower(label)) return;
	if (!l.empty() && l[0].path == path && l[0].label == label) return;
	std::string t = path + "\t" + label + "\n";
	int n = 1;
	for (auto &i : l) if (i.path != path && n++ < 16) t += i.path + "\t" + i.label + "\n";
	fe_write_file(FE_RECENTS, t);
}

void fe_recent_drop() { unlink(FE_RECENTS); }

std::string fe_last_core()
{
	const std::string t = fe_read_file(FE_LAST, 4096);
	const size_t a = t.find('\n');
	return a == std::string::npos ? "" : t.substr(a + 1, t.find('\n', a + 1) - a - 1);
}

std::string fe_last_load()
{
	std::string t = fe_read_file(FE_LAST, 4096);
	t.resize(std::min(t.size(), t.find('\n')));
	return t;
}

// --- Favorites ----------------------------------------------------------------
static bool fav_known = false;
static std::map<std::string, std::string> fav_file; // key of the game, file in _Favorites
static std::map<std::string, std::pair<std::string, std::string>> fav_was; // file and contents of the ones just removed, to bring back the same
static std::map<std::string, FeGame> fav_game;      // file in _Favorites and its folders, lower case

static std::string between(const std::string &t, const char *a, const char *b)
{
	size_t p = t.find(a);
	if (p == std::string::npos) return "";
	p += strlen(a);
	const size_t e = t.find(b, p);
	return e == std::string::npos ? "" : xml_plain(t.substr(p, e - p));
}

// --- Cores ----------------------------------------------------------------------
static std::string undated(const std::string &s)
{
	const size_t n = s.size();
	if (n < 10 || s[n - 9] != '_') return s;
	for (size_t i = n - 8; i < n; i++) if (!isdigit((unsigned char)s[i])) return s;
	return s.substr(0, n - 9);
}

FeCore fe_core(const std::string &root, const std::string &file)
{
	FeCore c;
	c.file = file;
	std::string rbf, set;
	if (ends(file, ".rbf")) rbf = file.substr(0, file.size() - 4);
	else if (ends(file, ".mgl"))
	{
		const std::string t = fe_read_file(root + "/" + file, 65536);
		if (t.find("<file") != std::string::npos && strncasecmp(file.c_str(), "_Console", 8)) return c; // a game of its own
		rbf = between(t, "<rbf>", "</rbf>");
		set = between(t, "<setname>", "</setname>");
	}
	const std::string name = lower(file_of(rbf));
	for (int i = 0; i < SYSTEMS && !name.empty(); i++)
	{
		const std::string y = lower(fe_systems[i].rbf);
		if (name.compare(0, y.size(), y) || (name.size() > y.size() && name[y.size()] != '_')) continue; // SNES, SNES_2026..., SNES_LLAPI_...
		if (set.empty() || !strcasecmp(set.c_str(), fe_systems[i].setname)) c.systems.push_back(i);
	}
	if (!c.systems.empty()) c.rbf = rbf;
	return c;
}

std::vector<int> fe_core_games(const std::string &root, const FeCore &c)
{
	std::vector<int> o;
	auto l = fe_library();
	for (int i : c.systems) if (l ? l->count[i] > 0 : !fe_homes(root, i).empty()) o.push_back(i);
	return o;
}

std::string fe_core_resolve(const std::string &root, const std::string &rbf)
{
	if (is_file(root + "/" + rbf + ".rbf")) return rbf;
	const std::string dir = dir_of(rbf), name = lower(undated(file_of(rbf)));
	std::string best;
	if (DIR *h = opendir((root + "/" + dir).c_str()))
	{
		while (struct dirent *e = readdir(h))
		{
			if (!ends(e->d_name, ".rbf")) continue;
			const std::string s = stem_of(e->d_name);
			if (lower(undated(s)) == name && (best.empty() || lower(best) < lower(s))) best = s;
		}
		closedir(h);
	}
	return best.empty() ? "" : dir + "/" + best;
}

std::string fe_core_memo(const std::string &root, const FeGame &g, const std::string &rbf)
{
	if (g.sys < 0 || rbf.empty()) return "";
	const std::string name = lower(file_of(rbf)), y = lower(fe_systems[g.sys].rbf), usual = std::string("_Console/") + fe_systems[g.sys].rbf;
	if (name.compare(0, y.size(), y)) return "";
	if (lower(undated(rbf)) != lower(usual)) return undated(rbf); // another core: always its newest release
	return undated(rbf) == rbf || lower(fe_core_resolve(root, usual)) == lower(rbf) ? "" : rbf; // an older release, on purpose
}

static bool from_mgl(const std::string &root, const std::string &file, FeGame &g)
{
	const std::string t = fe_read_file(file, 65536);
	std::string path = between(t, "path=\"", "\""), core = between(t, "<rbf>", "</rbf>"), rbf = file_of(core), set = between(t, "<setname>", "</setname>");
	if (path.empty()) return false;
	const std::string media = dir_of(root) + "/";
	const size_t at = lower(path).find("/games/"), disk = path.find(media); // "../../../../media/fat/games/..." is common
	if (at != std::string::npos)
	{
		if (!(media.size() > 1 && disk != std::string::npos && fe_game_from(root, path.substr(disk), g)) && !fe_game_from(root, path.substr(at + 1), g)) return false;
		g.rbf = fe_core_memo(root, g, core);
		return true;
	}
	if (path[0] == '/') return false;
	for (int i = 0; i < SYSTEMS; i++)
	{
		const FeSystem &y = fe_systems[i];
		if (strcasecmp(y.rbf, rbf.c_str()) || strcasecmp(y.setname, set.c_str())) continue;
		bool found = false;
		for (auto &h : fe_homes(root, i)) if (!found) found = fe_game_from(root, h + "/" + path, g);
		if (!found) continue;
		g.rbf = fe_core_memo(root, g, core);
		return true;
	}
	return false;
}

static void add_favorite(const std::string &file, const FeGame &g, bool top)
{
	fav_game[lower(file)] = g;
	if (!top) return;
	fav_file[fe_game_key(g.path)] = file;
	if (discs(g.sys) && file_of(dir_of(g.path)) == g.base) fav_file[fe_game_key(dir_of(g.path))] = file; // its folder stands for it
}

static void find_favorites(const std::string &root, const std::string &dir, int depth)
{
	DIR *h = opendir((root + "/" + dir).c_str());
	if (!h) return;
	while (struct dirent *e = readdir(h))
	{
		const std::string n = e->d_name, p = dir + "/" + n;
		if (n[0] == '.') continue;
#ifdef __linux__
		if (n == "cores" && e->d_type == DT_LNK) continue; // where the arcade loader finds the cores
#endif
		if (folder_entry(root + "/" + p, e)) { if (depth < 4) find_favorites(root, p, depth + 1); continue; }
		FeGame g;
		if (ends(n, ".mra")) { g.path = p; g.base = g.name = stem_of(n); if (!depth) add_favorite(p, g, true); }
		else if (ends(n, ".mgl") && from_mgl(root, root + "/" + p, g)) add_favorite(p, g, !depth);
	}
	closedir(h);
}

static std::future<void> fav_reader;

// Ahead of the first list. Nobody touches the maps before it has finished
void fe_favorites_start(const std::string &root)
{
	if (fav_known) return;
	fav_known = true;
	fav_reader = std::async(std::launch::async, [root]
	{
		cpu_set_t set; CPU_ZERO(&set); CPU_SET(0, &set); // the main loop has core 1
		pthread_setaffinity_np(pthread_self(), sizeof(set), &set);
		find_favorites(root, FE_FAVORITES, 0);
	});
}

static std::recursive_mutex fav_lock; // the thread of the artwork asks, too

static void load_favorites(const std::string &root)
{
	if (fav_reader.valid()) fav_reader.get();
	if (fav_known) return;
	fav_known = true;
	find_favorites(root, FE_FAVORITES, 0);
}

bool fe_is_favorite(const std::string &root, const std::string &path)
{
	std::lock_guard<std::recursive_mutex> l(fav_lock);
	load_favorites(root);
	return fav_file.count(fe_game_key(path)) > 0;
}

std::string fe_favorite_console(const std::string &root, const std::string &file)
{
	std::lock_guard<std::recursive_mutex> l(fav_lock);
	const FeGame *g = fe_favorite_game(root, file);
	return !g ? "" : g->sys < 0 ? "Arcade" : fe_sys_folder(g->sys);
}

const FeGame *fe_favorite_game(const std::string &root, const std::string &file)
{
	std::lock_guard<std::recursive_mutex> l(fav_lock);
	load_favorites(root);
	auto i = fav_game.find(lower(file));
	return i == fav_game.end() ? nullptr : &i->second;
}

bool fe_favorite_set(const std::string &root, const FeGame &g, const std::string &mgl, bool on)
{
	std::lock_guard<std::recursive_mutex> l(fav_lock);
	load_favorites(root);
	const std::string key = fe_game_key(g.path);
	auto i = fav_file.find(key);
	if (!on)
	{
		if (i == fav_file.end()) return true;
		const std::string file = i->second;
		const std::string text = fe_read_file(root + "/" + file);
		if (text.empty() || fe_damaged(root + "/" + file, text)) return false; // it could not be brought back
		fav_was[key] = { file, text };
		if (unlink((root + "/" + file).c_str())) return false;
		for (auto j = fav_file.begin(); j != fav_file.end();) if (j->second == file) j = fav_file.erase(j); else ++j;
		return true; // fav_game stays: the open list still shows the line
	}
	if (i != fav_file.end()) return true;

	std::string name = g.name;
	for (auto &c : name) if (strchr("/\\:*?\"<>|", c)) c = '-';
	const std::string dir = root + "/" FE_FAVORITES;
	if (!is_dir(dir))
	{
#ifdef __linux__
		mkdir(dir.c_str(), 0755);
#else
		mkdir(dir.c_str());
#endif
	}
	const char *x = g.sys < 0 ? ".mra" : ".mgl";
	std::string file = FE_FAVORITES "/" + name + x;
	const auto taken = [&](const std::string &f) { return access((root + "/" + f).c_str(), F_OK) == 0; };
	if (taken(file)) file = FE_FAVORITES "/" + name + " [" + fe_sys_folder(g.sys) + "]" + x;
	for (int n = 2; taken(file); n++) file = FE_FAVORITES "/" + name + " [" + fe_sys_folder(g.sys) + " " + std::to_string(n) + "]" + x;
	std::string text = mgl;
	if (g.sys < 0)
	{
		text = fe_read_file(g.path[0] == '/' ? g.path : root + "/" + g.path);
#ifdef __linux__
		// where the arcade loader looks for the core of a game in this folder
		if (access((dir + "/cores").c_str(), F_OK) && symlink((root + "/_Arcade/cores").c_str(), (dir + "/cores").c_str())) return false;
#endif
	}
	const auto was = fav_was.find(key);
	if (was != fav_was.end() && !was->second.second.empty())
	{
		text = was->second.second;
		if (!taken(was->second.first)) file = was->second.first;
	}
	if (text.empty() || !fe_write_file(root + "/" + file, text)) return false;
	add_favorite(file, g, true);
	return true;
}
