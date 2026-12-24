#include "fe_day.h"

#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#ifdef __linux__
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <unordered_set>

#include "fe_covers.h"
#include "fe_info.h"
#include "fe_state.h"

#define FE_STORY_INDEX "index.txt" // lines "SNES/chronotrigger": the stories with a text
#define FE_DAY_SEEN FE_DATA "day_seen.txt"
#ifndef FE_DAY_CLOCK
#define FE_DAY_CLOCK 25 // seconds after power on that the network may take to set the clock
#endif

static std::vector<std::string> split(const std::string &s, char by)
{
	std::vector<std::string> o;
	for (size_t p = 0, e; ; p = e + 1)
	{
		e = s.find(by, p);
		o.push_back(s.substr(p, e == std::string::npos ? e : e - p));
		if (e == std::string::npos) return o;
	}
}

std::vector<FeDayText> fe_day_read(const std::string &file)
{
	std::vector<FeDayText> o;
	for (auto &line : split(fe_read_file(file), '\n'))
	{
		if (line.empty() || line[0] == '#') continue;
		const std::vector<std::string> f = split(line.back() == '\r' ? line.substr(0, line.size() - 1) : line, '|');
		if (f.size() != 9) continue;
		FeDayText t;
		t.folder = f[0]; t.title = f[2]; t.year = f[3]; t.genre = f[4]; t.players = f[5]; t.stars = atoi(f[6].c_str()); t.text[0] = f[7]; t.text[1] = f[8];
		for (auto &n : split(f[1], ';')) { const std::string k = fe_title_key(n); if (!k.empty()) t.keys.push_back(k); }
		if (t.keys.empty()) continue;
		t.id = t.folder + "/" + t.keys[0];
		o.push_back(t);
	}
	return o;
}

// Which version of a game is the one to show. Below zero: none of its kind
static int fitness(const FeGame &g)
{
	for (auto *bad : { "(Beta", "(Proto", "(Demo", "(Sample", "(Hack", "(Pirate", "(Unl", "(Aftermarket", "bootleg", "(Disc 2", "(Disc 3", "(Disc 4", "(Side B" })
		if (strcasestr(g.base.c_str(), bad) || strcasestr(g.name.c_str(), bad)) return -1;
	int n = 200;
	const std::string &b = g.sys < 0 ? g.name : g.base;
	if (b.find("USA") != std::string::npos || b.find("World") != std::string::npos || b.find("(US") != std::string::npos) n += 30;
	else if (b.find("Euro") != std::string::npos) n += 20;
	if (g.sys < 0 && b.find("(Japan") != std::string::npos) n -= 5; // in English when there is a choice
	if (b.find('[') != std::string::npos) n -= 60;
	for (auto *odd : { "_alternatives", "_Offset", "_Hacks", " Hacks" }) if (strcasestr(g.path.c_str(), odd)) n -= 60;
	for (char c : g.path) if (c == '/') n -= 3;
	return std::max(0, n - (int)std::min((size_t)60, b.size()) / 4);
}

std::vector<int> fe_day_match(const FeLibrary &l, const std::vector<FeDayText> &t)
{
	std::multimap<std::string, int> index; // folder/title
	for (int i = 0; i < (int)t.size(); i++) for (auto &k : t[i].keys) index.insert({ t[i].folder + "/" + k, i });
	std::vector<int> o(t.size(), -1), best(t.size(), -1);
	for (int i = 0; i < (int)l.games.size(); i++)
	{
		const FeGame &g = l.games[i];
		const char *folder = fe_sys_folder(g.sys);
		int fit = -2;
		for (const std::string &k : { fe_title_key(g.name), fe_title_key(g.base) })
		{
			const auto r = index.equal_range(std::string(folder) + "/" + k);
			for (auto e = r.first; e != r.second; ++e)
			{
				if (fit == -2) fit = fitness(g);
				if (fit > best[e->second]) { best[e->second] = fit; o[e->second] = i; }
			}
			if (g.name == g.base) break;
		}
	}
	return o;
}

bool fe_story(const std::string &folder, const std::string &console, const std::vector<std::string> &keys, std::string text[2], int *stars)
{
	FILE *f = fopen((folder + console + ".txt").c_str(), "rb");
	if (!f) return false;
	static thread_local char line[3 * FE_STORY];
	bool found = false;
	while (!found && fgets(line, sizeof(line), f))
	{
		char *a = strchr(line, '|'), *b = a ? strchr(a + 1, '|') : nullptr;
		if (!b || line[0] == '#') continue;
		*a = *b = 0;
		for (auto &n : split(line, ';')) if (std::find(keys.begin(), keys.end(), n) != keys.end()) found = true;
		if (!found) continue;
		b[1 + strcspn(b + 1, "\r\n")] = 0;
		if (char *c = strchr(b + 1, '|')) { *c = 0; if (stars) *stars = atoi(c + 1); }
		const char *from[] = { a + 1, b + 1 };
		for (int i = 0; i < 2; i++)
		{
			text[i].clear();
			for (const char *p = from[i]; *p; p++) if (p[0] == '\\' && p[1] == 'n') { text[i] += '\n'; p++; } else text[i] += *p;
		}
	}
	fclose(f);
	return found;
}

// Folders with games of the same machines
static std::string story_folder(const std::string &f)
{
	static const char *same[][2] = { { "Genesis", "MegaDrive" }, { "GAMEBOY2P", "GAMEBOY" }, { "SGB", "GAMEBOY" }, { "GBA2P", "GBA" }, { "GameGear2P", "GameGear" } };
	for (auto &i : same) if (f == i[0]) return i[1];
	return f;
}

bool fe_has_story(const std::string &info, const std::string &console, const std::string &name)
{
	static std::mutex once;
	static std::unordered_set<std::string> all;
	static bool have = false;
	std::lock_guard<std::mutex> l(once);
	if (!have)
	{
		have = true;
		for (auto &t : fe_day_read(info + FE_DAY_TEXTS)) for (auto &k : t.keys) all.insert(t.folder + "/" + k);
		for (auto &i : split(fe_read_file(FE_STORIES FE_STORY_INDEX), '\n')) if (!i.empty()) all.insert(i.back() == '\r' ? i.substr(0, i.size() - 1) : i);
	}
	if (all.empty()) return false;
	const std::string k = fe_title_key(name);
	return !k.empty() && (all.count(console + "/" + k) || all.count(story_folder(console) + "/" + k));
}

bool fe_about(const std::string &info, const FeGame &g, FeDayText &o)
{
	const std::string own = fe_sys_folder(g.sys);
	std::vector<std::string> keys;
	for (const std::string &k : { fe_title_key(g.name), fe_title_key(g.base) }) if (!k.empty()) keys.push_back(k);
	for (const std::string &folder : { own, story_folder(own) })
	{
		o = FeDayText();
		o.folder = folder;
		o.keys = keys;
		for (auto &t : fe_day_read(info + FE_DAY_TEXTS)) if (t.folder == folder)
			for (auto &k : t.keys) if (std::find(keys.begin(), keys.end(), k) != keys.end()) { o = t; return true; }
		if (fe_story(FE_STORIES, folder, keys, o.text, &o.stars)) return true;
		if (folder == story_folder(own)) break;
	}
	return false;
}

static uint32_t mixed(int day, const std::string &id)
{
	uint32_t h = 2166136261u ^ (uint32_t)day * 2654435761u;
	for (unsigned char c : id) h = (h ^ c) * 16777619u;
	h ^= h >> 15; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u;
	return h ^ h >> 16;
}

int fe_day_pick(const std::vector<FeDayText> &t, const std::vector<bool> &can, int day, std::string &seen)
{
	std::map<std::string, int> was; // the last day of each
	std::string last;
	int last_day = 0;
	for (auto &l : split(seen, '\n'))
	{
		const size_t s = l.find(' ');
		if (s == std::string::npos || !atoi(l.c_str())) continue;
		last = l.substr(s + 1);
		last_day = atoi(l.c_str());
		was[last] = last_day;
	}
	const auto find = [&](const std::string &id) { for (int i = 0; i < (int)t.size(); i++) if (can[i] && t[i].id == id) return i; return -1; };
	if (!day || last_day == day) { const int i = find(last); if (i >= 0) return i; }

	int best = -1;
	const std::string console = last.substr(0, last.find('/'));
	for (int turn = 0; turn < 2 && best < 0; turn++)
	{
		if (turn) { was.clear(); seen.clear(); was[last] = last_day; } // all have been here: again from the start
		uint64_t most = 0;
		for (int i = 0; i < (int)t.size(); i++)
		{
			if (!can[i] || was.count(t[i].id)) continue;
			const uint64_t n = ((uint64_t)(t[i].folder != console) << 32 | mixed(day, t[i].id)) + 1; // not the console of yesterday
			if (n > most) { most = n; best = i; }
		}
	}
	if (best < 0) best = find(last); // the only one
	if (best >= 0 && day)
	{
		if (!seen.empty() && seen.back() != '\n') seen += '\n';
		seen += std::to_string(day) + " " + t[best].id + "\n";
	}
	return best;
}

// --- The thread ----------------------------------------------------------------------
static std::mutex lock;
static FeDayGame today;
static std::atomic<bool> busy{false}, fresh{false};

static int day_now() // 0: the clock is not set
{
	const time_t now = time(0);
	struct tm d;
	localtime_r(&now, &d);
	return d.tm_year < 125 ? 0 : (d.tm_year + 1900) * 10000 + (d.tm_mon + 1) * 100 + d.tm_mday;
}

static bool still_there(const FeLibrary &l, const FeGame &g)
{
	for (auto &i : l.games) if (i.path == g.path) return true;
	return false;
}

static void choose(std::string root, std::string info, bool pictures, int day, std::shared_ptr<const FeLibrary> l)
{
#ifdef __linux__
	cpu_set_t set; CPU_ZERO(&set); CPU_SET(0, &set); // the main loop has core 1
	pthread_setaffinity_np(pthread_self(), sizeof(set), &set);
	setpriority(PRIO_PROCESS, syscall(SYS_gettid), 10);
#endif
	std::vector<FeDayText> t = fe_day_read(info + FE_DAY_TEXTS);
	{
		std::set<std::string> known;
		for (auto &i : t) known.insert(i.id);
		for (auto &i : fe_day_read(info + FE_DAY_MORE)) if (known.insert(i.id).second) t.push_back(i);
	}
	const std::vector<int> at = fe_day_match(*l, t);
	const std::string was = fe_read_file(FE_DAY_SEEN, 1 << 16);
	std::string seen = was;
	std::vector<bool> can(t.size());
	for (size_t i = 0; i < t.size(); i++) can[i] = at[i] >= 0;
	int n = -1;
	{
		// the one of today stays, whatever pictures there are
		std::string same = seen;
		const int i = fe_day_pick(t, can, day, same);
		if (i >= 0 && same == seen && !seen.empty()) n = i;
	}
	if (n < 0)
	{
		std::map<std::string, FeCoverDir> dirs;
		std::vector<bool> seen_one(t.size());
		bool any = false;
		if (!pictures) for (size_t i = 0; i < t.size(); i++) if (can[i])
		{
			const FeGame &g = l->games[at[i]];
			const std::string set = g.sys < 0 ? fe_mra_setname(root + "/" + g.path) : "";
			for (const std::string &d : { std::string(FE_SCREENS), std::string(FE_COVERS) })
			{
				const std::string dir = d + (g.sys < 0 ? "Mame" : fe_sys_folder(g.sys));
				if (!dirs.count(dir)) dirs[dir].read(dir);
				if (!dirs[dir].find(g.base).empty() || (!set.empty() && !dirs[dir].find(set).empty())) any = seen_one[i] = true;
			}
		}
		n = fe_day_pick(t, any ? seen_one : can, day, seen);
		if (seen != was) fe_write_file(FE_DAY_SEEN, seen);
	}
	FeDayGame r;
	r.state = n < 0 ? FE_DAY_NONE : FE_DAY_READY;
	if (n >= 0)
	{
		r.game = l->games[at[n]];
		r.about = t[n];
		// a game came out in another year in other regions: that of this file, as in the lists
		const std::string year = fe_raw_info(r.game.base, r.game.sys < 0 ? "" : info + fe_sys_folder(r.game.sys) + ".txt", r.game.sys < 0 ? (r.game.path[0] == '/' ? "" : root + "/") + r.game.path : "").year;
		if (year.size() == 4 && isdigit((unsigned char)year[0])) r.about.year = year;
		if (r.about.text[0].empty()) fe_story(FE_STORIES, r.about.folder, r.about.keys, r.about.text);
	}
	{ std::lock_guard<std::mutex> k(lock); today = r; }
	fresh = true;
	busy = false;
}

bool fe_day_poll(const std::string &root, const std::string &info, bool pictures)
{
	static time_t next = 0;
	static int day = -1;
	static std::shared_ptr<const FeLibrary> of;
	struct timespec up;
	clock_gettime(CLOCK_MONOTONIC, &up);
	if (fresh.exchange(false)) return true;
	if (up.tv_sec < next || busy) return false;
	next = up.tv_sec + 1;
	auto l = fe_library();
	if (!l) return false;
	const int now = day_now();
	if (!now && up.tv_sec < FE_DAY_CLOCK) return false;
	if (now == day || (!now && day > 0))
	{
		if (l == of) return false;
		// the card has been read again: only when the game is gone, or there was none
		std::lock_guard<std::mutex> k(lock);
		if (today.state == FE_DAY_READY && still_there(*l, today.game)) { of = l; return false; }
	}
	day = now;
	of = l;
	busy = true;
	std::thread(choose, root, info, pictures, now, l).detach();
	return false;
}

FeDayGame fe_day() { std::lock_guard<std::mutex> l(lock); return today; }
