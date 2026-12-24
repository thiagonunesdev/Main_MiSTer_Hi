#include "fe_user.h"
#include "fe_state.h"
#include "fe_worker.h"

#include <dirent.h>
#include <pthread.h>
#include <sched.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <algorithm>
#include <map>
#include <mutex>
#include <set>
#include <thread>

#define FE_OPTIONS_FILE FE_DATA "options.txt"
#define FE_TIME_FILE    FE_DATA "playtime.txt"
#define FE_COLLECTIONS  FE_DATA "collections/"

static std::string lower(std::string s) { for (auto &c : s) c = tolower((unsigned char)c); return s; }

static std::vector<std::string> split(const std::string &s, char by)
{
	std::vector<std::string> o(1);
	for (char c : s) { if (c == by) o.emplace_back(); else o.back() += c; }
	return o;
}

// A file that is there but cannot be read is not an empty one: it must not be written again
static bool damaged(const std::string &file)
{
	return fe_damaged(file, fe_read_file(file));
}

// bad: not all of it could be read. What is made of it must not be written back
static std::vector<std::string> lines_of(const std::string &file, bool *bad)
{
	std::vector<std::string> o;
	const std::string text = fe_read_file(file);
	*bad = fe_damaged(file, text);
	for (auto &l : split(text, '\n'))
	{
		while (!l.empty() && l.back() == '\r') l.pop_back(); // edited on a PC
		if (!l.empty()) o.push_back(l);
	}
	return o;
}

// --- Options -------------------------------------------------------------------------
static const char *codes[] = { "en", "pt" };
static bool options_bad = false;

FeOptions fe_options_load()
{
	FeOptions o;
	for (auto &l : lines_of(FE_OPTIONS_FILE, &options_bad))
	{
		const size_t e = l.find('=');
		if (e == std::string::npos) continue;
		const std::string k = l.substr(0, e), v = l.substr(e + 1);
		if (k == "language") { for (int i = 0; i < (int)(sizeof(codes) / sizeof(*codes)); i++) if (v == codes[i]) o.language = i; }
		else if (k == "show_ip") o.ip = v != "0";
		else if (k == "show_space") o.space = v != "0";
		else if (k == "top_style") o.top = v != "0";
		else if (k == "top_icons") o.top_signs = v != "0";
		else if (k == "use_on_crt") o.crt = v == "1";
		else if (k == "tell_new_version") o.news = v != "0";
		else if (k == "hide_menu") o.hide = v == "1" ? 1 : v == "0" ? 0 : -1;
		else if (k == "show_icons") o.icons = v != "0";
		else if (k == "clear_menu") o.clear = v.size() == 1 && v[0] >= '0' && v[0] < '0' + FE_CLEARS ? v[0] - '0' : 1;
		else if (k == "menu_colour") o.theme = v.size() == 1 && v[0] > '0' && v[0] < '0' + FE_THEMES ? v[0] - '0' : 0;
		else if (k == "striped_lists") o.stripes = v != "0";
		else if (k == "menu_size") o.smaller = std::max(0, std::min(2, atoi(v.c_str())));
		else if (k == "narrow_menu") o.narrow = v.size() == 1 && v[0] > '0' && v[0] < '0' + FE_WIDTHS ? v[0] - '0' : 0;
		else if (k == "start_in_last_list") o.last_list = v == "1";
		else if (k == "download_covers") o.covers = v == "1" ? 1 : v == "2" ? 2 : v == "off" ? 0 : 3; // 0 was written before there was a choice for the game of the day
	}
	return o;
}

bool fe_options_save(const FeOptions &o)
{
	if (options_bad || damaged(FE_OPTIONS_FILE)) return false;
	return fe_write_file(FE_OPTIONS_FILE, std::string("language=") + codes[o.language] + "\nshow_ip=" + (o.ip ? "1" : "0") + "\nshow_space=" + (o.space ? "1" : "0") + "\ntop_style=" + std::to_string(o.top) + "\ntop_icons=" + (o.top_signs ? "1" : "0") + "\nshow_icons=" + (o.icons ? "1" : "0") + "\nstriped_lists=" + (o.stripes ? "1" : "0") + "\nclear_menu=" + std::to_string(o.clear) + "\nmenu_size=" + std::to_string(o.smaller) + "\nnarrow_menu=" + std::to_string(o.narrow) + "\nmenu_colour=" + std::to_string(o.theme) +
		"\nstart_in_last_list=" + (o.last_list ? "1" : "0") + "\ndownload_covers=" + (o.covers ? std::to_string(o.covers) : "off") + "\ntell_new_version=" + (o.news ? "1" : "0") + "\nuse_on_crt=" + (o.crt ? "1" : "0") + (o.hide < 0 ? "" : o.hide ? "\nhide_menu=1" : "\nhide_menu=0") + "\n");
}

// --- Time ----------------------------------------------------------------------------
static std::mutex time_lock, time_file;
static std::map<std::string, FeTime> times;
static bool times_known = false, times_bad = false;
static std::string running;
static uint32_t unsaved = 0;
static FeWorker saver;
static std::set<std::string> lists_bad; // collections that could not be read

std::string fe_time_key(const FeGame &g) { return lower(std::string(g.sys < 0 ? "Mame" : fe_sys_folder(g.sys)) + "/" + g.base); }

static void load_times() // time_lock is held
{
	if (times_known) return;
	times_known = true;
	for (auto &l : lines_of(FE_TIME_FILE, &times_bad))
	{
		const auto f = split(l, '\t');
		if (f.size() < 5) continue;
		FeTime t;
		t.seconds = strtoul(f[1].c_str(), 0, 10);
		t.starts = strtoul(f[2].c_str(), 0, 10);
		t.last = strtoll(f[3].c_str(), 0, 10);
		t.path = f[4];
		times[f[0]] = t;
	}
}

void fe_time_start(const FeGame &g)
{
	saver.start(); // the game has not begun yet
	std::lock_guard<std::mutex> l(time_lock);
	load_times();
	const std::string key = fe_time_key(g);
	if (key == running) return;
	running = key;
	FeTime &t = times[key];
	t.path = g.path;
	t.starts++;
	const time_t now = time(0);
	if (now > 1600000000) t.last = now; // without network the clock starts in 1970
}

void fe_time_add(uint32_t seconds)
{
	static uint32_t later = 0; // the main loop never waits here
	later += seconds;
	std::unique_lock<std::mutex> l(time_lock, std::try_to_lock);
	if (!l) return;
	seconds = later;
	later = 0;
	if (running.empty()) return;
	FeTime &t = times[running];
	t.seconds += seconds;
	unsaved += seconds;
	const time_t now = time(0);
	if (now > 1600000000) t.last = now;
}

void fe_time_save(uint32_t least)
{
	{
		std::unique_lock<std::mutex> l(time_lock, std::try_to_lock);
		if (!l) return; // the next one then
		if (!unsaved || unsaved < least || times_bad) return;
		unsaved = 0;
	}
	// the card may take its time, the core must not wait for it
	saver.run([]
	{
		std::lock_guard<std::mutex> l(time_file);
		std::string text; // as it is now: two of these may come in any order
		{
			std::lock_guard<std::mutex> l(time_lock);
			for (auto &i : times) if (i.second.seconds)
				text += i.first + "\t" + std::to_string(i.second.seconds) + "\t" + std::to_string(i.second.starts) + "\t" + std::to_string(i.second.last) + "\t" + i.second.path + "\n";
		}
		fe_write_file(FE_TIME_FILE, text);
	});
}

bool fe_time_of(const std::string &key, FeTime &t)
{
	std::lock_guard<std::mutex> l(time_lock);
	load_times();
	auto i = times.find(lower(key));
	if (i == times.end()) return false;
	t = i->second;
	return true;
}

std::map<std::string, uint32_t> fe_times()
{
	std::map<std::string, uint32_t> o;
	std::lock_guard<std::mutex> l(time_lock);
	load_times();
	for (auto &i : times) o[i.first] = i.second.seconds;
	return o;
}

std::vector<FeTime> fe_time_all()
{
	std::vector<FeTime> o;
	{
		std::lock_guard<std::mutex> l(time_lock);
		load_times();
		for (auto &i : times) if (i.second.seconds >= 60) o.push_back(i.second);
	}
	std::stable_sort(o.begin(), o.end(), [](const FeTime &a, const FeTime &b) { return a.seconds > b.seconds; });
	return o;
}

std::string fe_time_text(uint32_t s)
{
	const uint32_t h = s / 3600, m = s / 60 % 60;
	if (s < 60) return "";
	return h >= 100 ? std::to_string(h) + " h" : h ? std::to_string(h) + " h " + std::to_string(m) + " min" : std::to_string(m) + " min";
}

// --- Collections ---------------------------------------------------------------------
static std::vector<FeCollection> lists;
static bool lists_known = false;

static void make_dir(const char *d)
{
#ifdef __linux__
	mkdir(d, 0755);
#else
	mkdir(d);
#endif
}

static void load_lists()
{
	if (lists_known) return;
	lists_known = true;
	if (DIR *h = opendir(FE_COLLECTIONS))
	{
		while (struct dirent *e = readdir(h))
		{
			const std::string n = e->d_name;
			if (n[0] == '.' || n.size() < 5 || strcasecmp(n.c_str() + n.size() - 4, ".txt")) continue;
			bool bad;
			lists.push_back({ n.substr(0, n.size() - 4), lines_of(FE_COLLECTIONS + n, &bad) });
			if (bad) lists_bad.insert(lists.back().name);
		}
		closedir(h);
	}
	std::sort(lists.begin(), lists.end(), [](const FeCollection &a, const FeCollection &b) { return strcasecmp(a.name.c_str(), b.name.c_str()) < 0; });
}

std::vector<FeCollection> fe_collections() { load_lists(); return lists; }

static FeCollection *list_of(const std::string &name)
{
	load_lists();
	for (auto &l : lists) if (!strcasecmp(l.name.c_str(), name.c_str())) return &l;
	return nullptr;
}

static size_t at_in(const FeCollection &l, const std::string &path)
{
	const std::string key = fe_game_key(path);
	for (size_t i = 0; i < l.paths.size(); i++) if (fe_game_key(l.paths[i]) == key) return i;
	return std::string::npos;
}

bool fe_collection_has(const std::string &name, const std::string &path)
{
	const FeCollection *l = list_of(name);
	return l && at_in(*l, path) != std::string::npos;
}

bool fe_collection_delete(const std::string &name)
{
	FeCollection *l = list_of(name);
	if (!l || (unlink((FE_COLLECTIONS + l->name + ".txt").c_str()) && !access((FE_COLLECTIONS + l->name + ".txt").c_str(), F_OK))) return false;
	lists.erase(lists.begin() + (l - lists.data()));
	return true;
}

bool fe_collection_set(const std::string &name, const std::string &path, bool on)
{
	FeCollection *l = list_of(name);
	const size_t at = l ? at_in(*l, path) : std::string::npos;
	if ((at != std::string::npos) == on) return true;
	FeCollection now = l ? *l : FeCollection{ name, {} };
	if (on) now.paths.push_back(path);
	else now.paths.erase(now.paths.begin() + at);
	std::string text;
	for (auto &p : now.paths) text += p + "\n";
	if (lists_bad.count(now.name) || damaged(FE_COLLECTIONS + now.name + ".txt")) return false;
	make_dir(FE_COLLECTIONS);
	if (!fe_write_file(FE_COLLECTIONS + now.name + ".txt", text)) return false;
	if (l) *l = now;
	else
	{
		auto i = lists.begin();
		while (i != lists.end() && strcasecmp(i->name.c_str(), name.c_str()) < 0) ++i;
		lists.insert(i, now);
	}
	return true;
}

// --- Screenshots ---------------------------------------------------------------------
std::vector<FeShot> fe_shots(const std::string &root)
{
	std::vector<std::pair<std::string, FeShot>> o; // by name of the file, which begins with date and time
	std::vector<std::string> dirs;
	if (DIR *h = opendir(root.c_str()))
	{
		while (struct dirent *e = readdir(h)) if (e->d_type == DT_DIR && e->d_name[0] != '.') dirs.push_back(e->d_name);
		closedir(h);
	}
	dirs.push_back("");
	for (auto &d : dirs) if (DIR *h = opendir((root + (d.empty() ? "" : "/" + d)).c_str()))
	{
		while (struct dirent *e = readdir(h))
		{
			const std::string n = e->d_name;
			if (e->d_type == DT_DIR || n[0] == '.' || n.size() < 5 || strcasecmp(n.c_str() + n.size() - 4, ".png")) continue;
			FeShot s;
			s.file = root + (d.empty() ? "" : "/" + d) + "/" + n;
			s.core = d;
			s.name = n.substr(0, n.size() - 4);
			bool dated = n.size() > 16 && n[8] == '_'; // 20251120_045859-Name.png
			for (int i = 0; i < 15 && dated; i++) dated = i == 8 || isdigit((unsigned char)n[i]);
			if (dated)
			{
				s.date = n.substr(0, 4) + "-" + n.substr(4, 2) + "-" + n.substr(6, 2) + " " + n.substr(9, 2) + ":" + n.substr(11, 2);
				if (n[15] == '-') s.name = s.name.substr(16);
			}
			o.push_back({ n, s });
		}
		closedir(h);
	}
	std::sort(o.begin(), o.end(), [](const std::pair<std::string, FeShot> &a, const std::pair<std::string, FeShot> &b) { return a.first > b.first; });
	std::vector<FeShot> r;
	for (auto &i : o) r.push_back(i.second);
	return r;
}
