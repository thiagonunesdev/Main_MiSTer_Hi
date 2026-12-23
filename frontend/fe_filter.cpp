#include "fe_filter.h"

#include <ctype.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <algorithm>
#include <mutex>
#include <set>
#include <thread>
#ifdef __linux__
#include <sys/resource.h>
#include <sys/syscall.h>
#endif

#include "fe_text.h"
#include "fe_user.h"

#define FE_ARCADE FE_DATA "arcade.txt"
#ifndef FE_INFO
#define FE_INFO "/media/fat/frontend/info/"
#endif

// The databases name the same thing in many ways; the first word found decides
static const char *genres[] = { "Action", "Adventure", "Beat'em up", "Board and cards", "Educational", "Fighting", "Music", "Other", "Pinball", "Platform", "Puzzle", "Racing", "Role-playing", "Shooter", "Simulation", "Sports", "Strategy" };
static const struct { const char *word, *genre; } words[] =
{
	{ "beat", "Beat'em up" }, { "brawler", "Beat'em up" }, { "scrolling", "Beat'em up" }, { "hack", "Beat'em up" },
	{ "pinball", "Pinball" }, { "lander", "Shooter" },
	{ "platform", "Platform" }, { "run & gun", "Shooter" }, { "shoot", "Shooter" }, { "shmup", "Shooter" }, { "gun", "Shooter" }, { "space", "Shooter" },
	{ "role", "Role-playing" }, { "rpg", "Role-playing" }, { "fight", "Fighting" }, { "versus", "Fighting" },
	{ "racing", "Racing" }, { "driving", "Racing" },
	{ "sport", "Sports" }, { "ball and paddle", "Puzzle" }, { "ball", "Sports" }, { "tennis", "Sports" }, { "boxing", "Sports" }, { "wrestling", "Sports" }, { "golf", "Sports" }, { "fishing", "Sports" }, { "hockey", "Sports" }, { "soccer", "Sports" },
	{ "puzzle", "Puzzle" }, { "maze", "Puzzle" }, { "breakout", "Puzzle" }, { "tetris", "Puzzle" },
	{ "strategy", "Strategy" }, { "simulat", "Simulation" },
	{ "horror", "Adventure" }, { "adventure", "Adventure" }, { "novel", "Adventure" }, { "interactive", "Adventure" }, { "laserdisc", "Adventure" },
	{ "educat", "Educational" }, { "music", "Music" }, { "danc", "Music" }, { "rhythm", "Music" },
	{ "board", "Board and cards" }, { "card", "Board and cards" }, { "chess", "Board and cards" }, { "shogi", "Board and cards" }, { "mahjong", "Board and cards" }, { "gambling", "Board and cards" }, { "casino", "Board and cards" }, { "quiz", "Board and cards" }, { "party", "Board and cards" }, { "mini game", "Board and cards" },
	{ "action", "Action" }, { "arena", "Action" }, { "climb", "Platform" },
};
static const int GENRES = sizeof(genres) / sizeof(*genres);

const char *fe_genre_name(int g) { return g < 0 || g >= GENRES ? "" : genres[g]; }

FeFact fe_fact_of(const FeRaw &r)
{
	FeFact f;
	const int y = atoi(r.year.c_str());
	if (y > 1950 && y < 2100) f.year = (short)y;
	// "4", "1-4", "2 (alternating)"
	const char *p = r.players.c_str();
	int n = atoi(p);
	const char *dash = strchr(p, '-');
	if (dash && isdigit((unsigned char)dash[1])) n = atoi(dash + 1);
	f.players = (unsigned char)std::max(0, std::min(n, 99));
	std::string g = r.genre;
	for (auto &c : g) c = tolower((unsigned char)c);
	if (g.empty()) return f;
	const char *name = "Other";
	for (auto &w : words) if (g.find(w.word) != std::string::npos) { name = w.genre; break; }
	for (int i = 0; i < GENRES; i++) if (!strcmp(genres[i], name)) f.genre = (signed char)i;
	return f;
}

std::map<std::string, FeRaw> fe_arcade_info(const std::string &root, const FeLibrary &l, std::atomic<int> &percent)
{
	static std::mutex one; // the library may change meanwhile
	std::lock_guard<std::mutex> lock(one);
	std::map<std::string, FeRaw> known, o;
	const std::string t = fe_read_file(FE_ARCADE);
	for (size_t p = 0, e; (e = t.find('\n', p)) != std::string::npos; p = e + 1)
	{
		std::string f[5];
		int n = 0;
		for (size_t i = p; i < e; i++) { if (t[i] == '\t') { if (++n > 4) break; } else f[n] += t[i]; }
		if (n == 4) known[f[0]] = FeRaw{ f[2], f[3], f[4], f[1] };
	}
	std::vector<const FeGame*> all;
	for (auto &g : l.games) if (g.sys < 0) all.push_back(&g);
	const auto save = [&]
	{
		std::string s;
		for (auto &i : known) s += i.first + "\t" + i.second.set + "\t" + i.second.year + "\t" + i.second.genre + "\t" + i.second.players + "\n";
		fe_write_file(FE_ARCADE, s);
	};
	int fresh = 0;
	for (size_t i = 0; i < all.size(); i++)
	{
		const std::string &p = all[i]->path;
		auto k = known.find(p);
		if (k == known.end())
		{
			FeRaw r = fe_raw_info("", "", p[0] == '/' ? p : root + "/" + p);
			for (auto *s : { &r.year, &r.genre, &r.players, &r.set }) for (auto &c : *s) if ((unsigned char)c < ' ') c = ' ';
			k = known.emplace(p, r).first;
			if (++fresh % 200 == 0) save(); // a game may start at any moment
		}
		o[p] = k->second;
		percent = (int)(i * 100 / all.size());
	}
	if (fresh) save();
	return o;
}

static std::mutex facts_lock;
static std::shared_ptr<const FeFacts> facts;
static std::shared_ptr<const FeLibrary> facts_for; // being read
static std::atomic<int> percent{0};

std::shared_ptr<const FeFacts> fe_facts() { std::lock_guard<std::mutex> l(facts_lock); return facts && facts->lib == fe_library() ? facts : nullptr; }
int fe_facts_percent() { return percent; }

static void facts_thread(std::string root, std::shared_ptr<const FeLibrary> lib)
{
	cpu_set_t set; CPU_ZERO(&set); CPU_SET(0, &set);
	pthread_setaffinity_np(pthread_self(), sizeof(set), &set);
#ifdef __linux__
	setpriority(PRIO_PROCESS, syscall(SYS_gettid), 15); // after the covers
#endif
	auto f = std::make_shared<FeFacts>();
	f->lib = lib;
	f->of.resize(lib->games.size());
	const auto arcade = fe_arcade_info(root, *lib, percent);
	std::vector<int> order; // one console after the other: their files are large
	for (int i = 0; i < (int)lib->games.size(); i++) order.push_back(i);
	std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return lib->games[a].sys < lib->games[b].sys; });
	for (int i : order)
	{
		const FeGame &g = lib->games[i];
		if (g.sys < 0) { auto a = arcade.find(g.path); if (a != arcade.end()) f->of[i] = fe_fact_of(a->second); }
		else f->of[i] = fe_fact_of(fe_raw_info(g.base, std::string(FE_INFO) + fe_sys_folder(g.sys) + ".txt", ""));
	}
	std::lock_guard<std::mutex> l(facts_lock);
	if (facts_for != lib) return; // the games have changed meanwhile: another thread reads them
	percent = 100;
	facts = f;
}

void fe_facts_start(const std::string &root)
{
	auto lib = fe_library();
	std::lock_guard<std::mutex> l(facts_lock);
	if (!lib || facts_for == lib) return;
	facts_for = lib;
	percent = 0;
	std::thread(facts_thread, root, lib).detach();
}

std::vector<int> fe_filter_values(const FeFacts &f, int row)
{
	std::vector<int> o;
	if (row == FE_BY_ORDER) return { 0, 1, 2 };
	o.push_back(FE_ANY);
	if (row == FE_BY_PLAYERS) { o.insert(o.end(), { 1, 2, 3, 4 }); return o; }
	std::set<int> have, tens;
	for (size_t i = 0; i < f.of.size(); i++)
	{
		if (row == FE_BY_SYSTEM) have.insert(f.lib->games[i].sys);
		else if (row == FE_BY_GENRE) { if (f.of[i].genre >= 0) have.insert(f.of[i].genre); }
		else if (f.of[i].year) { have.insert(f.of[i].year); tens.insert(f.of[i].year / 10 * 10); }
	}
	for (int t : tens) o.push_back(-t);
	const size_t from = o.size();
	o.insert(o.end(), have.begin(), have.end());
	if (row == FE_BY_SYSTEM || row == FE_BY_GENRE) std::sort(o.begin() + from, o.end(), [&](int a, int b) { return strcasecmp(fe_filter_text(row, a).c_str(), fe_filter_text(row, b).c_str()) < 0; });
	return o;
}

std::string fe_filter_text(int row, int v)
{
	char b[64];
	if (row == FE_BY_ORDER) return tr(v == 1 ? "Most played" : v == 2 ? "Year" : "Name");
	if (v == FE_ANY) return tr("All");
	switch (row)
	{
	case FE_BY_SYSTEM: return fe_sys_title(v);
	case FE_BY_GENRE: return tr(fe_genre_name(v));
	case FE_BY_PLAYERS: return tr(v == 1 ? "1 player" : v == 2 ? "2 or more" : v == 3 ? "3 or more" : "4 or more");
	}
	if (v > 0) return std::to_string(v);
	snprintf(b, sizeof(b), tr("%d to %d"), -v, -v + 9);
	return b;
}

std::vector<int> fe_filter(const FeFacts &f, const FeFilter &w)
{
	std::vector<int> o;
	const int *v = w.v;
	for (int i = 0; i < (int)f.of.size(); i++)
	{
		const FeFact &a = f.of[i];
		if (v[FE_BY_SYSTEM] != FE_ANY && f.lib->games[i].sys != v[FE_BY_SYSTEM]) continue;
		if (v[FE_BY_GENRE] != FE_ANY && a.genre != v[FE_BY_GENRE]) continue;
		if (v[FE_BY_YEAR] != FE_ANY && (v[FE_BY_YEAR] > 0 ? a.year != v[FE_BY_YEAR] : a.year / 10 * 10 != -v[FE_BY_YEAR])) continue;
		const int p = v[FE_BY_PLAYERS];
		if (p != FE_ANY && (p == 1 ? a.players != 1 : a.players < p)) continue;
		o.push_back(i);
	}
	if (v[FE_BY_ORDER] == 1)
	{
		std::map<int, uint32_t> t;
		const auto times = fe_times();
		if (!times.empty()) for (int i : o) { const auto x = times.find(fe_time_key(f.lib->games[i])); if (x != times.end()) t[i] = x->second; }
		std::stable_sort(o.begin(), o.end(), [&](int a, int b)
		{
			const auto i = t.find(a), j = t.find(b);
			return (i == t.end() ? 0 : i->second) > (j == t.end() ? 0 : j->second);
		});
	}
	else if (v[FE_BY_ORDER] == 2) std::stable_sort(o.begin(), o.end(), [&](int a, int b) { return (f.of[a].year ? f.of[a].year : 9999) < (f.of[b].year ? f.of[b].year : 9999); });
	return o;
}
