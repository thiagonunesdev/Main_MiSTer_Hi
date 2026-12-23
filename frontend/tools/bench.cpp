// How long things take on this MiSTer, with the games and covers that are on its card.
//
//   arm-none-linux-gnueabihf-g++ -std=gnu++14 -O3 -mcpu=cortex-a9 -mfpu=neon -Ifrontend -DFE_DATA='"/tmp/hi_bench/"' \
//     -o bench frontend/tools/bench.cpp frontend/fe_{view,image,info,text,user,library,filter}.cpp charrom.cpp -lpthread
//
// Copy it to /tmp of the MiSTer and start it there in the main menu: ./bench
// It reads the card and writes only to /tmp/hi_bench. "cold": the caches of Linux are emptied first,
// as after switching on. Everything runs on core 0, where the frontend does this work too.
#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <algorithm>
#include <string>
#include <vector>
#include "fe_filter.h"
#include "fe_image.h"
#include "fe_info.h"
#include "fe_library.h"
#include "fe_view.h"

extern unsigned char charfont[256][8];
int FileLoad(const char*, void*, int) { return 0; } // for charrom.cpp, which can load another font

static double now() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }

static void forget()
{
	sync();
	if (FILE *f = fopen("/proc/sys/vm/drop_caches", "w")) { fputs("3", f); fclose(f); }
}

static void row(const char *what, std::vector<double> t)
{
	if (t.empty()) return;
	std::sort(t.begin(), t.end());
	printf("| %s | %.1f ms | %.1f ms | %d |\n", what, t[t.size() / 2], t[std::min(t.size() - 1, t.size() * 95 / 100)], (int)t.size());
	fflush(stdout);
}

static std::vector<std::string> pictures(const std::string &root)
{
	std::vector<std::string> o;
	if (DIR *d = opendir(root.c_str()))
	{
		while (dirent *e = readdir(d)) if (e->d_name[0] != '.' && e->d_type == DT_DIR)
			if (DIR *h = opendir((root + "/" + e->d_name).c_str()))
			{
				while (dirent *f = readdir(h)) if (strcasestr(f->d_name, ".png") || strcasestr(f->d_name, ".jpg")) o.push_back(root + "/" + e->d_name + "/" + f->d_name);
				closedir(h);
			}
		closedir(d);
	}
	std::sort(o.begin(), o.end());
	return o;
}

int main()
{
	const char *root = "/media/fat";
	cpu_set_t set; CPU_ZERO(&set); CPU_SET(0, &set);
	sched_setaffinity(0, sizeof(set), &set);
	mkdir("/tmp/hi_bench", 0755);

	printf("| What | Typical | 95%% below | Times |\n|---|---|---|---|\n");
	double a;
	FeLibrary l;
	std::vector<double> t;
	for (int i = 0; i < 5; i++) { forget(); a = now(); l = fe_library_scan(root); t.push_back(now() - a); }
	row("Find all games, cold", t);
	t.clear();
	for (int i = 0; i < 5; i++) { a = now(); fe_library_scan(root); t.push_back(now() - a); }
	row("Find all games again", t);
	t.clear();
	fe_library_start(root, false);
	while (!fe_library()) usleep(1000);
	usleep(300000); // it is written now
	for (int i = 0; i < 10; i++) { a = now(); FeLibrary x = l; fe_library_index(x); t.push_back(now() - a); }
	row("Sort the list of games", t);
	t.clear();
	for (auto *q : { "S", "SO", "SON", "SONIC", "MARIO", "STREET", "ZELDA", "X", "METAL", "KING" }) { a = now(); fe_search(l, q); t.push_back(now() - a); }
	row("Search, for each letter", t);

	forget();
	a = now();
	fe_facts_start(root);
	while (!fe_facts()) usleep(2000);
	row("Prepare the filter, the very first time", { now() - a });
	auto f = fe_facts();
	t.clear();
	for (int g = 0; g < 17; g++) { FeFilter w; w.v[FE_BY_GENRE] = g; a = now(); fe_filter(*f, w); t.push_back(now() - a); }
	row("Filter by genre", t);

	// Drawing: one frame for each move of the cursor
	FeImage bg;
	fe_game_background(bg, 1920, 1080, nullptr, 0, 0);
	static FeState s;
	static FeOsdText osd;
	s.visible = s.menu_core = s.home = s.is_list = s.games = 1;
	s.size = 16; s.extra = -1; s.kb = -1; s.total = s.count = FE_ENTRIES;
	strcpy(s.path, "games/SNES"); strcpy(s.place, "SNES");
	for (int i = 0; i < s.count; i++) { snprintf(s.entry[i].name, sizeof(s.entry[i].name), "Name of a game %d (USA)", i); s.entry[i].game = 1; }
	FeView view(charfont);
	FeSide none;
	none.pending = true;
	view.render(s, osd, bg, 1, 1920, 1080, none);
	t.clear();
	for (int i = 0; i < 40; i++)
	{
		s.selected = i % s.count;
		none.key = "k" + std::to_string(i);
		a = now(); view.render(s, osd, bg, 1, 1920, 1080, none); t.push_back(now() - a);
	}
	row("Draw a move of the cursor, 1080p", t);

	std::vector<std::string> all = pictures("/media/fat/covers"), some;
	for (size_t i = 0; i < 100 && all.size(); i++) some.push_back(all[i * all.size() / 100]);
	std::vector<double> draw;
	double size = 0;
	if (some.size()) // the view learns the size of the box from the first one; before that it does not scale
	{
		FeCover c;
		fe_load_image(some[0].c_str(), c.img);
		FeSide d;
		d.key = "first"; d.data = &c;
		view.render(s, osd, bg, 1, 1920, 1080, d);
	}
	for (int pass = 0; pass < 2; pass++)
	{
		if (!pass) forget();
		t.clear();
		for (auto &p : some)
		{
			FeCover c;
			a = now();
			if (!fe_load_image(p.c_str(), c.img)) continue;
			fe_trim(c.img);
			view.prepare(c);
			t.push_back(now() - a);
			if (!pass) continue;
			struct stat st;
			if (!stat(p.c_str(), &st)) size += st.st_size;
			FeSide d;
			d.key = p; d.data = &c;
			a = now(); view.render(s, osd, bg, 1, 1920, 1080, d); draw.push_back(now() - a);
		}
		row(pass ? "Load a cover again" : "Load a cover, cold", t);
	}
	row("Draw a cover, 1080p", draw);
	printf("\n%d games, %d covers, %.0f KB each\n", (int)l.games.size(), (int)all.size(), draw.empty() ? 0 : size / draw.size() / 1024);
	fflush(stdout);
	_exit(0);
}
