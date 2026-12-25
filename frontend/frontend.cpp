// Bridge between MiSTer and the frontend view.
//
// Main thread: keeps FeState up to date from the hooks and switches the framebuffer on and off.
// Render thread: draws. Cover thread: loads artwork. Only the main thread talks to the FPGA.
//
// A single framebuffer page is used and updated in place. It is RGB565: that halves the
// memory traffic of the scaler, which competes with the running core for DDR3.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <pthread.h>
#include <sched.h>
#include <time.h>
#ifdef __GLIBC__
#include <malloc.h>
#endif
#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#ifdef __linux__
#include <sys/mman.h>
#endif
#include <sys/stat.h>
#include <sys/statvfs.h>
#ifdef __linux__
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <signal.h>
#endif
#include <linux/fb.h>
#include <linux/input.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <thread>

#include "frontend.h"
#include "../menu.h"
#include "fe_view.h"
#include "fe_live.h"
#include "fe_tint.h"
#include "fe_info.h"
#include "fe_ini.h"
#include "fe_day.h"
#include "fe_news.h"
#include "fe_box.h"
#include "fe_crash.h"
#include "fe_lens.h"
#include "fe_library.h"
#include "fe_covers.h"
#include "fe_match.h"
#include "fe_filter.h"
#include "fe_manual.h"
#include "fe_text.h"
#include "fe_user.h"

#include "../audio.h"
#include "../battery.h"
#include "../cfg.h"
#include "../charrom.h"
#include "../file_io.h"
#include "../fpga_io.h"
#include "../hardware.h"
#include "../input.h"
#include "../osd.h"
#include "../scaler.h"
#include "../shmem.h"
#include "../spi.h"
#include "../user_io.h"
#include "../support/arcade/mra_loader.h"
#include "../video.h"

#define FE_DISABLE_FILE "/media/fat/frontend/disabled"
#ifndef FE_SHOTS_DIR
#define FE_SHOTS_DIR    "/media/fat/screenshots"
#endif
#ifndef FE_SYSTEMS
#define FE_SYSTEMS      "/media/fat/frontend/systems/"
#endif
#ifndef FE_INFO
#define FE_INFO         "/media/fat/frontend/info/"
#endif
#ifndef FE_MGL
#define FE_MGL          "/tmp/frontend.mgl"
#endif
#ifndef FE_CMDLINE
#define FE_CMDLINE      "/proc/self/cmdline"
#endif
#define FE_WATCHDOG_MS  5000
#ifndef FE_FORGET_MS
#define FE_FORGET_MS    30000 // the menu of a game is closed that long: its memory goes back
#endif
#define FE_PREVIEW_MS   150
#define FE_LETTER_MS    170 // from letter to letter while a direction is held
#define FE_WALLPAPER_MS 15000 // a 4K picture takes more than 3 seconds; the TV static stays meanwhile
// The Linux framebuffer driver owns the first 8 MB, which is page 0 and the start of page 1,
// and clears them on every mode change. Page 2 is out of its reach.
// Never set a mode that needs more than those 8 MB: it crashes the kernel.
#define FE_PAGE         2

struct Job
{
	FeState st;
	int w, h;
	unsigned session; // changes each time the overlay opens
	int out_w, out_h; // video output
	FeOsdText osd;    // main menu screens other than the file browser
	char file[256];   // selected file name, for artwork
	int game_w, game_h;      // size on the screen, or 0: the scaler knows it
	bool small;              // the live game behind the menu, in pages with the lines of the game
	int photo;               // changes when the game has to be photographed again
	FeCoreFb core_fb;        // where the game is, when the core makes the picture itself
	FeLensSetup before, now; // of the scaler: as it was saved, and with the file under the cursor
};

// --- Main thread state --------------------------------------------------------
static int  fe_state = 0;        // 0 = undecided, 1 = active, -1 = off
static Job  cur, sent;
static int  extra = -1;          // selected FE_ item of the main menu
// Lists of our own, over the file browser
enum { NO_PANEL, SYSTEMS_PANEL, SEARCH_PANEL, FILTER_PANEL, GAMES_PANEL, LISTS_PANEL, SHOTS_PANEL, OPTIONS_PANEL, COLLECT_PANEL, NAME_PANEL, GAME_PANEL };
enum { GAME_MANUAL, GAME_COLLECTIONS, GAME_FAVORITE }; // rows of GAME_PANEL
static int  panel = NO_PANEL;
static FeOptions options;
static bool touched = true;
static unsigned long letter_timer = 0;
static bool rail_on = false; // the cursor is in the letters beside the list
static std::atomic<bool> terminal(false); // the Linux console owns the screen
static bool shown = false;       // the overlay is on screen
static bool small_shown = false; // as a small page
static bool own = false;         // the current screen is ours, not the stock OSD
static bool bypass = false;
static bool live = false;        // during a game: the stock OSD is on HDMI
static unsigned long watchdog = 0;
static bool message = false;     // the OSD shows a message, and no menu
static bool zoom = false;
static bool peek = false;        // the game itself instead of ours, while a button is held

// --- Shared -------------------------------------------------------------------
static std::mutex mtx;
static std::condition_variable cv;
static Job  job;
static std::atomic<bool> job_new{false}; // asked for without the lock while drawing
static std::atomic<bool> cover_new{false};
static std::atomic<bool> repaint{false};     // the page was overwritten by somebody else
static std::atomic<unsigned> drawn_session{0}; // the page holds a frame of this session
static std::atomic<bool> drawn_small{false};   // and it is a small one
static std::atomic<bool> small_go{false};      // small pages are wanted, one after the other
static std::atomic<int> small_new{-1};         // the page that is ready, until the scaler was told
static std::atomic<int> small_fps{0}, small_ms{0}, small_odd{0}; // odd: frames of the game shown twice or left out, in the last second
static std::atomic<int> small_lines{0};        // of that page
static std::atomic<bool> closed{true}; // the menu, during a game
std::atomic<int> fe_forgot{0};

static std::mutex cmtx;
static std::condition_variable ccv;
static std::string cover_want, cover_have;
static std::shared_ptr<FeCover> cover_img;             // what cover_have says, maybe only the facts yet
static bool cover_partial = false;
static std::vector<std::string> cover_near;            // the games around the cursor, nearest first
static std::string cover_tabs[2];                       // what the other tabs open with: the last game, the game of the day
struct Ready { std::string key; std::shared_ptr<FeCover> c; size_t bytes; };
static std::vector<Ready> ready;                       // complete ones, the latest at the end
static const size_t READY_BYTES = 64 << 20;
static std::chrono::steady_clock::time_point cover_moved; // when the cursor asked for the last one
static bool cover_quick = false;                         // and that was right after the one before
static std::shared_ptr<FeImage> wallpaper;
static std::string wallpaper_from; // its file
static FeView view(charfont);
static std::atomic<bool> wallpaper_done{false};
static bool wallpaper_known = false; // the menu has said which background it wants

static void setstr(char *d, const char *s, size_t n) { strncpy(d, s ? s : "", n - 1); d[n - 1] = 0; }

// --- Artwork thread -----------------------------------------------------------
static bool is_picture(const std::string &n)
{
	size_t d = n.find_last_of('.');
	const char *e = (d == std::string::npos) ? "" : n.c_str() + d;
	return !strcasecmp(e, ".png") || !strcasecmp(e, ".jpg") || !strcasecmp(e, ".jpeg");
}

// The folders of the last ones are kept: a list may mix the games of several consoles. Only for the artwork thread
struct Folder { FeCoverDir in; long long time; };
static std::list<Folder> folders;
static const size_t FOLDERS = 10;

static FeCoverDir &folder_of(const std::string &dir)
{
	struct stat s;
	const long long time = stat(dir.c_str(), &s) ? 0 : (long long)s.st_mtime;
	auto i = folders.begin();
	while (i != folders.end() && i->in.dir != dir) ++i;
	if (i != folders.end()) folders.splice(folders.begin(), folders, i);
	else
	{
		if (folders.size() >= FOLDERS) folders.pop_back();
		folders.emplace_front();
		folders.front().time = -1;
	}
	Folder &f = folders.front();
	if (f.time != time) { f.in.read(dir); f.time = time; }
	return f.in;
}
static std::vector<std::pair<std::string, std::string>> cover_added; // folder and file, downloaded a moment ago; cmtx

static std::atomic<int> cover_kind{FE_GET_NOTHING}; // the option, for the artwork thread

// The card starts to read the file, and nobody waits for it
static void read_ahead(const std::string &file)
{
#ifdef __linux__
	const int fd = open(file.c_str(), O_RDONLY | O_CLOEXEC);
	if (fd < 0) return;
	posix_fadvise(fd, 0, 0, POSIX_FADV_WILLNEED);
	close(fd);
#else
	(void)file;
#endif
}

// With soon the file is only read ahead: true when there is one
static std::shared_ptr<FeCover> load_cover(const std::string &base, bool *soon = nullptr, int only = 0) // only: FE_GET_COVERS or FE_GET_SCREENS
{
	const size_t sl = base.find_last_of('/');
	const std::string d = base.substr(0, sl);
	{
		std::lock_guard<std::mutex> l(cmtx);
		for (auto &i : cover_added) for (auto &c : folders) if (i.first == c.in.dir) c.in.add(i.second);
		cover_added.clear();
	}
	const FeCoverDir &cover_dir = folder_of(d), &screen_dir = folder_of(FE_SCREENS + d.substr(std::min(d.size(), strlen(FE_COVERS))));
	// The kind the player has chosen, or else the other one
	const bool first = (only ? only : (int)cover_kind) == FE_GET_SCREENS;
	for (const bool screen : { first, !first })
	{
		if (only && screen != first) break;
		const FeCoverDir &in = screen ? screen_dir : cover_dir;
		const std::string f = in.find(base.substr(sl + 1));
		if (soon)
		{
			if (f.empty()) continue;
			read_ahead(in.dir + "/" + f);
			*soon = true;
			return nullptr;
		}
		auto c = std::make_shared<FeCover>();
		if (f.empty() || !fe_load_image((in.dir + "/" + f).c_str(), c->img)) continue;
		if (!screen) fe_trim(c->img);
		return c;
	}
	return nullptr;
}

static bool scene_key(const std::string &k) { return k[0] == '*' || k[0] == '+'; } // the game of the day, the last one

// A cover has arrived, from the thread that downloads them: the game may be on screen without one
static void got_cover(const std::string &folder, const std::string &game, const std::string &file)
{
	{
		std::lock_guard<std::mutex> l(cmtx);
		cover_added.push_back({ FE_COVERS + folder, file });
		const std::string dir = FE_COVERS + (folder.compare(0, 8, "screens/") ? folder : folder.substr(8));
		if (scene_key(cover_have) && !cover_have.compare(1, dir.size() + game.size() + 2, dir + "/" + game + "\n")) cover_partial = true; // the game of the day
		const auto same = [&](const std::string &key) { return key.size() > dir.size() && !key.compare(dir.size() + 1, game.size() + 1, game + "\n"); };
		// other games of the folder may take it too, for want of their own
		const auto bare = [&](const std::string &key, const std::shared_ptr<FeCover> &c) { return !key.compare(0, dir.size() + 1, dir + "/") && (same(key) || !(c && c->img.ok())); };
		ready.erase(std::remove_if(ready.begin(), ready.end(), [&](const Ready &r) { return scene_key(r.key) || bare(r.key, r.c); }), ready.end());
		if (bare(cover_have, cover_img) && same(cover_have)) cover_partial = true;
	}
	ccv.notify_one();
}

// How long and when this game was played
static void add_times(std::vector<std::string> &o, const std::string &key)
{
	FeTime t;
	if (!fe_time_of(key, t)) return;
	const std::string played = fe_time_text(t.seconds);
	if (!played.empty()) o.push_back("Played  " + played);
	if (!t.last || played.empty()) return;
	static const char *months[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
	const time_t when = (time_t)t.last;
	struct tm d;
	localtime_r(&when, &d);
	o.push_back("Last    " + std::to_string(d.tm_mday) + " " + tr(months[d.tm_mon]) + " " + std::to_string(d.tm_year + 1900));
}

// Folder contents for the main menu, named and sorted like the file browser does it
static std::vector<std::string> list_folder(const std::string &path)
{
	static std::map<std::string, std::string> names;
	static bool loaded = false;
	if (!loaded)
	{
		loaded = true;
		if (FILE *f = fopen((std::string(getRootDir()) + "/names.txt").c_str(), "r"))
		{
			char line[512];
			while (fgets(line, sizeof(line), f))
			{
				line[strcspn(line, "\r\n")] = 0;
				char *c = strchr(line, ':');
				if (!c) continue;
				*c++ = 0;
				while (*c == ' ') c++;
				if (*c) names.insert({ line, c });
			}
			fclose(f);
		}
	}

	const bool favorites = path.size() > 11 && !strcasecmp(path.c_str() + path.size() - 11, "/_Favorites");
	std::multimap<std::string, std::string> dirs, files;
	if (DIR *h = opendir(path.c_str()))
	{
		while (struct dirent *e = readdir(h))
		{
			std::string n = e->d_name, tag;
			if (n[0] == '.') continue;
			if (e->d_type == DT_DIR)
			{
				if (n[0] != '_') continue;
				n.erase(0, 1);
				tag = "<DIR>";
			}
			else
			{
				const char *x = n.size() > 4 ? n.c_str() + n.size() - 4 : "";
				const bool rbf = !strcasecmp(x, ".rbf");
				if (!rbf && strcasecmp(x, ".mra") && strcasecmp(x, ".mgl")) continue;
				n.resize(n.size() - 4);
				size_t d = n.find("_20");
				if (rbf && d != std::string::npos && n.size() >= d + 9)
				{
					if (!cfg.rbf_hide_datecode) tag = n.substr(d + 3, 2) + "." + n.substr(d + 5, 2) + "." + n.substr(d + 7, 2);
					n.resize(d);
				}
				auto t = names.find(n);
				if (t != names.end()) n = t->second;
				if (favorites) // of which console
				{
					if (!strcasecmp(x, ".mra")) tag = "Arcade";
					else if (!rbf) tag = fe_favorite_console(getRootDir(), "_Favorites/" + std::string(e->d_name));
				}
			}
			std::string key = n;
			for (auto &c : key) c = tolower((unsigned char)c);
			(e->d_type == DT_DIR ? dirs : files).insert({ key, n + "\t" + tag });
		}
		closedir(h);
	}
	std::vector<std::string> o;
	for (auto *m : { &dirs, &files }) for (auto &i : *m) if (o.size() < 40) o.push_back(i.second);
	return o;
}

#ifndef FE_NEXT_WALL_S
#define FE_NEXT_WALL_S 8
#endif
static void to_core0();
static void near_walls(bool hidden);

// menu.png, menu.jpg or a random file of the wallpapers folder, like the stock menu
static std::vector<std::string> all_wallpapers()
{
	std::vector<std::string> all;
	if (DIR *h = opendir((std::string(getRootDir()) + "/wallpapers").c_str()))
	{
		while (struct dirent *e = readdir(h)) if (e->d_name[0] != '.' && is_picture(e->d_name)) all.push_back(e->d_name);
		closedir(h);
	}
	return all;
}

// The one the player turned to, until the power goes off. The files on the card stay as they are
#ifndef FE_MY_WALL
#define FE_MY_WALL "/tmp/frontend_my_wallpaper"
#endif

static bool read_wallpaper(FeImage &img, std::string &from, int w, int h)
{
	const std::string root = std::string(getRootDir()) + "/";
	const std::string mine = fe_read_file(FE_MY_WALL, 1024);
	if (!mine.empty() && fe_load_image((from = mine).c_str(), img, w, h)) return true;
	if (!fe_load_image((from = root + "menu.png").c_str(), img, w, h) && !fe_load_image((from = root + "menu.jpg").c_str(), img, w, h))
	{
		const std::vector<std::string> all = all_wallpapers();
		struct timespec t;
		clock_gettime(CLOCK_MONOTONIC, &t);
		if (all.empty() || !fe_load_image((from = root + "wallpapers/" + all[(t.tv_nsec / 1000 + time(0)) % all.size()]).c_str(), img, w, h)) return false;
	}
	return true;
}

// The next one, as large as the screen, waits in memory until the menu comes back from a game
#ifndef FE_NEXT_WALL
#define FE_NEXT_WALL "/tmp/frontend_wallpaper"
#endif
struct NextWall { char magic[8]; int w, h; long long size, time; char from[512]; };

static bool next_wall_of(const std::string &from, int w, int h, NextWall &n)
{
	struct stat s;
	memset(&n, 0, sizeof(n));
	if (from.size() >= sizeof(n.from) || stat(from.c_str(), &s)) return false;
	memcpy(n.magic, "HIWALL1", 8);
	n.w = w; n.h = h; n.size = s.st_size; n.time = s.st_mtime;
	strcpy(n.from, from.c_str());
	return true;
}

static bool take_wallpaper(int w, int h, FeImage &img)
{
	FILE *f = fopen(FE_NEXT_WALL, "rb");
	if (!f) return false;
	NextWall n, now;
	const std::string root = std::string(getRootDir()) + "/";
	bool ok = fread(&n, sizeof(n), 1, f) == 1 && !memcmp(n.magic, "HIWALL1", 8) && n.w == w && n.h == h && w > 0 && h > 0 && !n.from[sizeof(n.from) - 1];
	ok = ok && next_wall_of(n.from, w, h, now) && !memcmp(&n, &now, sizeof(n)); // the file is still the same
	const std::string mine = fe_read_file(FE_MY_WALL, 1024);
	if (!mine.empty()) ok = ok && mine == n.from;
	else for (const char *own : { "menu.png", "menu.jpg" }) if (ok && root + own != n.from && !access((root + own).c_str(), F_OK)) ok = false;
	if (ok)
	{
		img.resize(w, h);
		ok = fread(img.px.data(), 4, img.px.size(), f) == img.px.size();
	}
	fclose(f);
	unlink(FE_NEXT_WALL); // another one next time
	return ok;
}

static void next_wallpaper(int w, int h)
{
	to_core0();
#ifdef __linux__
	setpriority(PRIO_PROCESS, syscall(SYS_gettid), 19);
#endif
	while (true) // when the menu has been on screen for a while, and with a wallpaper
	{
		sleep(FE_NEXT_WALL_S);
		std::lock_guard<std::mutex> l(mtx);
		if (job.st.wallpaper == 1 && job.w == w && job.h == h) break;
	}
	near_walls(false);
	struct statvfs v;
	if (statvfs("/tmp", &v) || (unsigned long long)v.f_bavail * v.f_bsize < 64ull << 20) return;
	FeImage img, all;
	std::string from;
	NextWall n;
	if (!read_wallpaper(img, from, w, h) || !next_wall_of(from, w, h, n)) return;
	if (img.w == w && img.h == h) all = std::move(img); else fe_scale(img, all, w, h);
	FILE *f = fopen(FE_NEXT_WALL ".new", "wb");
	if (!f) return;
	const bool ok = fwrite(&n, sizeof(n), 1, f) == 1 && fwrite(all.px.data(), 4, all.px.size(), f) == all.px.size();
	if (fclose(f) || !ok || rename(FE_NEXT_WALL ".new", FE_NEXT_WALL)) unlink(FE_NEXT_WALL ".new");
}

static void load_wallpaper(int w, int h)
{
	auto img = std::make_shared<FeImage>();
	std::string from;
	const bool quick = take_wallpaper(w, h, *img);
	std::thread(next_wallpaper, w, h).detach();
	if (!quick && !read_wallpaper(*img, from, w, h)) return;
	{ std::lock_guard<std::mutex> l(cmtx); wallpaper = img; wallpaper_from = from; }
	{ std::lock_guard<std::mutex> l(mtx); cover_new = true; }
	cv.notify_one();
}

// Left and right while the menu is hidden. A large picture takes more than a second to read, so
// the ones beside it wait in memory, as large as the screen: one when the menu has been open for
// a while, more while it is hidden
struct Turned { int at; std::shared_ptr<FeImage> img; };
static std::mutex wmtx;
static std::condition_variable wcv;
static std::vector<std::string> wall_all;   // sorted
static std::vector<char> wall_bad;          // damaged
static std::vector<Turned> wall_ready;
static int wall_at = -1, wall_way = 1;      // the one that is wanted
static int wall_early = 0;                  // presses before the folder was read
static bool wall_wanted = false, wall_hidden = false, wall_runs = false;

static int wall_beside(int at, int by) // with wmtx locked. The same one if there is no other
{
	const int n = (int)wall_all.size(), step = by > 0 ? 1 : -1;
	for (int left = abs(by); left; left--)
		for (int i = 0; i < n; i++) { at = at < 0 ? (step > 0 ? 0 : n - 1) : (at + step + n) % n; if (!wall_bad[at]) break; }
	return at;
}

static void show_wall(const std::shared_ptr<FeImage> &img, const std::string &from)
{
	if (FILE *f = fopen(FE_MY_WALL, "wb")) { fputs(from.c_str(), f); fclose(f); }
	{ std::lock_guard<std::mutex> l(cmtx); wallpaper = img; wallpaper_from = from; }
	{ std::lock_guard<std::mutex> l(mtx); cover_new = true; }
	cv.notify_one();
}

static bool room_for_walls()
{
#ifdef __linux__
	const std::string t = fe_read_file("/proc/meminfo", 4096);
	const size_t p = t.find("MemAvailable:");
	return p != std::string::npos && atoi(t.c_str() + p + 13) > 120 << 10;
#else
	return true;
#endif
}

static void wall_thread(int w, int h)
{
	to_core0();
#ifdef __linux__
	setpriority(PRIO_PROCESS, syscall(SYS_gettid), 10);
#endif
	std::vector<std::string> all = all_wallpapers();
	std::sort(all.begin(), all.end());
	const std::string dir = std::string(getRootDir()) + "/wallpapers/";
	std::string now;
	{ std::lock_guard<std::mutex> l(cmtx); now = wallpaper_from; }
	std::unique_lock<std::mutex> l(wmtx);
	wall_all.clear();
	for (auto &i : all) { if (dir + i == now) wall_at = (int)wall_all.size(); wall_all.push_back(dir + i); }
	wall_bad.assign(wall_all.size(), 0);
	if (wall_early && !wall_all.empty()) { wall_at = wall_beside(wall_at, wall_early); wall_wanted = true; }
	wall_early = 0;
	while (!wall_all.empty())
	{
		if (wall_wanted) for (auto &t : wall_ready) if (t.at == wall_at) { wall_wanted = false; show_wall(t.img, wall_all[wall_at]); break; }
		// what is worth to have: the wanted one, those in the same direction, the one before
		int want[5], n = 0;
		if (wall_wanted) want[n++] = wall_at;
		want[n++] = wall_beside(wall_at, wall_way);
		if (wall_hidden) for (int by : { 2, -1, 3 }) want[n++] = wall_beside(wall_at, wall_way * by);
		const auto near_by = [&](int at) { return at == wall_at || std::find(want, want + n, at) != want + n; };
		wall_ready.erase(std::remove_if(wall_ready.begin(), wall_ready.end(), [&](const Turned &t) { return !near_by(t.at); }), wall_ready.end());
		int next = -1;
		for (int i = 0; i < n && next < 0; i++)
			if (!wall_bad[want[i]] && std::none_of(wall_ready.begin(), wall_ready.end(), [&](const Turned &t) { return t.at == want[i]; })) next = want[i];
		if (next < 0 || (!wall_wanted && !room_for_walls())) { wcv.wait(l); continue; }
		const std::string from = wall_all[next];
		l.unlock();
		FeImage img;
		auto fit = std::make_shared<FeImage>();
		const bool ok = fe_load_image(from.c_str(), img, w, h);
		if (ok && (img.w != w || img.h != h)) fe_scale(img, *fit, w, h);
		else if (ok) *fit = std::move(img);
		l.lock();
		if (!ok)
		{
			wall_bad[next] = 1;
			if (wall_wanted && wall_at == next) wall_at = wall_beside(next, wall_way);
			if (std::find(wall_bad.begin(), wall_bad.end(), 0) == wall_bad.end()) wall_wanted = false;
			continue;
		}
		wall_ready.push_back({ next, fit });
	}
	wall_runs = false;
}

static void near_walls(bool hidden)
{
	int w, h;
	{ std::lock_guard<std::mutex> l(mtx); w = job.w; h = job.h; if (job.st.wallpaper != 1 || w <= 0 || h <= 0) return; }
	if (!wallpaper_done) return;
	std::lock_guard<std::mutex> l(wmtx);
	wall_hidden = hidden;
	if (!wall_runs) { wall_runs = true; std::thread(wall_thread, w, h).detach(); }
	wcv.notify_one();
}

// False if there is nothing to turn to
static bool turn_wallpaper(int by)
{
	if (cur.st.wallpaper != 1 || !wallpaper_done) return false;
	near_walls(true);
	std::lock_guard<std::mutex> l(wmtx);
	wall_way = by;
	if (wall_all.empty()) { wall_early += by; return true; } // the folder is being read, or has none
	wall_at = wall_beside(wall_at, by);
	wall_wanted = true;
	for (auto &t : wall_ready) if (t.at == wall_at) { wall_wanted = false; show_wall(t.img, wall_all[wall_at]); break; }
	wcv.notify_one();
	return true;
}

static void to_core0()
{
	// The main loop is pinned to core 1 and threads inherit that.
	cpu_set_t set; CPU_ZERO(&set); CPU_SET(0, &set);
	pthread_setaffinity_np(pthread_self(), sizeof(set), &set);
}

// Both with cmtx locked
static std::shared_ptr<FeCover> find_ready(const std::string &key)
{
	for (auto &i : ready) if (i.key == key) return i.c;
	return nullptr;
}

static void keep_ready(const std::string &key, const std::shared_ptr<FeCover> &c, size_t bytes_of)
{
	for (size_t i = 0; i < ready.size(); i++) if (ready[i].key == key) { ready.erase(ready.begin() + i); break; }
	ready.push_back({ key, c, bytes_of });
	size_t bytes = 0, from = ready.size();
	while (from > 0 && ready.size() - from < 64)
	{
		bytes += ready[from - 1].bytes;
		if (bytes > READY_BYTES && from < ready.size()) break;
		from--;
	}
	ready.erase(ready.begin(), ready.begin() + from);
}

// One copy for all games of a console
static std::shared_ptr<FeCover> console_photo(const std::string &folder)
{
	static std::string of;
	static std::shared_ptr<FeCover> photo;
	if (of == folder) return photo;
	of = folder;
	photo = std::make_shared<FeCover>();
	if (!fe_load_image((FE_SYSTEMS + folder + ".png").c_str(), photo->img)) return photo = nullptr;
	fe_cut_white(photo->img);
	fe_trim(photo->img);
	return photo;
}

// No pictures while the list is scrolling. False if the cursor is on something else now
static bool settled(const std::string &want, int ms)
{
	std::unique_lock<std::mutex> l(cmtx);
	return !ccv.wait_for(l, std::chrono::milliseconds(cover_quick ? ms : 0), [&] { return cover_want != want; });
}

static void cover_thread(bool menu, int w, int h)
{
	to_core0();
	if (menu) load_wallpaper(w, h);
	{ std::lock_guard<std::mutex> l(mtx); wallpaper_done = true; }
	cv.notify_all();
#ifdef __linux__
	setpriority(PRIO_PROCESS, syscall(SYS_gettid), menu ? 0 : 10); // the cursor goes first: in the menu that has more than all others
#endif
	if (!menu) // the first game shall not wait for the lists
	{
		const std::string core = CoreName2 ? CoreName2 : "";
		load_cover(FE_COVERS + core + "/");
		fe_game_info("", FE_INFO + core + ".txt", "");
	}
	while (true)
	{
		std::string want;
		bool ahead = false; // nothing to do for the cursor: get the games around it
		{
			std::unique_lock<std::mutex> l(cmtx);
			ccv.wait(l, [&]
			{
				ahead = false;
				want = cover_want;
				if (want != cover_have || cover_partial) return true;
				ahead = true;
				for (auto &n : cover_near) if (!find_ready(n)) { want = n; return true; }
				return false;
			});
		}
		std::shared_ptr<FeCover> c;
		size_t bytes = 0;
		if (!want.empty() && !strchr("?!@*+", want[0]))
		{
			// <covers>/<folder>/<name> newline <arcade file>
			std::string base = want.substr(0, want.find('\n')), mra = want.substr(want.find('\n') + 1);
			size_t n = base.find_last_of('/'), d = base.find_last_of('/', n - 1);
			auto facts = std::make_shared<FeCover>();
			facts->info = fe_game_info(base.substr(n + 1), FE_INFO + base.substr(d + 1, n - d - 1) + ".txt", mra);
			if (!fe_manual(getRootDir(), mra.empty() ? base.substr(d + 1, n - d - 1) : "Arcade", base.substr(n + 1)).empty())
			{
				auto at = facts->info.begin(); // above the region: the last ones may have no room
				while (at != facts->info.end() && at->compare(0, 6, "Region") && at->compare(0, 7, "Version")) ++at;
				facts->info.insert(at, std::string("Manual  ") + tr("press X"));
			}
			if (fe_has_story(FE_INFO, mra.empty() ? base.substr(d + 1, n - d - 1) : "Arcade", base.substr(n + 1))) facts->info.push_back("Story   X");
			add_times(facts->info, base.substr(d + 1));
			if (menu && folder_of(base.substr(0, n)).empty()) facts->stand = console_photo(base.substr(d + 1, n - d - 1)); // no need to wait
			const std::string set = mra.empty() ? "" : fe_mra_setname(mra);
			if (!ahead)
			{
				{ std::lock_guard<std::mutex> l(cmtx); if (want != cover_want) continue; cover_have = want; cover_img = facts; cover_partial = true; }
				{ std::lock_guard<std::mutex> l(mtx); cover_new = true; }
				cv.notify_one();
				bool soon = false;
				if (!set.empty()) load_cover(base.substr(0, n + 1) + set, &soon);
				if (!soon) load_cover(base, &soon);
				if (!settled(want, 40)) continue;
			}
			if (!set.empty()) c = load_cover(base.substr(0, n + 1) + set);
			if (!c) c = load_cover(base);
			if (!c) c = std::make_shared<FeCover>();
			if (menu && !c->img.ok()) c->stand = console_photo(base.substr(d + 1, n - d - 1));
			c->info = facts->info;
		}
		else if (want[0] == '?')
		{
			if (!settled(want, 120)) continue;
			c = std::make_shared<FeCover>();
			c->info = list_folder(want.substr(1));
		}
		else if (want[0] == '@') // <file> newline <core> newline <date>
		{
			if (!ahead && !settled(want, 40)) continue;
			c = std::make_shared<FeCover>();
			const size_t a = want.find('\n'), b = want.find('\n', a + 1);
			fe_load_image(want.substr(1, a - 1).c_str(), c->img);
			if (b > a + 1) c->info.push_back("System  " + want.substr(a + 1, b - a - 1));
			if (b + 1 < want.size()) c->info.push_back("Date    " + want.substr(b + 1));
		}
		else if (scene_key(want)) // the game of the day, the last one: the key of a game follows
		{
			const std::string base = want.substr(1, want.find('\n') - 1), mra = want.substr(want.find('\n') + 1);
			const size_t n = base.find_last_of('/'), d = base.find_last_of('/', n - 1);
			const std::string set = mra.empty() ? "" : fe_mra_setname(mra);
			const bool last = want[0] == '+';
			std::vector<std::string> times;
			if (last)
			{
				times = fe_game_info(base.substr(n + 1), FE_INFO + base.substr(d + 1, n - d - 1) + ".txt", mra);
				add_times(times, base.substr(d + 1));
				if (!ahead) // the words at once
				{
					auto facts = std::make_shared<FeCover>();
					facts->info = times;
					{ std::lock_guard<std::mutex> l(cmtx); if (want != cover_want) continue; cover_have = want; cover_img = facts; cover_partial = true; }
					{ std::lock_guard<std::mutex> l(mtx); cover_new = true; }
					cv.notify_one();
					if (!settled(want, 40)) continue; // one random game after the other
				}
			}
			const FeDayGame day = last ? FeDayGame() : fe_day();
			if (day.state == FE_DAY_READY && day.game.base == base.substr(n + 1))
			{
				c = std::make_shared<FeCover>();
				c->art = fe_load_image((FE_DAY_ART + day.about.id + ".jpg").c_str(), c->img);
				if (!c->art) c = nullptr;
			}
			if (!c)
			{
				const auto get = [&](int kind)
				{
					std::shared_ptr<FeCover> p;
					if (!set.empty()) p = load_cover(base.substr(0, n + 1) + set, nullptr, kind);
					if (!p) p = load_cover(base, nullptr, kind);
					if (p && p->img.w > 1280) // more than is ever shown
					{
						FeImage less;
						fe_scale(p->img, less, 1280, std::max(1, (int)((int64_t)p->img.h * 1280 / p->img.w)));
						p->img = std::move(less);
					}
					return p;
				};
				c = get(FE_GET_SCREENS);
				auto front = get(FE_GET_COVERS);
				if (c) c->front = front; else if ((c = front)) c->box = true;
			}
			if (!c) { c = std::make_shared<FeCover>(); c->stand = console_photo(mra.empty() ? base.substr(d + 1, n - d - 1) : "Arcade"); }
			c->deep = last;
			c->info = times;
			view.prepare_scene(*c);
			bytes = (c->img.px.size() + c->scaled.px.size() + (c->front ? c->front->img.px.size() : 0)) * 4;
		}
		else if (want[0] == '!')
		{
			c = std::make_shared<FeCover>();
			if (fe_load_image((FE_SYSTEMS + want.substr(1) + ".png").c_str(), c->img)) { fe_cut_white(c->img); fe_trim(c->img); }
		}
		if (ahead) // the cursor has gone somewhere else meanwhile
		{
			std::lock_guard<std::mutex> l(cmtx);
			if (cover_want != want && std::find(cover_near.begin(), cover_near.end(), want) == cover_near.end()) continue;
		}
		if (c && c->img.ok() && !scene_key(want))
		{
			if (c->img.w > 1280) // more than is ever shown
			{
				FeImage less;
				fe_scale(c->img, less, 1280, std::max(1, (int)((int64_t)c->img.h * 1280 / c->img.w)));
				c->img = std::move(less);
			}
			bytes = c->img.px.size() * 4;
			std::string name, system; // <covers>/<system>/<name>
			if (!menu && !strchr("?!@", want[0]))
			{
				const std::string base = want.substr(0, want.find('\n'));
				const size_t n = base.find_last_of('/'), d = base.find_last_of('/', n - 1);
				name = base.substr(n + 1);
				system = base.substr(d + 1, n - d - 1);
				if (system == "Mame") system = "Arcade";
			}
			view.prepare(*c, name, system);
			bytes += (c->scaled.px.size() + c->blur.px.size()) * 4;
		}
		{
			std::lock_guard<std::mutex> l(cmtx);
			if (c && want[0] != '?') keep_ready(want, c, bytes);
			cover_near.erase(std::remove(cover_near.begin(), cover_near.end(), want), cover_near.end()); // one try each
			if (want != cover_want) continue; // for later
			cover_have = want; cover_img = c; cover_partial = false;
		}
		{ std::lock_guard<std::mutex> l(mtx); cover_new = true; }
		cv.notify_one();
	}
}

// What the artwork thread has to provide: ?<folder>, !<console>, or a game
static std::string side_key(const Job &j)
{
	if (j.st.lens) return "";
	if (j.st.is_list)
	{
		const FeState &s = j.st;
		if (s.page || s.search == FE_NAMING) return s.card.key;
		if (s.home && !s.path[0] && s.extra == FE_DAY) return s.card.key[0] ? std::string("*") + s.card.key : "";
		if (s.home && !s.path[0] && s.extra == FE_CONTINUE) return s.card.key[0] ? std::string("+") + s.card.key : "";
		if (s.home && !s.path[0] && s.extra == FE_RANDOM) return s.card.key[0] ? std::string("+") + s.card.key : "";
		const int k = s.selected - s.first;
		if (k >= 0 && k < s.count && s.entry[k].key[0]) return s.entry[k].key;
		if (s.search) return "";
	}
	if ((!j.st.menu_core || j.st.place[0]) && j.st.is_list && j.file[0])
	{
		// ".." shows the console the folder belongs to, and so do the folders inside games/
		const char *g = strcasestr(j.st.path, "games");
		const bool up = !strcmp(j.file, "..");
		if (g && !g[5] && !up) return std::string("!") + j.file;
		if (up) return g && g[5] == '/' ? "!" + std::string(g + 6, strcspn(g + 6, "/")) : "";
	}
	if (!j.st.is_list || !j.file[0] || !strcmp(j.file, "..")) return "";
	const FeState &s = j.st;
	if (s.home && !s.path[0]) return s.extra < 0 ? "?" + std::string(getRootDir()) + "/" + j.file : "";
	int k = s.selected - s.first;
	if (k < 0 || k >= s.count || !s.games || (!s.entry[k].game && !s.entry[k].is_dir)) return "";
	std::string n = j.file, folder = s.place[0] ? s.place : s.core, mra;
	if (!s.entry[k].is_dir)
	{
		size_t dot = n.find_last_of('.');
		std::string ext = (dot == std::string::npos) ? "" : n.substr(dot);
		if (dot != std::string::npos) n.erase(dot);
		if (!strcasecmp(ext.c_str(), ".mra")) { folder = "Mame"; mra = std::string(getRootDir()) + "/" + s.path + "/" + j.file; }
	}
	else if (s.menu_core && !s.entry[k].game) return "";
	else if (n.size() > 4 && !strcasecmp(n.c_str() + n.size() - 4, ".zip")) n.erase(n.size() - 4); // zipped game
	return FE_COVERS + folder + "/" + n + "\n" + mra;
}

// The games around the cursor, nearest first, and more of them where it is going
static void near_keys(const Job &j, std::vector<std::string> &o, int way)
{
	const FeState &s = j.st;
	if (!s.is_list || !s.games) return;
	for (int d : { 1, 2, -1, 3, 4, -2, 5, -3, 6 })
	{
		const int k = s.selected - s.first + d * way;
		if (k < 0 || k >= s.count) continue;
		if (s.entry[k].key[0]) { o.push_back(s.entry[k].key); continue; }
		if (!s.entry[k].game) continue;
		if (s.entry[k].file[0]) // arcade
		{
			const std::string m = s.entry[k].file;
			o.push_back(std::string(FE_COVERS) + "Mame/" + m.substr(0, m.find_last_of('.')) + "\n" + getRootDir() + "/" + s.path + "/" + m);
			continue;
		}
		if (s.menu_core && !s.place[0]) continue;
		std::string n = s.entry[k].name;
		if (n.size() > 4 && !strcasecmp(n.c_str() + n.size() - 4, ".zip")) n.erase(n.size() - 4);
		o.push_back(std::string(FE_COVERS) + (s.place[0] ? s.place : s.core) + "/" + n + "\n");
	}
}

// --- Render thread ------------------------------------------------------------
static bool read_core_fb(const FeCoreFb &f, FeImage &out)
{
	const int kind = f.format & 7, bytes = kind == 4 ? 2 : kind == 5 ? 3 : kind == 6 ? 4 : 0;
	const int line = f.stride ? f.stride : f.w * bytes;
	if (!bytes || f.w < 16 || f.h < 16 || f.w > 2048 || f.h > 2048 || line < f.w * bytes) return false;
	const uint32_t size = (uint32_t)line * f.h, off = f.base & 4095;
	if (f.base < 0x20000000 || f.base > 0x40000000 - size) return false; // the memory of the FPGA
	uint8_t *map = (uint8_t*)shmem_map(f.base - off, size + off);
	if (!map) return false;
	std::vector<uint8_t> all(size);
	memcpy(all.data(), map + off, size); // at once: the core goes on drawing
	shmem_unmap(map, size + off);
	out.resize(f.w, f.h);
	const int r = f.format & 16 ? 2 : 0;
	for (int y = 0; y < f.h; y++)
	{
		const uint8_t *s = &all[(size_t)y * line];
		uint32_t *d = &out.px[(size_t)y * f.w];
		if (bytes > 2) for (int x = 0; x < f.w; x++, s += bytes) d[x] = 0xFF000000 | s[r] << 16 | s[1] << 8 | s[2 - r];
		else for (int x = 0; x < f.w; x++, s += 2)
		{
			const int v = s[0] | s[1] << 8;
			int lo = v & 31, hi, g; // red is the low one
			if (f.format & 8) { hi = v >> 10 & 31; g = v >> 5 & 31; g = g << 3 | g >> 2; }
			else { hi = v >> 11; g = v >> 5 & 63; g = g << 2 | g >> 4; }
			lo = lo << 3 | lo >> 2; hi = hi << 3 | hi >> 2;
			d[x] = 0xFF000000 | (r ? hi : lo) << 16 | g << 8 | (r ? lo : hi);
		}
	}
	return true;
}

static bool capture_game(const FeCoreFb &fb, FeImage &out, int &ow, int &oh)
{
	mister_scaler *ms = mister_scaler_init();
	if (!ms) return false;
	bool ok = ms->width > 0 && ms->height > 0 && ms->line >= ms->width * 3 &&
		ms->header + (int64_t)ms->line * ms->height <= ms->num_bytes;
	if (ok)
	{
		if (!fb.w || !read_core_fb(fb, out))
		{
			out.resize(ms->width, ms->height);
			mister_scaler_read(ms, (unsigned char*)out.px.data(), ARGB32);
		}
		ow = ms->output_width; oh = ms->output_height;
	}
	mister_scaler_free(ms);
	return ok;
}

// Lines of the page as they are drawn. Through the driver of Linux writing takes about 1 ms per MB. Without
// it 10, and only blocks that differ from what is already there are written
struct Paper
{
	uint16_t *page = nullptr;
	bool fast = false;
	int w = 0, h = 0;
	std::vector<uint16_t> shadow, row;

	void size(int nw, int nh)
	{
		const bool was = fast;
		page = video_fe_page(nw, nh, &fast);
		if (nw == w && nh == h && was == fast) return;
		w = nw; h = nh;
		row.resize(w + 32);
		shadow.assign((size_t)w * h, 0);
		waits.assign(h, Wait());
		all = true;
	}
	bool hold = false; // lines wait until show()
	struct Span { int from, to; };
	struct Wait { Span at[4]; int n; }; // what of a line waits: nothing between two of them, that may be older in the shadow
	std::vector<Wait> waits;

	void out(int y, const Span &i) { memcpy(page + (size_t)y * w + i.from, &shadow[(size_t)y * w + i.from], (i.to - i.from) * 2); }
	void wait(int y, int from, int to)
	{
		Wait &l = waits[y];
		for (int i = 0; i < l.n;)
		{
			if (l.at[i].from > to || from > l.at[i].to) { i++; continue; }
			from = std::min(from, l.at[i].from); to = std::max(to, l.at[i].to);
			l.at[i] = l.at[--l.n];
			i = 0;
		}
		if (l.n == 4) out(y, l.at[--l.n]);
		l.at[l.n++] = { from, to };
	}

	void show()
	{
		if (page) for (int y = 0; y < (int)waits.size(); y++)
		{
			Wait &l = waits[y];
			for (int i = 0; i < l.n; i++) out(y, l.at[i]);
			l.n = 0;
		}
	}
	bool all = false; // whatever the shadow says

	void line_565(int y, int x, int n, const uint16_t *px)
	{
		if (!page || y < 0 || y >= h || x < 0 || x + n > w) return;
		uint16_t *to = page + (size_t)y * w + x, *old = &shadow[(size_t)y * w + x];
		if (hold) { memcpy(old, px, n * 2); wait(y, x, x + n); return; }
		if (!fast || waits[y].n) memcpy(old, px, n * 2); // else nobody reads it before it is written again
		memcpy(to, px, n * 2);
	}

	void line(int y, int x, int n, const uint32_t *px)
	{
		if (!page) return;
		uint16_t *to = page + (size_t)y * w;
		if (y < 0 || y >= h || x < 0 || x + n > w) return;
		uint16_t *old = &shadow[(size_t)y * w + x];
		if (hold || fast)
		{
			fe_to_565(px, old, n, y, x);
			if (!hold) { memcpy(to + x, old, n * 2); return; }
			wait(y, x, x + n);
			return;
		}
		fe_to_565(px, row.data(), n, y, x);
		int from = -1; // one long copy takes half the time of many short ones
		const auto write = [&](int end) { if (from >= 0) { memcpy(old + from, &row[from], (end - from) * 2); memcpy(to + x + from, &row[from], (end - from) * 2); } from = -1; };
		for (int i = 0; i < n; i += 32)
		{
			if (!all && !memcmp(old + i, &row[i], std::min(32, n - i) * 2)) write(i);
			else if (from < 0) from = i;
		}
		write(n);
	}
};
static Paper paper;

// --- The game beside the video settings ---------------------------------------
// Two halves with the cut between them: what is saved, and what the cursor is on
struct Lens
{
	FeImage game;                // the photo
	FeLensSetup taken;           // the setup at that time: its gamma curve is in the photo
	int w = 0, h = 0;            // size of the game on the screen
	struct Half
	{
		struct { FeLensSetup setup; int from, to, zoom, piece; } has; // what is drawn
		FeImage game;            // with its own gamma curve
		bool drawn = false;
	} half[2];
	FeImage next;
	bool ready = false;          // both were complete once
	unsigned session = 0, id = 0;
	int photo = 0;
	FeImage pic;                 // the screen without the menu
};

// The same but for the menu
static bool same_picture(const Job &a, const Job &b)
{
	return a.session == b.session && a.photo == b.photo && a.w == b.w && a.h == b.h && a.st.lens_zoom == b.st.lens_zoom && a.st.lens_split == b.st.lens_split &&
		!memcmp(&a.before, &b.before, sizeof(a.before)) && !memcmp(&a.now, &b.now, sizeof(a.now));
}

// Reading the files takes as long as a part of the drawing: the last ones stay
static const FeLens &lens_of(const FeLensSetup &s, int h)
{
	static struct { FeLensSetup setup; int h; unsigned used; FeLens lens; } kept[4];
	static unsigned uses = 0;
	auto *old = &kept[0];
	for (auto &k : kept)
	{
		if (k.h == h && !memcmp(&k.setup, &s, sizeof(s))) { k.used = ++uses; return k.lens; }
		if (k.used < old->used) old = &k;
	}
	old->setup = s;
	old->h = h;
	old->used = ++uses;
	old->lens.load(s, h);
	return old->lens;
}

// Draws what has changed. Returns the part of bg that is new, or false when a job came in between
static bool lens_draw(Lens &l, const Job &j, FeImage &bg, FeRect &is_new)
{
	const auto stop = [&] { std::lock_guard<std::mutex> g(mtx); return job_new && !(job.st.lens && same_picture(j, job)); };
	const FeLensPlace p = fe_lens_place(j.st, j.out_w, j.out_h);
	int dot, line;
	fe_size(j.out_w, j.out_h, dot, line);
	const int cols = j.out_w / dot, W = j.w, H = j.h;
	const auto X = [&](int x) { return (int)((int64_t)x * W / cols); };
	const int cut = X(p.cut), x0 = (W - l.w) / 2, y0 = (H - l.h) / 2;
	is_new = { 0, 0, 0, H };
	for (int k = 0; k < 2; k++)
	{
		Lens::Half &f = l.half[k];
		decltype(f.has) want;
		memset(&want, 0, sizeof(want));
		want.setup = k ? j.now : j.before;
		want.from = k ? cut : 0;
		want.to = k ? W : cut;
		want.zoom = j.st.lens_zoom;
		// enlarged: the same piece twice, or one across both
		const int pane = (k ? X(p.to) - cut : cut - X(p.from)) / FE_LENS_TIMES;
		if (want.zoom) want.piece = l.w / 2 - (j.st.lens_split ? pane / 2 : k ? 0 : pane);
		if (f.drawn && !memcmp(&f.has, &want, sizeof(want))) continue;

		const FeLens &lens = lens_of(want.setup, H);
		if (!f.drawn || memcmp(&f.has.setup, &want.setup, sizeof(want.setup))) fe_lens_gamma(l.game, lens_of(l.taken, H).curve(), lens.curve(), f.game);
		FeImage &out = l.ready ? l.next : bg; // nobody has seen the first one
		f.drawn = false;
		out.resize(W, H);
		const auto black = [&](int y, int a, int b) { a = std::max(a, want.from); b = std::min(b, want.to); if (a < b) std::fill_n(&out.px[(size_t)y * W + a], b - a, 0xFF000000); };
		for (int y = 0; y < H; y++) // around the game
		{
			if (want.zoom || !l.game.ok() || y < y0 || y >= y0 + l.h) black(y, 0, W);
			else { black(y, 0, x0); black(y, x0 + l.w, W); }
		}
		const int to = want.zoom ? X(p.from) : want.to;
		if (to > want.from && !lens.draw(f.game, l.w, l.h, { want.from - x0, -y0, to - want.from, H }, out, want.from, 0, stop)) return false;
		if (want.zoom)
		{
			const int left = k ? cut : X(p.from), top = p.top * H / (p.top + p.bottom), high = (H - 2 * top) / FE_LENS_TIMES;
			FeImage piece;
			piece.resize(pane, high);
			std::fill(piece.px.begin(), piece.px.end(), 0xFF000000);
			if (!lens.draw(f.game, l.w, l.h, { want.piece, (l.h - high) / 2, pane, high }, piece, 0, 0, stop)) return false;
			for (int y = 0; y < high * FE_LENS_TIMES; y++) for (int x = 0; x < pane; x++)
				std::fill_n(&out.px[(size_t)(top + y) * W + left + x * FE_LENS_TIMES], FE_LENS_TIMES, piece.px[(size_t)(y / FE_LENS_TIMES) * pane + x]);
		}
		if (l.ready) for (int y = 0; y < H; y++) memcpy(&bg.px[(size_t)y * W + want.from], &l.next.px[(size_t)y * W + want.from], (want.to - want.from) * 4);
		f.has = want;
		f.drawn = true;
		const int end = is_new.w ? is_new.x + is_new.w : 0;
		is_new.x = is_new.w ? std::min(is_new.x, want.from) : want.from;
		is_new.w = std::max(end, want.to) - is_new.x;
	}
	return true;
}

// The live game behind the menu, in two pages: one is shown while the other is drawn. Every frame
// begins with the vertical sync of the video output, whatever its rate is, and takes one period of it,
// or always two when there is too much to do. Anything else makes the game shake
struct Small
{
	FeLive live;
	FeView black{charfont}, white{charfont};
	FeImage none, full;
	unsigned session = 0;
	int photo = 0, k = 0, count = 0;
	unsigned long second = 0, look = 0;
	FeLensSetup setup = {};
	unsigned setups = 0;
	int late = 0, step = 1, frames = 0, was = -1, odd = 0;
	double sync = 0, period = 0;
};

static void wait_vsync();
static const FeLens &lens_of(const FeLensSetup &s, int h);

static double now_ms()
{
	return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

static void small_frame(Small &s, const Job &j, bool changed)
{
	const bool first = s.session != j.session || !drawn_small;
	if (first)
	{
		s.session = j.session;
		small_new = -1;
		s.count = s.frames = s.late = 0;
		s.step = 1;
		s.period = 0;
		s.second = GetTimer(1000);
	}
	if (changed || s.none.w != j.w || s.none.h != j.h)
	{
		if (s.none.w != j.w || s.none.h != j.h)
		{
			s.none.w = s.full.w = j.w; s.none.h = s.full.h = j.h;
			s.none.px.assign((size_t)j.w * j.h, 0xFF000000);
			s.full.px.assign((size_t)j.w * j.h, 0xFFFFFFFF);
		}
		s.black.render(j.st, j.osd, s.none, 1, j.out_w, j.out_h, FeSide());
		s.white.render(j.st, j.osd, s.full, 1, j.out_w, j.out_h, FeSide());
		s.live.menu(s.black.img, s.white.img);
		if (memcmp(&s.setup, &j.before, sizeof(s.setup))) { s.setup = j.before; s.setups++; }
	}
	if (!j.core_fb.w) s.live.straight();
	else if (first || s.photo != j.photo || (!s.live.known() && CheckTimer(s.look)))
	{
		static FeImage core;
		if (read_core_fb(j.core_fb, core)) s.live.turned(core);
		s.look = GetTimer(300); // black until then, maybe
	}
	s.photo = j.photo;
	if (!first)
	{
		// the scaler has to know the page before: it leaves the other one at the next vertical sync
		for (int i = 0; small_new >= 0; i++)
		{
			if (!small_go || i > 1000) return;
			usleep(100);
		}
		const double t = now_ms(), used = t - s.sync;
		if (s.step == 2 && s.period && used < s.period) wait_vsync();
		wait_vsync();
		const double n = now_ms(), took = n - s.sync;
		if (s.frames > 2 && took < 60)
		{
			if (!s.period || took / s.step < s.period) s.period = std::max(5., took / s.step);
			else s.period += (std::min(took / s.step, s.period * 1.2) - s.period) / 64; // back from one that was too short
			if (s.step == 1) s.late = took > s.period * 1.5 ? s.late + 8 : std::max(0, s.late - 1);
			if (s.late > 24) { s.step = 2; s.late = 0; }
		}
		s.sync = n;
		// The game has a rate of its own. A frame that is about to come is waited for: or one that comes
		// close to the vertical sync would sometimes be shown twice and sometimes left out
		if (s.step == 1) for (int i = 0; i < 10 && fe_live_count() == s.was; i++) usleep(150);
	}
	else s.sync = now_ms();
	const double from = now_ms();
	const int k = s.k ^ 1, stride = (j.out_w * 4 + 255) & ~255;
	uint8_t *page = video_fb_fast(k);
	const int lines = page ? s.live.take(lens_of(s.setup, j.out_h), s.setups, j.out_w, j.game_w) : 0;
	const int is = fe_live_count();
	if (s.was >= 0 && ((is - s.was) & 7) != s.step) s.odd++;
	s.was = is;
	if (!lines) { usleep(5000); return; } // the picture is changing: photo_poll() finds out
	s.live.draw(page, stride);
	small_ms = (int)((now_ms() - from) * 10);
	s.k = k;
	small_lines = lines;
	small_new = k;
	drawn_small = true;
	drawn_session = j.session;
	s.count++;
	s.frames++;
	if (CheckTimer(s.second)) { small_fps = s.count; small_odd = s.odd; s.count = s.odd = 0; s.second = GetTimer(1000); }
}

// --- The tab of another program ------------------------------------------------
// It draws into our page and gets the keys, while its tab is open; we draw what is around it into a file.
// The words between us, over a socket: to it 4 bytes for a
// key, 'K', number, shift; 'E' when its tab opens, 'F' for a new file: then it draws all of the page.
// It starts as soon as the menu is still, and is stopped while its tab is closed. From it 'L' or 'R', the tab beside
#ifndef FE_GUEST_APP
#define FE_GUEST_APP "/media/fat/frontend/community/community" // keeps who is logged in beside it
#endif
#ifndef FE_GUEST_LOGIN
#define FE_GUEST_LOGIN "/media/fat/frontend/community/login"
#endif
#define FE_GUEST_FRAME "/tmp/frontend_tab"
static std::atomic<char> guest_new{0};        // what to say to it, 0: nothing
static std::atomic<bool> guest_away{false};   // stopped since its tab was drawn
static std::atomic<int> guest_fd{-1};         // the render thread starts it, the main thread ends it
static std::atomic<pid_t> guest_pid{0};
static bool guest_live = false;               // it runs
static std::atomic<int> guest_size{0};        // of the page it was started for: with another one it starts anew
static int guest_page() { return video_get_fb_width() << 16 | video_get_fb_height(); }

// Nothing takes the tab away: what does not work now is tried again
static bool guest_there() { return is_menu(); }
static bool guest_tab(const FeState &s) { return s.menu_core && s.visible && s.is_list && s.home && !s.path[0] && s.extra == FE_GUEST && !s.page && s.idle < 3; }

// The render thread. What the view draws goes to the page once, when the tab opens: it answers at once.
// It is kept here too, for the file; from then on the page belongs to the other program
static uint8_t *guest_map = nullptr; // the file itself, in memory: always the same one, the other program has it mapped too
static size_t guest_bytes = 0;
static uint16_t *guest_px = nullptr;
static int guest_w = 0;
static bool guest_keep = false, guest_only = false;
static void guest_line(int y, int x, int n, const uint32_t *px) { if (y >= 0 && x >= 0 && x + n <= guest_w && (size_t)(y + 1) * guest_w * 2 + 64 <= guest_bytes) fe_to_565(px, &guest_px[(size_t)y * guest_w + x], n, y, x); }

static bool guest_room(int w, int h)
{
	const size_t size = (size_t)w * h * 2 + 64;
	if (guest_map && guest_bytes == size) { guest_w = w; return true; }
	if (guest_map) munmap(guest_map, guest_bytes);
	guest_map = nullptr;
	const int f = open(FE_GUEST_FRAME, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
	if (f < 0) return false;
	void *p = ftruncate(f, size) ? MAP_FAILED : mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, f, 0);
	close(f);
	if (p == MAP_FAILED) return false;
	guest_map = (uint8_t *)p;
	guest_bytes = size;
	guest_px = (uint16_t *)(guest_map + 64);
	guest_w = w;
	return true;
}

static unsigned guest_ground = 0; // another number: another picture there
static void guest_frame(const FeView &v, int w, int h)
{
	const auto &g = v.guest;
	const int32_t head[16] = { 0x31464948, w, h, g.cols, g.rows, g.x, g.y, g.w, g.h, (int32_t)((g.ink & 0xFFFFFF) | (uint32_t)g.sign << 24), (int32_t)g.dim, (int32_t)g.white, (int32_t)g.panel, (int32_t)(guest_ground << 1 | (fe_language() == FE_PORTUGUESE)), video_fe_page_at(), (int32_t)(g.foot | g.broad << 8 | g.tall << 16 | (uint32_t)g.shape << 24) };
	memcpy(guest_map, head, sizeof(head));
}

// What is behind it, only when that has changed
static std::string guest_have;
static bool guest_ready(const FeState &s, const FeImage &bg, unsigned id, int ow, int oh, bool idle = false) // idle: a key ends it, not done
{
	const std::string key = std::to_string(id) + "," + std::to_string(bg.w) + "," + std::to_string(bg.h) + "," + std::to_string(ow) + "," + std::to_string(oh) + "," + std::to_string(s.clear) + "," + std::to_string(s.theme) + "," + std::to_string(s.narrow) + "," + std::to_string(view.guest.cols);
	if (key != guest_have)
	{
		guest_keep = guest_only = true;
		const bool done = view.guest_ground(s, bg, idle);
		guest_keep = guest_only = false;
		if (!done) { guest_have.clear(); return false; }
		guest_have = key;
		guest_ground++;
	}
	guest_frame(view, bg.w, bg.h);
	return true;
}

// The main thread
// All of its threads have to be reached before it stands still, and the main thread waits for that: they go before everything then
static void guest_first(pid_t p, bool on)
{
	setpriority(PRIO_PGRP, p, on ? -15 : 10);
	if (!on) setpriority(PRIO_PROCESS, p, -5); // the thread that draws, as at its start
}

static void guest_stop()
{
	if (!guest_pid) return;
	fe_box(BOX_GUEST, 'x');
	guest_first(guest_pid, true);
	kill(guest_pid, SIGKILL); // it must not draw any more when we do
	while (waitpid(guest_pid, nullptr, 0) < 0 && errno == EINTR) {}
	close(guest_fd);
	guest_fd = -1;
	guest_live = false;
	guest_away = true;
	guest_pid = 0;
}

// Another tab: it stands still where it is, and draws no more
static void guest_rest()
{
	if (!guest_pid || !guest_live) return;
	guest_new = 0;
	int st = 0;
	pid_t r;
	guest_first(guest_pid, true);
	kill(guest_pid, SIGSTOP);
	while ((r = waitpid(guest_pid, &st, WUNTRACED)) < 0 && errno == EINTR) {}
	guest_live = false;
	guest_away = true;
	if (r == guest_pid && WIFSTOPPED(st)) { guest_first(guest_pid, false); return; }
	close(guest_fd); // it has ended by itself
	guest_fd = -1;
	guest_pid = 0;
}

static void guest_say(char what, int key = 0, bool shift = false)
{
	const unsigned char b[4] = { (unsigned char)what, (unsigned char)key, (unsigned char)(key >> 8), shift };
	if (guest_fd >= 0 && send(guest_fd, b, sizeof(b), MSG_DONTWAIT | MSG_NOSIGNAL) < 0) {}
}

// A thread of its own: the card has to be read, and nobody is to wait for that. It ends with this thread, that is when a core is loaded.
// vfork: only calls of the system until the other program is there
static void guest_begin(int size)
{
	int s[2];
	if (guest_pid || socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, s)) return;
	sigset_t none, all;
	sigfillset(&all);
	pthread_sigmask(SIG_SETMASK, &all, &none);
	const pid_t p = vfork();
	if (!p)
	{
		cpu_set_t set; CPU_ZERO(&set); CPU_SET(0, &set);
		sched_setaffinity(0, sizeof(set), &set);
		prctl(PR_SET_PDEATHSIG, SIGKILL);
		setpgid(0, 0); // see guest_first()
		setpriority(PRIO_PROCESS, 0, 10); // what moves goes first; it takes more for the thread that draws
		for (int i = 1; i < 32; i++) if (i != SIGKILL && i != SIGSTOP) { struct sigaction a; memset(&a, 0, sizeof(a)); syscall(SYS_rt_sigaction, i, &a, nullptr, 8); }
		sigprocmask(SIG_SETMASK, &none, nullptr);
		dup2(s[1], 0); dup2(s[1], 1);
		for (int i = 3; i < 1024; i++) close(i);
		execl(FE_GUEST_APP, FE_GUEST_APP, FE_GUEST_FRAME, (char*)nullptr);
		_exit(127);
	}
	pthread_sigmask(SIG_SETMASK, &none, nullptr);
	close(s[1]);
	if (p < 0) { close(s[0]); return; }
	guest_fd = s[0];
	guest_size = size;
	guest_pid = p;
}

static void guest_start() // the render thread
{
	static std::mutex m;
	static std::condition_variable go;
	static int asked = 0; // the size of its page
	static bool there = false;
	if (guest_pid) return;
	std::lock_guard<std::mutex> l(m);
	asked = guest_w << 16 | (int)((guest_bytes - 64) / 2 / guest_w);
	if (there) { go.notify_one(); return; }
	there = true;
	std::thread([]
	{
		std::unique_lock<std::mutex> l(m);
		while (true)
		{
			go.wait(l, [] { return asked != 0; });
			const int size = asked;
			asked = 0;
			l.unlock();
			guest_begin(size);
			l.lock();
		}
	}).detach();
}

static bool guest_script = false; // the player wants his own update_all, as if chosen in the list of scripts

// The other program has written what is to be played, the game with it
static void start_match()
{
	char line[1024] = "";
	if (FILE *f = fopen(FE_MATCH_ORDER, "r")) { if (!fgets(line, sizeof(line), f)) line[0] = 0; fclose(f); }
	line[strcspn(line, "\r\n")] = 0;
	if (!strncmp(line, "mra=", 4) && !access(line + 4, R_OK)) xml_load(line + 4);
	else unlink(FE_MATCH_ORDER);
}

static void force_repaint();
static void send_old_results();
static void guest_poll(bool want)
{
	static unsigned long old = 0; // once after each start of the menu
	if (!old) old = GetTimer(4000);
	else if (old != 1 && CheckTimer(old)) { old = 1; send_old_results(); }
	if (terminal) { guest_stop(); return; }
	static int tries = 0;
	static unsigned long next = 0, well = 0; // when it is looked after again, since when it is well
	const auto again = [&]
	{
		guest_away = true;
		next = GetTimer(++tries < 5 ? 700 : 5000);
		force_repaint(); // the render thread starts it
	};
	const bool other = guest_pid && guest_size != guest_page(); // the resolution has changed
	if (other) guest_stop();
	if (!want) { guest_rest(); tries = 0; next = 0; return; }
	if (!guest_pid)
	{
		if (other || (next && CheckTimer(next))) again();
		else if (!next) next = GetTimer(1500); // the tab has just been opened
		return;
	}
	if (const char say = guest_new.exchange(0))
	{
		if (!guest_live) { kill(guest_pid, SIGCONT); well = GetTimer(3000); } // new ones run already
		guest_live = true;
		guest_say(say);
		fe_box(BOX_GUEST, say);
	}
	if (!guest_live) return;
	char c;
	const ssize_t n = recv(guest_fd, &c, 1, MSG_DONTWAIT);
	if (n == 1 && c == 'G') start_match();
	else if (n == 1 && c == 'S') guest_script = !access(getFullPath("Scripts/update_all.sh"), R_OK);
	else if (n == 1) menu_key_set(c == 'L' ? KEY_MINUS : KEY_EQUAL);
	else if (!n || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) { guest_stop(); again(); }
	else if (CheckTimer(well)) tries = 0;
}

static void render_thread(bool menu, int w, int h)
{
	to_core0();
	const bool main_menu = menu;
#ifdef __linux__
	if (main_menu) setpriority(PRIO_PROCESS, syscall(SYS_gettid), -10); // while the MiSTer starts its services want this processor too
#endif
	static Job j;
	std::shared_ptr<FeImage> wall;
	int wall_mode = -1;
	static FeImage bg;
	static Lens lens;
	unsigned bg_session = 0, bg_id = 0, list_id = 0;
	int bg_photo = 0;
	static Small small;
	view.line_out = [](int y, int x, int n, const uint32_t *px) { if (guest_keep) guest_line(y, x, n, px); if (!guest_only) paper.line(y, x, n, px); };
	if (main_menu) view.line_565 = [](int y, int x, int n, const uint16_t *px) { paper.line_565(y, x, n, px); };
	view.hold = [](bool on) { paper.hold = on; };
	static bool covers_wait = false; // reading a large folder holds this processor for 12 ms: the cursor goes first, then the artwork thread hears of it
	const auto covers_go = [] { if (covers_wait) { covers_wait = false; ccv.notify_one(); } };
	view.show_held = [covers_go] { const long long from = fe_box_us(); paper.show(); fe_box(BOX_SHOWN, 0, (int)(fe_box_us() - from)); covers_go(); };
	view.stop = [] { return job_new.load() || terminal.load(); };
	if (main_menu) view.clock = [] { return (unsigned)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
	unsigned guest_soon = 0;
	if (main_menu) view.beat = []
	{
		typedef std::chrono::steady_clock time;
		static time::time_point last;
		static int late = 0;
		const auto from = time::now();
		if (late < 3) wait_vsync();
		if (late < 3) late = time::now() - from > std::chrono::milliseconds(60) ? late + 1 : 0; // no signal three times: by the clock from now on
		if (late == 3 || time::now() - last < std::chrono::milliseconds(6)) std::this_thread::sleep_until(last + std::chrono::milliseconds(16));
		last = time::now();
	};
	bool missing = false; // a part of the last frame
	std::string near_path; int near_was = 0; // which way the cursor goes
	if (menu)
	{
		// the TV static of the menu core stays on screen until the first frame is complete
		bool fast;
		if (void *page = video_fe_page(w, h, &fast)) memset(page, 0, std::min((size_t)w * h, (size_t)video_get_fb_size()) * 2);
	}


	while (true)
	{
		bool full;
		if (main_menu && drawn_session == j.session && !j.small && !guest_tab(j.st)) while (!view.again_in && !job_new && !cover_new && !repaint && !terminal && view.get_ready(bg)) {} // nothing to do: the next change will be a copy
		{
			std::unique_lock<std::mutex> l(mtx);
			const auto news = [] { return job_new.load() || cover_new.load() || repaint.load(); };
			const auto wake = [&] { return news() || (small_go && job.small); };
			if (!(small_go && job.small && !news()))
			{
				if (main_menu && view.again_in && !terminal) cv.wait_for(l, std::chrono::milliseconds(view.again_in), wake); // something moves
				else if (main_menu && j.st.guest && !j.small && !terminal && (!guest_pid || guest_soon != bg_id) && bg.ok())
				{
					if (!cv.wait_for(l, std::chrono::milliseconds(guest_pid || guest_soon ? 700 : 30), wake)) // nothing to do: get the other tab ready
					{
						l.unlock();
						if (guest_tab(j.st) || !guest_room(bg.w, bg.h)) guest_soon = bg_id;
						else if (guest_ready(j.st, bg, bg_id, j.out_w, j.out_h, true)) { guest_soon = bg_id; guest_start(); }
						continue;
					}
				}
				else if (main_menu) cv.wait(l, wake);
				else for (bool full_hands = true; !cv.wait_for(l, std::chrono::milliseconds(FE_FORGET_MS), wake);)
				{
					if (!closed || !full_hands) continue;
					full_hands = false;
					bg = FeImage();
					lens = Lens();
					view.forget();
					small.black.forget(); small.white.forget();
					small.none = small.full = FeImage();
					small.live.forget();
					{ std::lock_guard<std::mutex> g(cmtx); ready.clear(); cover_near.clear(); }
#ifdef __GLIBC__
					malloc_trim(0);
#endif
					fe_forgot++;
				}
			}
			else { l.unlock(); small_frame(small, j, false); continue; }
			if (menu && job.st.wallpaper == 1) cv.wait_until(l, std::chrono::system_clock::now() + std::chrono::milliseconds(FE_WALLPAPER_MS), [] { return wallpaper_done.load(); });
			menu = false; // only the first time
			j = job;
			full = repaint;
			job_new = cover_new = repaint = false;
		}
		static bool was_guest = false;
		if (terminal) { was_guest = false; continue; } // the page lies where the console writes. All is drawn anew when it closes
		if (j.small)
		{
			small_frame(small, j, true);
			continue;
		}
		const auto draw = [&](const FeImage &bg, unsigned id, const FeSide &side)
		{
			paper.size(bg.w, bg.h);
			if (full) { view.again(); paper.all = true; fe_box(BOX_AGAIN); }
			const long long from = fe_box_us();
			const bool done = view.render(j.st, j.osd, bg, id, j.out_w, j.out_h, side);
			if (!view.dirty.empty()) fe_box(BOX_DRAWN, view.tab_held + view.tab_ready * 2 + !done * 4 + full * 8, (int)(fe_box_us() - from), (int)(view.tab_at() * 100), (int)view.dirty.size());
			paper.all = false;
			return done;
		};
		if (j.w <= 0 || j.h <= 0 || (size_t)j.w * j.h > (size_t)video_get_fb_size()) continue; // the page has no room for it

		if (j.st.menu_core)
		{
			std::shared_ptr<FeImage> now;
			{ std::lock_guard<std::mutex> l(cmtx); now = wallpaper; }
			if (bg.w != j.w || bg.h != j.h || now != wall || wall_mode != j.st.wallpaper)
			{
				wall = now;
				wall_mode = j.st.wallpaper;
				if (wall && wall_mode == 1)
				{
					if (wall->w == j.w && wall->h == j.h) bg = *wall;
					else fe_scale(*wall, bg, j.w, j.h);
				}
				else fe_game_background(bg, j.w, j.h, nullptr, 0, 0);
				bg_id++;
			}
		}
		else if (j.st.lens)
		{
			FeImage &bg = lens.pic;
			const bool first = bg.w != j.w || bg.h != j.h || lens.session != j.session;
			if (first) lens.ready = false;
			j.st.lens_w = lens.w;
			FeRect r;
			if (lens.ready && lens.half[0].has.zoom == j.st.lens_zoom) // the menu answers at once, the picture follows
			{
				draw(bg, lens.id, FeSide());
				full = false;
			}
			if (first || lens.photo != j.photo)
			{
				lens.w = lens.h = 0;
				if (!capture_game(j.core_fb, lens.game, lens.w, lens.h)) lens.game.resize(0, 0);
				else if (j.game_w) { lens.w = j.game_w; lens.h = j.game_h; }
				lens.photo = j.photo;
				lens.taken = j.before;
				for (auto &i : lens.half) i.drawn = false;
				if (first) lens.id = ++bg_id;
				bg.resize(j.w, j.h);
				lens.session = j.session;
				j.st.lens_w = lens.w;
			}
			if (!lens_draw(lens, j, bg, r))
			{
				if (full) { std::lock_guard<std::mutex> l(mtx); repaint = true; }
				continue;
			}
			if (lens.ready) view.changed(r);
			lens.ready = true;
		}
		else if (bg.w != j.w || bg.h != j.h || bg_session != j.session || bg_photo != j.photo)
		{
			FeImage game; int gw = 0, gh = 0;
			const bool have = lens.session == j.session && lens.photo == j.photo && lens.game.ok(); // the same photo as in the menus before
			if (have) { gw = lens.w; gh = lens.h; }
			const bool got = have || capture_game(j.core_fb, game, gw, gh);
			if (!have && j.game_w) { gw = j.game_w; gh = j.game_h; }
			fe_game_background(bg, j.w, j.h, !got ? nullptr : have ? &lens.game : &game, gw * j.w / j.out_w, gh * j.h / j.out_h);
			bg_session = j.session;
			bg_photo = j.photo;
			list_id = ++bg_id;
		}

		if (guest_tab(j.st))
		{
			const bool away = guest_away.exchange(false), start = away || !was_guest || !guest_map || guest_w != bg.w || guest_bytes != (size_t)bg.w * bg.h * 2 + 64;
			if (start && !guest_room(bg.w, bg.h)) { guest_away = true; continue; } // tried again in a moment
			static bool noted = false; // a message lies over its part
			const bool uncover = noted && !j.st.notice[0];
			noted = j.st.notice[0];
			// what changes around the other program goes to the page as always: the light piece on the tabs, the clock.
			// All of it anew only into the file: the other one puts it on the page together with its own
			guest_keep = guest_only = full && !start;
			const bool done = draw(bg, bg_id, FeSide());
			guest_keep = guest_only = false;
			if (!done) // there is a new job already
			{
				if (start) guest_away = true;
				if (full) { std::lock_guard<std::mutex> l(mtx); repaint = true; }
				was_guest = true; // some of it is on the page
				continue;
			}
			if (start || uncover || full)
			{
				if (full) { guest_have.clear(); guest_ground++; } // the file is another one now
				if (start || uncover) guest_ready(j.st, bg, bg_id, j.out_w, j.out_h); else guest_frame(view, bg.w, bg.h);
				guest_start();
				guest_new = start ? 'E' : uncover ? 'U' : 'F';
			}
			was_guest = true;
			drawn_small = false;
			drawn_session = j.session;
			continue;
		}
		if (was_guest) // its part of the page is not ours yet
		{
			const auto &g = view.guest;
			if (g.cols) view.changed({ g.x * bg.w / g.cols, g.y * bg.h / g.rows, g.w * bg.w / g.cols, g.h * bg.h / g.rows });
			else full = true;
		}
		was_guest = false;

		std::shared_ptr<FeCover> c;
		bool wait;
		std::string want = side_key(j);
		{
			std::lock_guard<std::mutex> l(cmtx);
			if (cover_want != want)
			{
				const auto now = std::chrono::steady_clock::now();
				cover_quick = now - cover_moved < std::chrono::milliseconds(150);
				cover_moved = now;
				cover_want = want;
				cover_near.clear();
				if (near_path != j.st.path) near_was = j.st.selected;
				near_keys(j, cover_near, j.st.selected < near_was ? -1 : 1);
				if (j.st.home && !j.st.path[0] && !j.st.page) for (auto &i : cover_tabs) if (!i.empty() && i != want) cover_near.push_back(i);
				near_path = j.st.path;
				near_was = j.st.selected;
				if (auto r = find_ready(want)) { cover_have = want; cover_img = r; cover_partial = false; }
				covers_wait = true;
			}
			wait = cover_have != want || cover_partial;
			if (cover_have == want) c = cover_img;
		}
		FeSide side;
		side.key = want;
		side.pending = wait;
		side.data = c.get();
		missing = !draw(j.st.lens ? lens.pic : bg, j.st.lens ? lens.id : j.st.menu_core ? bg_id : list_id, side);
		covers_go();
		if (missing) // there is a new job already
		{
			if (full) { std::lock_guard<std::mutex> l(mtx); repaint = true; }
			continue;
		}
		drawn_small = false;
		drawn_session = j.session;
	}
}

// --- Main thread --------------------------------------------------------------
static void fb_enable(int en, int page)
{
	bypass = true;
	video_fb_enable(en, page);
	bypass = false;
}

static void force_repaint()
{
	{ std::lock_guard<std::mutex> l(mtx); repaint = true; }
	cv.notify_one();
}

// The picture is ours: always in the main menu; during a game only the game browser, which
// needs artwork, and all menus where the photo of the game can have the size of the screen. The
// stock OSD shows the rest, and messages, over the live picture.
static int preview_kind = -1, preview_type = 0; // -1: the open list has no preview

// An option of the core may change the picture. The menu stays; the photo behind it is replaced once,
// when size, turn and contents of the new picture belong together. The game runs until then
static bool option_key = false;
static bool option_heard = false; // and from then on the game is heard, until another page opens: it may be about the sound
static std::string option_title;
static unsigned long photo_timer = 0;
static bool photo_check = false; // it is there: look whether the core needed longer
static struct { int w, h; uint32_t in_w, in_h; bool turned; } photo_of;
static void pause_game(bool on);

static int lens_kind()
{
	const FeState &s = cur.st;
	if (is_menu() || !s.visible) return 0;
	const int kind = !s.is_list ? (!strcmp(s.title, "Video Processing") ? FE_LENS_MENU : 0) :
		s.games ? 0 : preview_kind == 0 ? (preview_type == VFILTER_SCAN ? FE_LENS_SCAN : FE_LENS_FILTER) :
		preview_kind == 1 ? FE_LENS_GAMMA : preview_kind == 2 ? FE_LENS_MASK : preview_kind == 3 ? FE_LENS_PRESET : 0;
	if (message || (s.is_list && s.games) || !strcmp(s.title, "Lightgun Calibration")) return 0;
	int w = 0, h = 0; // every pixel counts
	video_get_output(&w, &h);
	if (w != video_get_fb_width() || h != video_get_fb_height() || cfg.direct_video) return 0;
	if (!kind) return FE_LENS_PLAIN;
	return w / std::max(1, w >> 9) >= 600 ? kind : 0; // room at the side
}

// Screens that wait for any button have to get all of them
static bool may_peek()
{
	for (const char *t : { "Define buttons", "Reset buttons", "Button/Key remap", "Keyboard", "Set Hotkey" }) if (!strcmp(cur.st.title, t)) return false;
	return lens_kind() != 0;
}


static bool want_ours()
{
	const FeState &s = cur.st;
	const int kind = lens_kind();
	return is_menu() || (kind && kind != FE_LENS_PLAIN) || (s.visible && s.is_list && s.games);
}

// The options of a running game: the chip draws the menu, over the game itself
static bool on_chip()
{
	return live && !shown && !terminal && cur.st.visible && !peek && lens_kind() == FE_LENS_PLAIN;
}

// A core is about to be loaded: its menu gets the colour of ours. See fe_tint.h
void *fe_core_colour(const char *path, const void *core, size_t *size)
{
	static const int bits[FE_THEMES] = { -1, 1, 2, 5, 6, 7, 3, 0 };
	if (fe_state <= 0) return nullptr;
	return fe_tint_core(path, core, size, bits[options.theme]);
}

// The analog output keeps the stock OSD unless it shows the framebuffer too. It also drives
// OSD_STATUS, which cores use to pause while the menu is open.
// The on/off flag of the HDMI one takes up to four frames to work. As a window with a given
// size it can be hidden by a height of zero, which works at once.
static struct { int w, h, size; } placed;

static void hdmi_osd(bool show)
{
	EnableOsd_on(OSD_HDMI);
	if (is_menu()) spi_osd_cmd(0x40);
	else
	{
		// centred, like the stock one (sys/osd.v)
		int w = 0, h = 0;
		video_get_output(&w, &h);
		const int x = (w / std::max(1, w >> 9) - 256) / 2;
		const int y = (h / (h < 320 ? 1 : h < 640 ? 2 : h < 960 ? 3 : h < 1280 ? 4 : 5) - OsdGetSize() * 8) / 2;
		spi_osd_cmd_cont(0x41 | OSD_INFO);
		spi_w(std::max(0, x - 2)); // the OSD starts two pixels late
		spi_w(y);
		spi_w(32);
		spi_w(show ? OsdGetSize() : 0);
		DisableOsd();
		placed = { w, h, OsdGetSize() };
	}
	EnableOsd_on(OSD_ALL);
}

static void wait_vsync()
{
	static thread_local int fd = open("/dev/fb0", O_RDWR | O_CLOEXEC);
	int zero = 0;
	if (fd >= 0) ioctl(fd, FBIO_WAITFORVSYNC, &zero);
}

// The scaler takes the new format at once but the new address only at the end of the vertical
// sync. A switch at any other time shows one frame of memory in the wrong format.
void fe_switch(unsigned flags)
{
	wait_vsync();
	spi_uio_cmd_cont(UIO_SET_FBUF);
	spi_w(flags);
	DisableIO();
	if (!is_menu() && (flags || cur.st.visible)) hdmi_osd(!flags && !peek); // still before the first line
}

// Without a screen on HDMI the player is at a CRT, which these menus are not made for yet: the
// stock ones stay. Known until the power goes off, so that only the first start waits
#ifndef FE_NO_HDMI
#define FE_NO_HDMI "/tmp/frontend_no_hdmi"
#endif
static bool no_hdmi = false;

static bool on_hdmi()
{
	if (options.crt) return true; // the player wants it
	if (cfg.direct_video) return false; // HDMI goes to a converter for a CRT
	const unsigned long end = GetTimer(access(FE_NO_HDMI, F_OK) ? 2000 : 0);
	int seen;
	while (!(seen = video_hdmi_seen()) && !CheckTimer(end)) usleep(20000); // a television may let go for a moment
	no_hdmi = !seen;
	if (!no_hdmi) unlink(FE_NO_HDMI);
	else if (FILE *f = fopen(FE_NO_HDMI, "w")) fclose(f);
	return !no_hdmi;
}

// A screen that is connected later: the main menu starts again, as ours
static void hdmi_poll()
{
	static unsigned long timer = 0;
	static int times = 0;
	if (!no_hdmi || !is_menu() || (timer && !CheckTimer(timer))) return;
	timer = GetTimer(500);
	times = video_hdmi_seen() == 1 ? times + 1 : 0;
	if (times < 6) return;
	no_hdmi = false; // once
	unlink(FE_NO_HDMI);
	fpga_load_rbf(0);
}

// The first start after an update, beside the line of the installer: how the picture was set up. If one of
// them ever goes wrong, this one can be compared with those that went well. Only read here, nothing is set
#define FE_UPDATES FE_DATA "updates.txt"
static void note_update()
{
#ifdef __linux__
	struct timespec up;
	if (!is_menu() || clock_gettime(CLOCK_MONOTONIC, &up) || up.tv_sec > 180) return; // only as the MiSTer starts
	int w = 0, h = 0;
	video_get_output(&w, &h);
	char first[160];
	snprintf(first, sizeof(first), "up %ld output %dx%d page %dx%d mode [%s]", (long)up.tv_sec, w, h, video_get_fb_width(), video_get_fb_height(), std::string(cfg.video_conf).substr(0, 60).c_str());
	const std::string picture = first;
	std::thread([picture]
	{
		to_core0();
		std::string t = fe_read_file(FE_UPDATES, 65536);
		size_t last = t.size() > 1 ? t.rfind('\n', t.size() - 2) : std::string::npos;
		last = last == std::string::npos ? 0 : last + 1;
		if (!t.compare(last, 6, "start ") && t.find(" " FE_VERSION " ", last) != std::string::npos) return; // told already
		sleep(20); // the clock comes from the network, and the picture has been there for a while
		std::string regs;
		const int fd = open("/dev/mem", O_RDONLY | O_SYNC | O_CLOEXEC);
		static const struct { const char *name; unsigned at; } all[] = { { "portrst", 0xFFC25080 }, { "static", 0xFFC2505C }, { "ctrl", 0xFFC25000 }, { "bridges", 0xFFD0501C }, { "reset", 0xFFD05000 }, { "fpga", 0xFF706000 }, { "gpo", 0xFF706010 }, { "gpi", 0xFF706014 } };
		for (auto &r : all)
		{
			void *m = fd < 0 ? MAP_FAILED : mmap(nullptr, 4096, PROT_READ, MAP_SHARED, fd, r.at & ~4095);
			if (m == MAP_FAILED) continue;
			char b[32];
			snprintf(b, sizeof(b), " %s %08x", r.name, *(volatile unsigned*)((char*)m + (r.at & 4095)));
			regs += b;
			munmap(m, 4096);
		}
		if (fd >= 0) close(fd);
		// the pictures of the screen: 60 of them take a second when all is well
		struct timespec a, b;
		wait_vsync(); clock_gettime(CLOCK_MONOTONIC, &a);
		for (int i = 0; i < 60; i++) wait_vsync();
		clock_gettime(CLOCK_MONOTONIC, &b);
		const time_t now = time(nullptr);
		char day[32];
		strftime(day, sizeof(day), "%Y-%m-%d_%H:%M:%S", localtime(&now));
		char pace[32];
		snprintf(pace, sizeof(pace), " 60 pictures %ld ms", (long)((b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000));
		if (!t.empty() && t.back() != '\n') t += "\n";
		fe_write_file(FE_UPDATES, t + "start " + day + " " FE_VERSION " " + picture + regs + pace + "\n");
	}).detach();
#endif
}

int fe_active()
{
	if (fe_state) return fe_state > 0;
	if (!video_get_fb_base() || video_get_fb_width() <= 0) return 0; // video is not up yet

	fe_state = -1;
	if ((cfg.osd_rotate && cfg.osd_rotate != 3) || !access(FE_DISABLE_FILE, F_OK) || !access(FE_CRASH_OFF, F_OK)) return 0;
	options = fe_options_load();
	if (!on_hdmi()) { printf("Frontend: no screen on HDMI, using the stock OSD\n"); return 0; }
	int ok = spi_uio_cmd_cont(UIO_SET_FBUF);
	DisableIO();
	if (!ok) { printf("Frontend: core has no framebuffer support, using the stock OSD\n"); return 0; }

	// Some 10 seconds after the power comes on the login of Linux clears the first console, and with it what is
	// on the screen: another one is in front meanwhile. Whoever wants the first one asks for it (F9)
	video_chvt(3);
	fe_crash_init();
	fe_language_set(options.language);
	cover_kind = options.covers;
	cur.st.no_ip = !options.ip;
	cur.st.no_icons = !options.icons;
	cur.st.top = options.top;
	cur.st.top_signs = options.top_signs;
	cur.st.clear = options.clear;
	cur.st.smaller = options.smaller;
	cur.st.narrow = options.narrow;
	cur.st.stripes = options.stripes;
	cur.st.theme = options.theme;
	std::thread(render_thread, (bool)is_menu(), video_get_fb_width(), video_get_fb_height()).detach();
	std::thread(cover_thread, (bool)is_menu(), video_get_fb_width(), video_get_fb_height()).detach();
	fe_favorites_start(getRootDir());
	fe_library_start(getRootDir(), is_menu());
	fe_covers_start(getRootDir(), got_cover);
	fe_covers_set(options.covers);
	fe_state = 1;
	note_update();
	touched = true;
	if (cur.st.visible)
	{
		live = !want_ours();
		hdmi_osd(live);
	}
	printf("Frontend: active, %dx%d\n", video_get_fb_width(), video_get_fb_height());
	return 1;
}

static void quiet(bool on);

static void give_up()
{
	printf("Frontend: nothing was drawn in time, returning to the stock OSD\n");
	fe_state = -1;
	quiet(false);
	if (cur.st.visible) spi_osd_cmd(0x41);
	if (is_menu()) video_menu_bg(user_io_status_get("[3:1]"));
}

// --- Pause -------------------------------------------------------------------------
// While our menus hide the running game: silence, and a real pause in the cores that
// have the option "Pause when OSD is open". Its own setting comes back afterwards.
static char pause_opt[16];
static uint32_t pause_value = 0;
static int pause_ex = 0;

// Off also when the player has the option on
static void pause_game(bool on)
{
	if (pause_opt[0]) user_io_status_force(pause_opt, on ? pause_value : !pause_value, pause_ex);
}

static void quiet(bool on)
{
	char (&opt)[16] = pause_opt;
	static bool active = false;
	if (on == active) return;
	active = on;
	if (!on)
	{
		if (opt[0]) user_io_status_force(nullptr);
		opt[0] = 0;
		send_volume();
		return;
	}
	spi_uio_cmd8(UIO_AUDVOL, 0x10); // mute; the volume setting is not touched
	opt[0] = 0;
	for (int i = 2; const char *p = user_io_get_confstr(i); i++)
	{
		while (p[0] && p[1] && (strchr("HDhd", p[0]) || (p[0] == 'P' && isdigit((unsigned char)p[1]) && p[2] != ','))) p += 2;
		const char *name = strchr(p, ',');
		if ((p[0] != 'O' && p[0] != 'o') || !name || name - p > (int)sizeof(opt)) continue;
		const char *value = strchr(name + 1, ',');
		if (!value) continue;
		const std::string n(name + 1, value - name - 1);
		if (!strcasestr(n.c_str(), "pause") || !strcasestr(n.c_str(), "osd")) continue;
		for (uint32_t v = 0; value; v++)
		{
			const char *next = strchr(++value, ',');
			const std::string word(value, next ? next - value : strlen(value));
			if (!strcasecmp(word.c_str(), "on") || !strcasecmp(word.c_str(), "yes"))
			{
				snprintf(opt, sizeof(opt), "%.*s", (int)(name - p - 1), p + 1);
				const int ex = p[0] == 'o';
				pause_value = v;
				pause_ex = ex;
				if (user_io_status_get(opt, ex) != v) pause_game(true);
				return;
			}
			value = next;
		}
	}
}

static void new_photo(int w, int h)
{
	wait_vsync();
	video_core_fb_behind(&cur.core_fb);
	cur.game_w = w;
	cur.game_h = h;
	cur.photo++;
	touched = true;
}

static bool small_possible()
{
	static unsigned long since = 0; // a core that changes its picture has none for a moment
	if (lens_kind() != FE_LENS_PLAIN || !video_fb_fast(0)) return false;
	if (fe_live_ready(cur.core_fb)) { since = 0; return true; }
	if (!cur.small) return false;
	if (!since) since = GetTimer(700);
	return !CheckTimer(since);
}

static void photo_poll()
{
	if (!photo_timer) return;
	if (!shown || !lens_kind()) return; // not while the live game is on the screen
	const VideoInfo &v = current_video_info;
	int w = 0, h = 0;
	video_game_size(&w, &h);
	const bool same = w == photo_of.w && h == photo_of.h && v.width == photo_of.in_w && v.height == photo_of.in_h && v.rotated == photo_of.turned;
	photo_of = { w, h, v.width, v.height, v.rotated };
	if (photo_check)
	{
		if (!same) { photo_check = false; photo_timer = GetTimer(150); pause_game(false); }
		else if (CheckTimer(photo_timer)) photo_timer = cur.small ? GetTimer(500) : 0; // a game may change its picture, too
		return;
	}
	if (!same) photo_timer = GetTimer(150); // still changing
	if (!CheckTimer(photo_timer)) return;
	new_photo(w, h);
	photo_check = true;
	photo_timer = GetTimer(cur.small ? 500 : 1000);
	pause_game(true);
}

// --- Preview -----------------------------------------------------------------------
// Resting on a file in a list of filters, gamma curves or shadow masks shows its effect.
static struct { int kind, type; std::string name; } previewed = { -1, 0, "" };
static std::string preview_want;
static unsigned long preview_timer = 0;

static bool in_dir(const char *path, const char *dir)
{
	size_t n = strlen(dir);
	return !strncasecmp(path, dir, n) && (!path[n] || path[n] == '/');
}

static void preview_poll()
{
	const bool on = cur.st.visible && !is_menu() && cur.st.is_list && preview_kind >= 0;
	if (on && !CheckTimer(preview_timer)) return; // still scrolling
	const std::string name = on ? preview_want : "";
	if (!name.empty() && previewed.kind == preview_kind && previewed.type == preview_type && previewed.name == name) return;
	if (previewed.kind >= 0 && (name.empty() || previewed.kind != preview_kind || previewed.type != preview_type))
	{
		video_preview(previewed.kind, previewed.type, 0);
		previewed.kind = -1;
		touched = true;
	}
	if (name.empty()) return;
	video_preview(preview_kind, preview_type, name.c_str());
	previewed.kind = preview_kind;
	previewed.type = preview_type;
	previewed.name = name;
	touched = true;
}

void fe_osd_text(const unsigned char *text)
{
	if ((!is_menu() && lens_kind() < FE_LENS_MENU) || (cur.st.is_list && cur.st.home) || !memcmp(cur.osd, text, sizeof(cur.osd))) return;
	if (option_key && option_title == cur.st.title)
	{
		photo_check = false;
		photo_timer = GetTimer(150);
		option_heard = true;
	}
	option_key = false;
	memcpy(cur.osd, text, sizeof(cur.osd));
	touched = true;
}

static void leave_list() { cur.st.is_list = 0; }

void fe_osd_line(int n, const char *s)
{
	if (n < 16) leave_list();
	else if (n == 17) setstr(cur.st.status, s, sizeof(cur.st.status)); // clock and icons of the main menu
	touched = true;
}

void fe_osd_title(const char *s)
{
	if (!strncmp(cur.st.title, s, sizeof(cur.st.title) - 1)) return;
	setstr(cur.st.title, s, sizeof(cur.st.title));
	touched = true;
	option_heard = false;
	if (previewed.kind == 3) // the menu that follows reads the names of the files
	{
		video_preview(3, 0, 0);
		previewed.kind = -1;
	}
}

void fe_osd_clear()
{
	leave_list();
	touched = true;
}

int fe_osd_enable(int mode)
{
	message = mode & OSD_MSG;
	if (!cur.st.visible) { cur.st.visible = 1; cur.session++; }
	closed = false;
	touched = true;
	if (!fe_active() || terminal) return 0;
	EnableOsd_on(OSD_VGA);
	spi_osd_cmd(0x41 | mode);
	EnableOsd_on(OSD_ALL);
	if (!fe_osd_hold())
	{
		live = !want_ours() && !shown;
		hdmi_osd(live);
	}
	return 1;
}

int fe_osd_hold()
{
	return fe_state > 0 && !is_menu() && !shown && !terminal && live && want_ours();
}

void fe_osd_disable()
{
	cur.st.visible = 0;
	closed = true;
	if (!is_menu()) { own = live = peek = message = option_key = option_heard = false; photo_timer = 0; memset(cur.st.title, 0, sizeof(cur.st.title)); quiet(false); }
	touched = true;
	if (fe_state <= 0 || is_menu() || !shown) return;
	shown = false;
	fb_enable(0, 0);
}

static bool is_mra(const direntext_t *d)
{
	const char *e = strrchr(d->de.d_name, '.');
	return d->de.d_type != DT_DIR && e && !strcasecmp(e, ".mra");
}

// --- Games of other systems -----------------------------------------------------------
static std::string origin, origin_ext;   // folder and extensions the browser was opened with
static int origin_options = 0;
static bool core_folder = false;           // the open folder holds arcade games and cores: _Arcade, _Console...
static const FeSystem *foreign = nullptr; // the open folder belongs to this system, not to the running core
static bool cores_open = false;           // the browser was opened to choose a core, also during a game

// A core is being chosen: its games come first
static bool choosing() { return is_menu() || cores_open; }

static bool inside(const char *path, const std::string &dir)
{
	return !dir.empty() && !strncasecmp(path, dir.c_str(), dir.size()) && (!path[dir.size()] || path[dir.size()] == '/');
}

static void system_files(const FeSystem &y, char *ext, unsigned int *flags);
static void open_systems(int sys);
static void leave_panels();
static FeCore core;          // main menu: the core whose games are open
static bool plain = false;   // it is to be started without a game

// Reading the .mgl files again for every line would be slow
static const FeCore &core_at(const std::string &file)
{
	static std::map<std::string, FeCore> known;
	auto i = known.find(file);
	if (i == known.end()) i = known.emplace(file, fe_core(getRootDir(), file)).first;
	return i->second;
}

const char *fe_extra_line(const char *path)
{
	return fe_state > 0 && choosing() && foreign && !strcasecmp(path, fe_home_in(path).c_str()) ? tr("Open without a game") : nullptr;
}

static bool has_disc(const char *ext) { return strcasestr(ext, "CUE") || strcasestr(ext, "CHD"); }

void fe_browse_start(char *path, const char *ext, int *options)
{
	leave_panels();
	origin.clear();
	foreign = nullptr;
	core_folder = plain = false;
	cores_open = fe_state > 0 && (*options & SCANO_CORES);
	if (fe_state <= 0 || is_menu() || !ext[0] || (*options & (SCANO_TXT | SCANO_SAVES | SCANO_CORES))) return;
	const char *g = strcasestr(path, "games/");
	if (g) // <root>/games/<system>
	{
		const char *e = strchr(g + 6, '/');
		origin = e ? std::string(path, e - path) : path;
	}
	origin_ext = ext;
	origin_options = *options & ~SCANO_NOENTER;

	// The last game came from a zip of its own: show the zip in its folder instead of the inside
	char *z = strcasestr(path, ".zip/");
	if (z && !(*options & (SCANO_NEOGEO | SCANO_NOZIP)))
	{
		static char zip[1024];
		snprintf(zip, sizeof(zip), "%.*s", (int)(z + 4 - path), path);
		if (ScanDirectory(zip, SCANF_INIT, ext, 0) == 1)
		{
			z[4] = 0;
			*options |= SCANO_NOENTER;
		}
	}
}

void fe_browse(char *path, char *ext, unsigned int *options)
{
	if (fe_state > 0 && choosing())
	{
		const int y = fe_sys_of(path);
		if (y < 0 && foreign) // back to the cores, with the cursor on this one
		{
			strcpy(path, core.file.c_str());
			if (!plain && fe_core_games(getRootDir(), core).size() > 1) open_systems((int)(foreign - fe_systems));
			plain = false;
			strcpy(ext, "RBFMRAMGL");
			*options = SCANO_CORES;
		}
		foreign = y < 0 ? nullptr : &fe_systems[y];
		if (foreign) system_files(*foreign, ext, options);
		return;
	}
	if (origin.empty()) return;
	const FeSystem *now = nullptr;
	const char *g = strcasestr(path, "games/");
	if (g && !inside(path, origin))
	{
		const char *n = g + 6;
		size_t len = strcspn(n, "/");
		for (const FeSystem &y : fe_systems) if (strlen(y.folder) == len && !strncasecmp(n, y.folder, len)) now = &y;
	}
	const bool cores = path[0] == '_';
	if (now == foreign && cores == core_folder) return;
	foreign = now;
	core_folder = cores;
	if (cores)
	{
		strcpy(ext, "RBFMRAMGL");
		*options = SCANO_CORES;
		return;
	}
	if (now) { system_files(*now, ext, options); return; }
	strcpy(ext, origin_ext.c_str());
	*options = origin_options;
}

static void system_files(const FeSystem &y, char *ext, unsigned int *flags)
{
	strcpy(ext, y.ext);
	*flags = SCANO_DIR | (has_disc(y.ext) ? SCANO_NOZIP : 0) | (!strcmp(y.folder, "NEOGEO") ? SCANO_NEOGEO : 0);
}

int fe_single(unsigned int flags)
{
	return (!origin.empty() || (choosing() && foreign)) && ((flags & DT_EXT_ZIP) || (foreign && has_disc(foreign->ext)));
}

static bool is_ext(const char *path, const char *ext) { const char *e = strrchr(path, '.'); return e && !strcasecmp(e, ext); }

// The new core looks in its own folder first; anything else needs the full path
static std::string core_path(const FeGame &g, const std::string &path)
{
	const FeSystem &y = fe_systems[g.sys];
	static char home[1024];
	snprintf(home, sizeof(home), "%s", y.folder);
	prefixGameDir(home, sizeof(home));
	const std::string usual = std::string("_Console/") + y.rbf; // a variant of a core may have another folder
	const size_t n = usual.size();
	const bool same = g.rbf.empty() || (!strncasecmp(g.rbf.c_str(), usual.c_str(), n) && (!g.rbf[n] || (g.rbf[n] == '_' && isdigit(g.rbf[n + 1]))));
	const bool own_folder = same && strcasecmp(y.folder, "Genesis") && strcasecmp(y.folder, "NeoGeo-CD");
	if (path[0] == '/') return path;
	return own_folder && inside(path.c_str(), home) ? path.substr(strlen(home) + 1) : std::string(getRootDir()) + "/" + path;
}

static bool load_mgl(const std::string &text)
{
	FILE *f = fopen(FE_MGL, "w");
	if (!f) return false;
	const bool ok = fputs(text.c_str(), f) >= 0;
	if (fclose(f) || !ok) return false;
	xml_load(FE_MGL);
	return true;
}

static unsigned long notice_shown = 0;

static void tell(const char *text)
{
	setstr(cur.st.notice, tr(text), sizeof(cur.st.notice));
	notice_shown = GetTimer(4000);
	touched = true;
}

// An .mra or .mgl file from the root of the card. Without its core the MiSTer only goes back to the menu
static bool core_there(const std::string &path)
{
	char core[128], text[256];
	if (!xml_core_missing(path[0] == '/' ? path.c_str() : (std::string(getRootDir()) + "/" + path).c_str(), core, sizeof(core))) return true;
	const char *n = strrchr(core, '/');
	snprintf(text, sizeof(text), tr("The core %s is not on the card. This game needs it"), n ? n + 1 : core);
	tell(text);
	return false;
}

// What the core has to load. Empty, and says why, for a zip that does not hold exactly one game
static std::string file_of_game(const FeGame &g)
{
	const std::string full = (g.path[0] == '/' ? "" : std::string(getRootDir()) + "/") + g.path;
	if (access(full.c_str(), F_OK)) { tell("The file of this game was not found"); return ""; }
	if (g.sys < 0 || !is_ext(g.path.c_str(), ".zip") || !strcmp(fe_systems[g.sys].folder, "NEOGEO")) return g.path; // that core takes the zip
	const std::string in = fe_file_in_zip(full, g.sys);
	if (in.empty()) { tell("Several games in this zip. Open it in the folder of its console"); return ""; }
	return g.path + "/" + in;
}

// The name in an .mgl file alone may bring up a variant of the core: "SNES" is also "SNES_sswip_..."
static bool load_game(FeGame g, const std::string &file)
{
	const std::string path = core_path(g, file), usual = std::string("_Console/") + fe_systems[g.sys].rbf;
	std::string r = fe_core_resolve(getRootDir(), g.rbf.empty() ? usual : g.rbf);
	if (r.empty()) r = fe_core_resolve(getRootDir(), usual);
	g.rbf = r;
	return load_mgl(fe_mgl(g, path));
}

static bool start_game(const FeGame &g)
{
	const std::string file = file_of_game(g);
	if (file.empty()) return false;
	if (g.sys >= 0) return load_game(g, file); // its core will call fe_played()
	if (!core_there(g.path)) return false;
	fe_last_save(g.path);
	fe_recent_add(g.path, g.name);
	xml_load(getFullPath(g.path.c_str()));
	return true;
}

// The core this program was started for, "_LLAPI/SNES_LLAPI_20251204"
static std::string running_core()
{
	std::string r;
	if (FILE *f = fopen(FE_CMDLINE, "rb")) // program, core, .mra or .mgl file
	{
		char b[2048];
		const size_t n = fread(b, 1, sizeof(b) - 1, f);
		fclose(f);
		b[n] = 0;
		const size_t a = strlen(b) + 1;
		if (a < n) r = b + a;
	}
	const std::string root = std::string(getRootDir()) + "/";
	if (!r.compare(0, root.size(), root)) r.erase(0, root.size());
	return r.size() > 4 && !strcasecmp(r.c_str() + r.size() - 4, ".rbf") ? r.substr(0, r.size() - 4) : "";
}

// Tells the Community what is being played, for his friends: a program of its own, on the other processor and
// after everybody else. It speaks once the game has loaded and every few minutes; when its input closes the game is over
// The Community's program for something small, on its own: it goes on when a core is loaded. in: its standard input
static pid_t helper(const char *what, int in)
{
	sigset_t none, all;
	sigfillset(&all);
	pthread_sigmask(SIG_SETMASK, &all, &none);
	const pid_t child = vfork();
	if (!child)
	{
		cpu_set_t set; CPU_ZERO(&set); CPU_SET(0, &set);
		sched_setaffinity(0, sizeof(set), &set);
		setpriority(PRIO_PROCESS, 0, 19);
		for (int i = 1; i < 32; i++) if (i != SIGKILL && i != SIGSTOP) { struct sigaction a; memset(&a, 0, sizeof(a)); syscall(SYS_rt_sigaction, i, &a, nullptr, 8); }
		sigprocmask(SIG_SETMASK, &none, nullptr);
		dup2(in, 0);
		for (int i = 3; i < 1024; i++) close(i);
		execl(FE_GUEST_APP, FE_GUEST_APP, what, (char*)nullptr);
		_exit(127);
	}
	pthread_sigmask(SIG_SETMASK, &none, nullptr);
	return child;
}

// The matches that are over go to the server at once, whatever is on the screen, until it has them
void fe_send_results()
{
	static pid_t last = 0;
	if (last > 0 && waitpid(last, nullptr, WNOHANG) == last) last = 0;
	if (access(FE_GUEST_LOGIN, R_OK) || access(FE_GUEST_APP, X_OK)) return;
	const int in = open("/dev/null", O_RDONLY | O_CLOEXEC);
	if (in < 0) return;
	last = helper("send", in);
	close(in);
}

// Those of last time, if any: the console was switched off, or the net was away
static void send_old_results()
{
	const std::string all = FE_MATCH_RESULT;
	const size_t cut = all.rfind('/');
	DIR *d = opendir(all.substr(0, cut).c_str());
	if (!d) return;
	bool any = false;
	while (const dirent *e = readdir(d)) any |= !strncmp(e->d_name, "result", 6);
	closedir(d);
	if (any) fe_send_results();
}

static void tell_playing(const FeGame &g)
{
	static int line = -1;
	static pid_t last = 0;
	if (line >= 0) close(line);
	line = -1;
	if (last > 0 && waitpid(last, nullptr, WNOHANG) == last) last = 0;
	if (access(FE_GUEST_LOGIN, R_OK) || access(FE_GUEST_APP, X_OK)) return; // nobody is logged in
	const std::string what = fe_playing_text(getRootDir(), g);
	int p[2];
	if (pipe2(p, O_CLOEXEC)) return;
	const pid_t child = helper("playing", p[0]);
	close(p[0]);
	if (child < 0 || write(p[1], what.data(), what.size()) < 0) { close(p[1]); return; } // short: a pipe always has room for it
	line = p[1];
	last = child;
}

void fe_played(const char *path)
{
	FeGame g;
	if (!path[0] || !fe_game_from(getRootDir(), path, g)) return;
	if (!is_menu() && g.sys >= 0) { fe_time_start(g); tell_playing(g); } // arcade games: see count_time()
	fe_last_save(g.path, fe_core_memo(getRootDir(), g, running_core()));
	fe_recent_add(g.path, g.name);
}

int fe_recent(int n, const char **path, const char **label)
{
	static std::vector<FeRecent> l;
	if (!n) l = fe_recent_load();
	if (n < 0 || n >= (int)l.size()) return 0;
	*path = l[n].path.c_str();
	*label = l[n].label.c_str();
	return 1;
}

void fe_recent_core(const char *path, const char *label)
{
	const char *e = strrchr(path, '.'), *n = strrchr(path, '/');
	if (!e || (strcasecmp(e, ".rbf") && strcasecmp(e, ".mgl"))) return; // fe_played() takes the arcade games
	fe_recent_add(path, label && *label ? std::string(label) : std::string(n ? n + 1 : path, e));
}

void fe_recent_clear() { fe_recent_drop(); }

int fe_recent_open(const char *path)
{
	FeGame g;
	if (is_ext(path, ".rbf") || is_ext(path, ".mra") || is_ext(path, ".mgl")) return 0;
	// never on to the menu of the MiSTer: it would put the game into its own list, and cannot open it
	if (fe_game_from(getRootDir(), path, g)) start_game(g);
	else tell("The file of this game was not found");
	return 1;
}

int fe_launch(const char *path)
{
	if (core_folder)
	{
		const char *e = strrchr(path, '.');
		if (e && !strcasecmp(e, ".rbf"))
		{
			fe_recent_core(path, nullptr);
			fpga_load_rbf(path);
		}
		else
		{
			fe_played(path);
			xml_load(getFullPath(path));
		}
		return 1;
	}
	if (!foreign) return 0;
	FeGame g;
	g.sys = (int)(foreign - fe_systems);
	if (choosing()) g.rbf = core.rbf;
	const std::string usual = std::string("_Console/") + foreign->rbf;
	if (!strcasecmp(g.rbf.c_str(), usual.c_str())) g.rbf.clear(); // an .mgl file of the usual core
	return load_game(g, path);
}

// A folder that holds a disc image is a game. The card is read by a thread of its own: the cursor does not
// wait for it. Until then a folder in the list of such a console counts as a game, as nearly all are
static std::mutex disc_lock;
static std::condition_variable disc_call;
static std::map<std::string, char> disc_known; // 2: asked for
static std::vector<std::string> disc_want;     // the last one first
static std::atomic<bool> disc_new{false};

static void disc_thread()
{
	to_core0();
	while (true)
	{
		std::string path;
		{
			std::unique_lock<std::mutex> l(disc_lock);
			disc_call.wait(l, [] { return !disc_want.empty(); });
			path = disc_want.back();
			disc_want.pop_back();
		}
		bool r = false;
		if (DIR *h = opendir((std::string(getRootDir()) + "/" + path).c_str()))
		{
			while (struct dirent *e = readdir(h))
			{
				const char *x = strrchr(e->d_name, '.');
				if (x && (!strcasecmp(x, ".cue") || !strcasecmp(x, ".chd"))) { r = true; break; }
			}
			closedir(h);
		}
		std::lock_guard<std::mutex> l(disc_lock);
		disc_known[path] = r;
		if (!r) disc_new = true;
	}
}

static bool disc_folder(const std::string &path)
{
	std::lock_guard<std::mutex> l(disc_lock);
	auto i = disc_known.find(path);
	if (i != disc_known.end()) return i->second;
	disc_known[path] = 2;
	disc_want.push_back(path);
	static bool started = false;
	if (!started) { started = true; std::thread(disc_thread).detach(); }
	disc_call.notify_one();
	return true;
}

static void scan_root(FeState &s)
{
	std::map<std::string, std::string> m;
	if (DIR *h = opendir(getRootDir()))
	{
		while (struct dirent *e = readdir(h))
		{
			if (e->d_type != DT_DIR || e->d_name[0] != '_') continue;
			std::string key = e->d_name + 1;
			for (auto &c : key) c = tolower((unsigned char)c);
			m[key] = e->d_name + 1;
		}
		closedir(h);
	}
	for (auto &i : m) if (s.root_count < FE_ROOT) setstr(s.root[s.root_count++], i.second.c_str(), sizeof(s.root[0]));
}

// --- Lists of our own -----------------------------------------------------------------
static std::shared_ptr<const FeLibrary> lib;  // what the open panel shows
static std::vector<int> found;                // systems, or games of lib
enum { NO_GAME = -3 };                        // in found: the core itself
static int panel_at = 0, kb = 0;
static std::string query, folder;
static FeGame last_game, drawn;               // Continue, Random game
static bool has_last = false, has_drawn = false;

static std::string art_key(const FeGame &g)
{
	return std::string(FE_COVERS) + (g.sys < 0 ? "Mame" : fe_sys_folder(g.sys)) + "/" + g.base + "\n" + (g.sys < 0 ? std::string(getRootDir()) + "/" + g.path : "");
}

// The game of an .mgl file in _Favorites
static const FeGame *favorite_at(const direntext_t *d)
{
	const char *p = flist_Path();
	if (d->de.d_type == DT_DIR || !is_ext(d->de.d_name, ".mgl") || !inside(p, "_Favorites")) return nullptr;
	return fe_favorite_game(getRootDir(), std::string(p) + "/" + d->de.d_name);
}

static void show_game(FeEntry &e, const FeGame &g)
{
	setstr(e.name, g.name.c_str(), sizeof(e.name));
	setstr(e.tag, fe_sys_folder(g.sys), sizeof(e.tag));
	setstr(e.key, art_key(g).c_str(), sizeof(e.key));
	e.game = 1;
	e.fav = fe_is_favorite(getRootDir(), g.path);
}

static void draw_game()
{
	auto l = fe_library();
	if (!l || l->games.empty()) return;
	static std::mt19937 dice((uint32_t)std::chrono::steady_clock::now().time_since_epoch().count() ^ (uint32_t)time(0) * 2654435761u);
	drawn = l->games[dice() % l->games.size()];
	has_drawn = true;
}

static void fill_settings();
static bool restart_asked = false, cold = false; // cold: the whole system

// How much there is in the folders of the main menu, counted on the side
static std::mutex nmtx;
static std::map<std::string, int> numbers;    // folder, or empty for the screenshots
static std::atomic<bool> counting{false};
static std::atomic<unsigned> counted{0};
static bool in_root = false;

static void show_numbers()
{
	std::lock_guard<std::mutex> l(nmtx);
	for (int i = 0; i < cur.st.root_count; i++) cur.st.root_num[i] = numbers[cur.st.root[i]];
	cur.st.extra_num[FE_SHOTS] = numbers[""];
	touched = true;
}

static void count_folders()
{
	if (counting.exchange(true)) return;
	std::vector<std::pair<std::string, std::string>> dirs;
	for (int i = 0; i < flist_nDirEntries(); i++) dirs.push_back({ flist_DirItem(i)->altname + (flist_DirItem(i)->altname[0] == '_'), std::string(getRootDir()) + "/" + flist_DirItem(i)->de.d_name });
	std::thread([dirs]
	{
		std::map<std::string, int> m;
		for (auto &d : dirs) if (DIR *h = opendir(d.second.c_str()))
		{
			int &n = m[d.first];
			while (struct dirent *e = readdir(h))
			{
				const char *x = strrchr(e->d_name, '.');
				if (e->d_name[0] == '.') continue;
				if (e->d_type == DT_DIR ? e->d_name[0] == '_' : x && (!strcasecmp(x, ".rbf") || !strcasecmp(x, ".mra") || !strcasecmp(x, ".mgl"))) n++;
			}
			closedir(h);
		}
		m[""] = (int)fe_shots(FE_SHOTS_DIR).size();
		{ std::lock_guard<std::mutex> l(nmtx); numbers.swap(m); }
		counted++;
		counting = false;
	}).detach();
}

static void fill_restart()
{
	FeState &s = cur.st;
	memset(&s.row[0], 0, sizeof(s.row[0]));
	setstr(s.row[0].value, tr(cold ? "Everything" : "Only the menu"), sizeof(s.row[0].value));
	setstr(s.note, tr(cold ? "The whole system, as when the power comes on. Left and right to choose" : "Quick, the system stays on. Left and right to choose"), sizeof(s.note));
	setstr(s.message, tr(restart_asked ? "Press A again to restart" : "Press A to restart"), sizeof(s.message));
}

static void restart()
{
	fe_forget_place();
	if (cold) reboot(1);
	else fpga_load_rbf(0);
}

// --- The game of the day ---------------------------------------------------------
static FeDayGame day_game;
static bool day_reading = false;              // the cursor is in its text
static int day_from = 0;
static int day_there = -1;                    // the texts are installed, and the player has one of the games

static bool has_day()
{
	if (day_there < 0) day_there = !access(FE_INFO FE_DAY_TEXTS, R_OK);
	return day_there;
}

static void show_day()
{
	FeState &s = cur.st;
	memset(&s.day, 0, sizeof(s.day));
	if (day_game.state != FE_DAY_READY) return;
	const FeDayText &t = day_game.about;
	show_game(s.card, day_game.game);
	setstr(s.day.title, t.title.c_str(), sizeof(s.day.title));
	setstr(s.day.folder, t.folder.c_str(), sizeof(s.day.folder));
	setstr(s.day.year, t.year.c_str(), sizeof(s.day.year));
	setstr(s.day.genre, t.genre.c_str(), sizeof(s.day.genre));
	setstr(s.day.text, t.text[fe_language() == FE_PORTUGUESE].c_str(), sizeof(s.day.text));
	s.day.players = atoi(t.players.c_str());
	s.day.stars = t.stars;
	s.day.reading = day_reading;
	s.day.from = day_from;
}

// --- A newer version -------------------------------------------------------------
static FeNews news;                           // what the main menu shows
static bool has_news() { return !news.version.empty(); }

static void fill_news()
{
	FeState &s = cur.st;
	memset(&s.news, 0, sizeof(s.news));
	if (!has_news()) return;
	setstr(s.news.version, news.version.c_str(), sizeof(s.news.version));
	setstr(s.news.have, FE_VERSION, sizeof(s.news.have));
	const auto &mine = news.text[fe_language() == FE_PORTUGUESE];
	std::string t;
	for (auto &l : mine.empty() ? news.text[0] : mine) t += l + "\n";
	setstr(s.news.text, t.c_str(), sizeof(s.news.text));
}

const char *fe_updater()
{
	static std::string path;
	path = guest_script ? "Scripts/update_all.sh" : "Scripts/mister_hi_install_update.sh";
	guest_script = false;
	if (access(getFullPath(path.c_str()), R_OK)) path = "../fat/" + path; // the games are on another disk
	return path.c_str();
}

static const FeGame &card_game() { return extra == FE_DAY ? day_game.game : extra == FE_RANDOM ? drawn : last_game; } // the one of FeState::card

static void set_card()
{
	FeState &s = cur.st;
	memset(&s.card, 0, sizeof(s.card));
	s.message[0] = 0;
	s.extra = extra;
	s.has_last = has_last;
	s.has_day = has_day();
	s.guest = guest_there();
	if (extra == FE_DAY) show_day();
	if (extra == FE_SETTINGS) fill_settings();
	if (extra == FE_RESTART) fill_restart();
	fill_news();
	{
		const std::string next[2] = { has_last ? "+" + art_key(last_game) : "", s.has_day && day_game.state == FE_DAY_READY ? "*" + art_key(day_game.game) : "" };
		std::lock_guard<std::mutex> l(cmtx);
		for (int i = 0; i < 2; i++) cover_tabs[i] = next[i].size() > 1 ? next[i] : "";
	}
	if (extra == FE_CONTINUE && has_last) show_game(s.card, last_game);
	if (extra == FE_RANDOM)
	{
		if (!has_drawn) draw_game();
		if (has_drawn) show_game(s.card, drawn);
	}
	auto l = fe_library();
	if (extra >= 0 && extra < FE_LISTS && extra != FE_CONTINUE)
	{
		if (!l) setstr(s.message, tr("Reading the games..."), sizeof(s.message));
		else if (extra == FE_SEARCH || extra == FE_FILTER) snprintf(s.message, sizeof(s.message), tr("%d games"), (int)l->games.size());
		else if (extra == FE_RANDOM && !has_drawn) setstr(s.message, tr("No games found"), sizeof(s.message));
	}
	touched = true;
}

// --- Tabs of the main menu -------------------------------------------------------
#ifndef FE_PLACE
#define FE_PLACE "/tmp/frontend_place" // the cursor, for the way back from a game: until power off
#endif
#define FE_PLACE_BACK FE_PLACE ".back" // made of it by the program that runs the game: without one, the menu only started again

void fe_forget_place()
{
	unlink(FE_PLACE);
	unlink(FE_PLACE_BACK);
}
static std::string tab_place[FE_TABS];

static bool is_favorites(int folder) { return !strcasecmp(flist_DirItem(folder)->de.d_name, "_Favorites"); }

static int tab_here()
{
	if (extra == FE_GUEST) return FE_TAB_GUEST;
	if (extra == FE_DAY) return FE_TAB_SYSTEMS;
	if (extra >= 0) return extra < FE_TOP ? FE_TAB_LIBRARY : FE_TAB_MISTER;
	return flist_nDirEntries() && is_favorites(flist_iSelectedEntry()) ? FE_TAB_LIBRARY : FE_TAB_SYSTEMS;
}

// Folders by their number, the others as -1 - FE_
static std::vector<int> tab_entries(int tab)
{
	std::vector<int> r;
	if (tab == FE_TAB_GUEST) { if (guest_there()) r.push_back(-1 - FE_GUEST); return r; }
	if (tab == FE_TAB_SYSTEMS && has_day()) r.push_back(-1 - FE_DAY);
	if (tab == FE_TAB_LIBRARY && has_last) r.push_back(-1 - FE_CONTINUE);
	if (tab != FE_TAB_MISTER) for (int i = 0; i < flist_nDirEntries() && i < FE_ROOT; i++) if (is_favorites(i) == (tab == FE_TAB_LIBRARY)) r.push_back(i);
	if (tab == FE_TAB_LIBRARY) for (int i = FE_SEARCH; i < FE_TOP; i++) if (i != FE_RECENT) r.push_back(-1 - i); // the recent ones of the MiSTer: Continue and My lists have them
	if (tab == FE_TAB_MISTER) for (int i = has_news() ? FE_NEWS : FE_NEWS + 1; i < FE_EXTRAS; i++) r.push_back(-1 - i);
	return r;
}

static std::string place_name(int entry) { return entry < 0 ? "#" + std::to_string(-1 - entry) : flist_DirItem(entry)->de.d_name; }
static int place_here() { return extra >= 0 ? -1 - extra : flist_iSelectedEntry(); }

// The result is that of fe_home()
static int go_to(int entry)
{
	fe_write_file(FE_PLACE, place_name(entry));
	restart_asked = cold = day_reading = false;
	day_from = 0;
	if (entry >= 0)
	{
		extra = -1;
		flist_select(entry);
		return 8;
	}
	extra = -1 - entry;
	if (extra == FE_RANDOM) draw_game();
	set_card();
	return 4;
}

static int turn_tab(int by)
{
	int tab = tab_here();
	if (extra >= 0 || flist_nDirEntries()) tab_place[tab] = place_name(place_here());
	std::vector<int> l;
	do { tab = (tab + by + FE_TABS) % FE_TABS; l = tab_entries(tab); } while (l.empty()); // two of them never are
	for (int i : l) if (place_name(i) == tab_place[tab]) return go_to(i);
	return go_to(l[0]);
}

// The text about a game: right goes into it, up and down move it, left or B goes back. Below zero: not for it
static int text_key(unsigned int key, bool up, bool down)
{
	const int more = view.story_more;
	const bool back = key == (KEY_BACK | UPSTROKE) || key == (KEY_ESC | UPSTROKE);
	if (!cur.st.day.text[0] || (!day_reading && (key != KEY_RIGHT || !more))) return -1;
	int by = up ? -1 : down ? 1 : key == KEY_PAGEUP ? -7 : key == KEY_PAGEDOWN ? 7 : 0;
	if (key == KEY_RIGHT) day_reading = true;
	else if (key == KEY_LEFT || back) { day_reading = false; day_from = 0; }
	else if (!by) return key == KEY_BACK || key == KEY_ESC ? 4 : -1;
	day_from = std::max(0, std::min(more, day_from + by));
	return 4;
}

static int day_key(unsigned int key, bool up, bool down)
{
	if (extra != FE_DAY) return -1;
	const bool back = key == (KEY_BACK | UPSTROKE) || key == (KEY_ESC | UPSTROKE);
	if (!cur.st.day.text[0]) return -1;
	if (key == KEY_TAB) { day_reading = !day_reading; day_from = 0; } // X: the text over the picture
	else if (!day_reading) return -1;
	else if (back) { day_reading = false; day_from = 0; }
	else if (up || down || key == KEY_PAGEUP || key == KEY_PAGEDOWN) day_from = std::max(0, std::min((int)view.story_more, day_from + (up ? -1 : down ? 1 : key == KEY_PAGEUP ? -7 : 7)));
	else return key == KEY_LEFT || key == KEY_RIGHT || key == KEY_BACK || key == KEY_ESC ? 4 : -1;
	set_card();
	return 4;
}

static int turning = 0;                       // once the list of cores is there
static std::string turn_from;

int fe_turn(unsigned int key)
{
	const FeState &s = cur.st;
	if (fe_state <= 0 || !is_menu() || panel || (key != KEY_MINUS && key != KEY_EQUAL)) return 0;
	if (s.is_list && (!s.home || s.games || !s.path[0])) return 0; // no tabs, or they are at hand
	turning = key == KEY_EQUAL ? 1 : -1;
	turn_from = !s.is_list ? "#" + std::to_string(extra) : s.tool ? "#" + std::to_string(s.tool) : std::string(s.path).substr(0, std::string(s.path).find('/'));
	return 1;
}

struct Below { int kind, at, kb; };
static std::vector<Below> below;              // where the way back leads
static std::string new_name, list_name;       // of a collection; list_name: the open one, empty: most played
static bool hides() { return options.hide < 0 ? cfg.video_off > 0 : options.hide; } // who has set a black screen in the MiSTer.ini wants it
static std::string doomed;                    // a collection or a screenshot X was pressed on once
static FeGame subject;                        // the game that goes into a collection
static FeFilter filter;
static std::shared_ptr<const FeFacts> facts;
static std::vector<FeCollection> collections;
static std::vector<FeShot> shots;
static bool full = false;
enum { SET_MODE, SET_SYNC, SET_VRR, SET_FIT, SET_GAME_MODE, SET_COLOURS, SET_BRIGHT, SET_CONTRAST, SET_SATURATION, SET_HUE, SET_HDR, SET_NITS, SET_RANGE, SET_VOLUME, SET_CORE_VOLUME, SET_THEME, SET_CLEAR, SET_SIZE, SET_WIDTH, SET_LOOK, SET_STRIPES, SET_LANGUAGE, SET_TOP, SET_SIGNS, SET_IP, SET_FREE, SET_START, SET_COVERS, SET_STORAGE, SET_PAD, SET_KEYS, SET_MOUSE, SET_FORGET, SET_RUMBLE, SET_IDLE_OFF, SET_BUTTONS, SET_AUTOFIRE, SET_SPACE, SET_INI, SET_HIDE, SET_CRT, SET_NEWS, SET_INFO, SET_RESTART, SETS };
static const int set_first[FE_SETS + 1] = { SET_MODE, SET_VOLUME, SET_THEME, SET_TOP, SET_START, SET_PAD, SET_SPACE, SETS }; // of each group
static int  set_group = 0;                    // FE_SET_...
static bool set_in = false;                   // the cursor is on the settings of the group, at panel_at
static bool set_back = false;                 // a screen of the system was opened from one of them: come back to it
static int  settings_at = 0;
static int  ini_at = -1;                      // the MiSTer.ini shown, not in use before OK
static int came_from = 0;                     // FE_SCRIPTS or FE_DOCS: the menu of the system was opened for these

static bool small_fits()
{
	int w = 0, h = 0;
	video_get_output(&w, &h);
	return fe_has_small(w, h);
}

static void leave_panels()
{
	panel = NO_PANEL;
	below.clear();
	full = false;
}

static bool of_games(int p) { return p == SEARCH_PANEL || p == FILTER_PANEL || p == GAMES_PANEL; }

// The games of the library with these paths
static std::vector<int> find_games(const std::vector<std::string> &paths)
{
	static std::shared_ptr<const FeLibrary> of;
	static std::map<std::string, int> index;
	std::vector<int> o;
	if (!lib) return o;
	if (of != lib)
	{
		of = lib;
		index.clear();
		for (int i = 0; i < (int)lib->games.size(); i++) index[fe_game_key(lib->games[i].path)] = i;
	}
	for (auto &p : paths) { auto i = index.find(fe_game_key(p)); if (i != index.end()) o.push_back(i->second); }
	return o;
}

static std::vector<int> most_played()
{
	std::vector<std::string> p;
	for (auto &t : fe_time_all()) p.push_back(t.path);
	return find_games(p);
}

static std::string covers_text()
{
	const FeCoverStatus c = fe_covers_status();
	char b[64];
	std::string o;
	switch (c.state)
	{
	case FE_COVERS_OFF:     return "";
	case FE_COVERS_READY:
	case FE_COVERS_LOADING: break;
	case FE_COVERS_OFFLINE: o = tr("No connection. It will try again"); break;
	case FE_COVERS_BUSY:    o = tr("The server is busy. It will try again"); break;
	case FE_COVERS_FULL:    o = tr("Stopped: less than 1 GB free on the card"); break;
	default:                o = tr("Paused"); break;
	}
	snprintf(b, sizeof(b), tr("%d downloaded"), c.got);
	return (o.empty() ? "" : "\n\n" + o) + (c.got ? std::string("\n\n") + b : "");
}

extern const char *version; // main.cpp

static std::string about_system()
{
	std::string o = "MiSTer " + std::string(version + 5), os = fe_read_file("/MiSTer.version", 16);
	while (!os.empty() && !isalnum((unsigned char)os.back())) os.pop_back();
	if (!os.empty()) o += "  OS " + os;
	return o;
}

// How full the card is: percent in use + 1, then the text
static std::string space_text(double *left)
{
	struct statvfs v;
	if (statvfs(getRootDir(), &v) || !v.f_blocks) return "";
	const double gb = (double)v.f_bsize / (1 << 30), all = v.f_blocks * gb, used = all - v.f_bavail * gb;
	*left = v.f_bavail * gb;
	char b[24];
	snprintf(b, sizeof(b), "%c%.0f %s %.0f GB", (char)(1 + (int)(used * 100 / all)), used, tr("of"), all);
	return b;
}

// The same for the bar on top
static void find_space(bool at_once)
{
	static unsigned long timer = 0;
	if (!at_once && timer && !CheckTimer(timer)) return;
	timer = GetTimer(30000);
	char b[sizeof(cur.st.space)] = "";
	int low = 0;
	double left = 0;
	const std::string t = options.space ? space_text(&left) : "";
	if (!t.empty())
	{
		snprintf(b, sizeof(b), left >= 1000 ? "%s %.1fTB" : left < 10 ? "%s %.1fGB" : "%s %.0fGB", getStorage(0) ? "USB" : "SD", left >= 1000 ? left / 1024 : left);
		if (fe_language() == FE_PORTUGUESE) for (char *c = b; *c; c++) if (*c == '.') *c = ',';
		low = t[0] > 90; // percent in use + 1
	}
	if (!strcmp(b, cur.st.space) && low == cur.st.space_low) return;
	memset(cur.st.space, 0, sizeof(cur.st.space));
	strcpy(cur.st.space, b);
	cur.st.space_low = low;
	touched = true;
}

static std::string ram_text()
{
	const std::string t = fe_read_file("/proc/meminfo", 4096);
	const auto mb = [&](const char *key) { const size_t p = t.find(key); return p == std::string::npos ? 0 : atoi(t.c_str() + p + strlen(key)) / 1024; };
	const int all = mb("MemTotal:"), left = mb("MemAvailable:");
	if (!all) return "";
	return "  RAM " + std::to_string(all - left) + " " + tr("of") + " " + std::to_string(all) + " MB";
}

static std::string ini_name(int n)
{
	if (!n) return "Main";
	const char *name = cfg_get_short_name(n);
	return name[0] == '_' ? name + 1 : name;
}

// Another file has a line of its own for the program
static bool ini_has_us(int n)
{
	const std::string t = fe_read_file(std::string(getRootDir()) + "/" + cfg_get_name(n), 1 << 20);
	for (size_t p = 0, e; p < t.size(); p = e + 1)
	{
		e = std::min(t.size(), t.find('\n', p));
		const std::string l = t.substr(p, e - p);
		const size_t a = l.find_first_not_of(" \t");
		if (a != std::string::npos && !strncasecmp(l.c_str() + a, "main", 4) && strcasestr(l.c_str(), "MiSTer_Frontend")) return true;
	}
	return false;
}

static void next_ini(int by)
{
	const int n = cfg_get_count();
	for (int i = 0; i < n; i++)
	{
		ini_at = (ini_at + by + n) % n;
		if (cfg_get_name(ini_at)[0]) return;
	}
}

static std::string output_text()
{
	char b[48] = "", mode[24] = "";
	float mhz = 0, hz = 0;
	video_scaler_description(b, sizeof(b));
	if (sscanf(b, "%23s %fMHz %fHz", mode, &mhz, &hz) < 1) return "";
	if (hz > 0) snprintf(b, sizeof(b), "%s %.0f Hz", mode, hz);
	else snprintf(b, sizeof(b), "%s", mode);
	return b;
}

static std::string network_text()
{
	std::string o;
#ifdef __linux__
	struct ifaddrs *all;
	if (!getifaddrs(&all))
	{
		for (struct ifaddrs *i = all; i; i = i->ifa_next)
		{
			if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || (strcmp(i->ifa_name, "eth0") && strncmp(i->ifa_name, "wlan", 4))) continue;
			char ip[24];
			inet_ntop(AF_INET, &((struct sockaddr_in*)i->ifa_addr)->sin_addr, ip, sizeof(ip));
			o += (o.empty() ? "" : "  ") + std::string(i->ifa_name[0] == 'e' ? tr("Cable") : "Wi-Fi") + " " + ip;
		}
		freeifaddrs(all);
	}
#endif
	if (o.empty()) o = tr("No network");
	static struct battery_data_t bat;
	static bool has = false;
	static unsigned long timer = 0;
	if (!timer || CheckTimer(timer)) { timer = GetTimer(5000); has = getBattery(0, &bat); }
	if (has && bat.capacity >= 0) o += "  " + std::string(tr("Battery")) + " " + std::to_string(bat.capacity) + "%";
	return o;
}

// --- The MiSTer.ini ----------------------------------------------------------------
// Read when the settings open. What the player changes is shown at once and written a little later, all in one
// go: with the colours that is one time instead of fifty
static std::string ini_text;                  // with the changes in it
static std::string ini_file;
static struct { std::mutex lock, writing; std::string file; FeIniChanges all; } ini_todo;
static unsigned long ini_timer = 0;
static std::atomic<bool> ini_lost(false), ini_kept(false);

static void ini_open()
{
	fe_settings_flush();
	ini_file = std::string(getRootDir()) + "/" + cfg_get_name(altcfg());
	ini_text = fe_read_file(ini_file, 4 << 20);
}

static int ini_get(const char *key, int without)
{
	std::string v;
	return fe_ini_get(ini_text, key, v) && !v.empty() ? (int)strtoul(v.c_str(), nullptr, 0) : without;
}

static void ini_put(const char *key, const std::string &value)
{
	ini_text = fe_ini_set(ini_text, key, value);
	std::lock_guard<std::mutex> l(ini_todo.lock);
	ini_todo.file = ini_file;
	auto i = std::find_if(ini_todo.all.begin(), ini_todo.all.end(), [&](const std::pair<std::string, std::string> &c) { return c.first == key; });
	if (i != ini_todo.all.end()) i->second = value; else ini_todo.all.push_back({ key, value });
	ini_timer = GetTimer(3000);
}

static void ini_put(const char *key, int value) { ini_put(key, std::to_string(value)); }

// Also before another program starts, or the MiSTer again: waits until all is on the card
void fe_settings_flush()
{
	std::lock_guard<std::mutex> w(ini_todo.writing);
	FeIniChanges all;
	std::string file;
	{ std::lock_guard<std::mutex> l(ini_todo.lock); all.swap(ini_todo.all); file = ini_todo.file; }
	if (!all.empty()) (fe_ini_save(file, all) ? ini_kept : ini_lost) = true;
}

// Without a mode in the MiSTer.ini it is the one the television asks for
static const struct { const char *mode, *name; } modes[] =
{
	{ "", "Automatic" }, { "6", "640x480 60" }, { "2", "720x480 60" }, { "3", "720x576 50" }, { "5", "800x600 60" }, { "11", "1024x600 60" }, { "1", "1024x768 60" }, { "7", "1280x720 50" }, { "0", "1280x720 60" },
	{ "4", "1280x1024 60" }, { "10", "1366x768 60" }, { "9", "1920x1080 50" }, { "8", "1920x1080 60 (recommended)" }, { "2048,1152,60", "2048x1152 60" }, { "12", "1920x1440 60" }, { "13", "2048x1536 60" }, { "14", "2560x1440 60" },
};
enum { FE_MODES = sizeof(modes) / sizeof(*modes) }; // and behind them the one the player has written himself
static int mode_at = -1;                      // shown, -1: the one in use
static bool mode_trying = false;
static unsigned long mode_calm = 0;           // until then the TV may still be black: the menu button hides nothing
static unsigned long mode_until = 0;
static std::string mode_before;               // what the menu had
static std::string mode_own;
static bool mode_kept = false;                // and not yet known to be on the card
static std::map<int, int> ini_touched;        // the settings changed since the last write that went well, and what they were

static int mode_in_use()
{
	std::string v;
	if (!fe_ini_get(ini_text, "video_mode", v)) v.clear();
	mode_own.clear();
	if (v.empty()) return 0;
	for (int i = 1; i < FE_MODES; i++) if (v == modes[i].mode) return i;
	if (v.find_first_not_of("0123456789") == std::string::npos) for (int i = 1; i < FE_MODES; i++) if (atoi(v.c_str()) == atoi(modes[i].mode)) return i;
	mode_own = v;
	return FE_MODES;
}

static std::string mode_name(int n)
{
	if (n < FE_MODES) return tr(modes[n].name);
	int w = 0, h = 0, at = 0;
	double hz = 0;
	char b[32];
	if (sscanf(mode_own.c_str(), "%d , %d , %lf %n", &w, &h, &hz, &at) < 3 || (mode_own[at] && isdigit((unsigned char)mode_own[mode_own.find_first_not_of(", ", at) == std::string::npos ? at : mode_own.find_first_not_of(", ", at)]))) return tr("Your own");
	snprintf(b, sizeof(b), "%dx%d %.0f", w, h, hz);
	return b;
}

static void mode_back()
{
	if (!mode_trying) return;
	mode_trying = false;
	mode_at = -1;
	video_fe_mode(mode_before.c_str());
	mode_calm = GetTimer(5000);
	touched = true;
}

static void mode_try()
{
	if (mode_at < 0 || mode_at == mode_in_use() || cfg.direct_video) return;
	if (!mode_kept) mode_before = cfg.video_conf;
	mode_trying = true;
	mode_until = GetTimer(15000);
	video_fe_mode(mode_at < FE_MODES ? modes[mode_at].mode : mode_own.c_str());
	touched = true;
}

static void mode_keep()
{
	mode_trying = false;
	mode_kept = true;
	ini_put("video_mode", mode_at < FE_MODES ? modes[mode_at].mode : mode_own);
	ini_timer = GetTimer(0); // at once
	mode_at = -1;
}

// What a setting may be. Beyond these the screen could go black, with nothing left to turn it back by
static const struct { int set; const char *key; int first; std::vector<int> all; int least, most, step; } ini_settings[] =
{
	{ SET_SYNC, "vsync_adjust", 0, { 0, 1, 2 }, 0, 0, 0 },
	{ SET_VRR, "vrr_mode", 0, { 0, 1, 2, 3, 4 }, 0, 0, 0 },
	{ SET_FIT, "vscale_mode", 0, { 0, 1, 2, 3, 4, 5 }, 0, 0, 0 },
	{ SET_GAME_MODE, "hdmi_game_mode", 0, { 0, 1 }, 0, 0, 0 },
	{ SET_BRIGHT, "video_brightness", 50, {}, 25, 75, 1 },
	{ SET_CONTRAST, "video_contrast", 50, {}, 25, 100, 1 },
	{ SET_SATURATION, "video_saturation", 100, {}, 0, 100, 2 },
	{ SET_HUE, "video_hue", 0, {}, 0, 355, 5 },
	{ SET_HDR, "hdr", 0, { 0, 1, 2 }, 0, 0, 0 },
	{ SET_NITS, "hdr_max_nits", 1000, { 400, 600, 800, 1000, 1500, 2000, 4000 }, 0, 0, 0 },
	{ SET_RANGE, "hdmi_limited", 0, { 0, 1, 2 }, 0, 0, 0 },
	{ SET_RUMBLE, "rumble", 1, { 0, 1 }, 0, 0, 0 },
	{ SET_IDLE_OFF, "bt_auto_disconnect", 0, { 0, 5, 10, 15, 30, 60 }, 0, 0, 0 },
	{ SET_BUTTONS, "gamepad_defaults", 0, { 0, 1 }, 0, 0, 0 },
	{ SET_AUTOFIRE, "disable_autofire", 0, { 0, 1 }, 0, 0, 0 },
};

static int ini_value(int set)
{
	for (auto &i : ini_settings) if (i.set == set) return ini_get(i.key, i.first);
	return 0;
}

// A value put to work. true: the picture has to follow
static bool ini_live(int set, int v)
{
	switch (set) // the others count when a game starts
	{
	case SET_GAME_MODE:  cfg.hdmi_game_mode = v; break;
	case SET_BRIGHT:     cfg.video_brightness = v; break;
	case SET_CONTRAST:   cfg.video_contrast = v; break;
	case SET_SATURATION: cfg.video_saturation = v; break;
	case SET_HUE:        cfg.video_hue = v; break;
	case SET_HDR:        cfg.hdr = v; break;
	case SET_NITS:       cfg.hdr_max_nits = v; cfg.hdr_avg_nits = v / 4; break;
	case SET_RANGE:      cfg.hdmi_limited = v; break;
	case SET_RUMBLE:     cfg.rumble = v; return false;
	case SET_IDLE_OFF:   cfg.bt_auto_disconnect = v; return false;
	case SET_BUTTONS:    cfg.gamepad_defaults = v; return false;
	case SET_AUTOFIRE:   cfg.disable_autofire = v; return false;
	default: return false;
	}
	return true;
}

// Nothing could be written: what is seen is again what the file says, and not only the words on the page
static void ini_undo()
{
	ini_open();
	bool colours = false;
	for (auto &i : ini_touched) if (ini_live(i.first, i.second)) colours = true;
	ini_touched.clear();
	if (colours) video_fe_colours();
	if (mode_kept) video_fe_mode(mode_before.c_str());
	mode_kept = false;
	mode_at = -1;
	touched = true;
}

// by 0: as it is without a line in the MiSTer.ini
static bool change_ini(int set, int by)
{
	for (auto &i : ini_settings) if (i.set == set)
	{
		const int was = ini_get(i.key, i.first);
		int v = i.first;
		if (by && i.all.empty())
		{
			v = was + by * i.step;
			if (set == SET_HUE) v = v < 0 ? i.most : v > i.most ? 0 : v; // a circle
			v = std::max(i.least, std::min(i.most, v));
		}
		else if (by)
		{
			const int n = (int)i.all.size();
			int at = 0;
			while (at < n && i.all[at] < was) at++;
			if (at < n && i.all[at] == was) at += by; else if (by < 0) at--; // one of his own: the next one
			v = i.all[set == SET_NITS ? std::max(0, std::min(n - 1, at)) : (at + n) % n];
		}
		if (v == was) return true;
		ini_put(i.key, v);
		ini_touched.emplace(set, was);
		if (set == SET_NITS) ini_put("hdr_avg_nits", v / 4);
		if (ini_live(set, v)) video_fe_colours();
		return true;
	}
	return false;
}

static std::string ini_words(int set)
{
	const int v = ini_value(set);
	const auto word = [&](std::initializer_list<const char*> l) { return v >= 0 && v < (int)l.size() ? std::string(tr(l.begin()[v])) : std::to_string(v); };
	switch (set)
	{
	case SET_SYNC:      return word({ "Normal", "Of the game", "Least delay" });
	case SET_VRR:       return word({ "Off", "Automatic", "FreeSync", "VESA", "MiSTer" });
	case SET_FIT:       return word({ "Full height", "Whole steps", "Steps of 0.5", "Steps of 0.25", "Whole, of the game", "Whole, of the TV" });
	case SET_HDR:       return word({ "Off", "HLG", "DCI P3" });
	case SET_RANGE:     return word({ "Full", "Limited", "16-255" });
	case SET_BUTTONS:   return word({ "Name", "Position" });
	case SET_GAME_MODE: case SET_RUMBLE: return word({ "Off", "On" });
	case SET_AUTOFIRE:  return word({ "On", "Off" });
	case SET_IDLE_OFF:  return v ? std::to_string(v) + " min" : tr("Off");
	case SET_NITS:      return v == 1000 ? tr("Normal") : std::to_string(v) + " nits";
	default:            return std::to_string(v);
	}
}

// The right half of the main menu while the cursor is on Settings, or in them
static void fill_settings()
{
	FeState &s = cur.st;
	static const struct { const char *name; int kind; const char *note; } rows[SETS] =
	{
		{ "Resolution", FE_ROW_VALUE, "Left and right to choose another one. The menu is sharpest in 1920x1080" },
		{ "Sync", FE_ROW_VALUE, "" },
		{ "VRR", FE_ROW_VALUE, "The TV follows the game, if it has VRR. Needs Sync: Normal" },
		{ "Fit", FE_ROW_VALUE, "Size of the game on the TV. From the next game on" },
		{ "Game mode of the TV", FE_ROW_VALUE, "Asks the TV for its mode with less delay" },
		{ "Colours", FE_ROW_HEAD, "" },
		{ "Brightness", FE_ROW_VALUE, "Of the menu and the games. OK: as at first" },
		{ "Contrast", FE_ROW_VALUE, "Of the menu and the games. OK: as at first" },
		{ "Saturation", FE_ROW_VALUE, "From no colour to full colour. OK: as at first" },
		{ "Hue", FE_ROW_VALUE, "Turns all colours. OK: as at first" },
		{ "HDR", FE_ROW_VALUE, "Only for a TV with HDR. HLG suits most" },
		{ "Strength of HDR", FE_ROW_VALUE, "How bright it may get, with HDR on. OK: as at first" },
		{ "Colour range", FE_ROW_VALUE, "Full for most TVs. Limited if dark parts are lost" },
		{ "Global volume", FE_ROW_LEVEL, "Left and right. OK: mute" },
		{ "Core volume", FE_ROW_LEVEL, "Of this menu. Each core keeps its own, in its menu during the game" },
		{ "Colour of the menus", FE_ROW_VALUE, "Of all menus, also during a game" },
		{ "Opacity of the menu", FE_ROW_VALUE, "Less shows more of the wallpaper. More is easier to read" },
		{ "Size of the menu", FE_ROW_VALUE, "All of the main menu: letters, icons and pictures" },
		{ "Width of the menu", FE_ROW_VALUE, "Less shows more of the wallpaper. The least still has room for all" },
		{ "Show icons", FE_ROW_VALUE, "Beside the entries of the main menu" },
		{ "Striped lists", FE_ROW_VALUE, "Every other line is a little lighter in the lists of games and files" },
		{ "Language", FE_ROW_VALUE, "Of all screens. What a core has of its own may stay in English" },
		{ "Style of the top", FE_ROW_VALUE, "Look of the bar with the address, the date and the time" },
		{ "Icons at the top", FE_ROW_VALUE, "A small drawing before the address, the free space, the date and the time" },
		{ "IP address", FE_ROW_VALUE, "The address in your network, at the top of the menu" },
		{ "Free space", FE_ROW_VALUE, "What is left on the card, at the top of the menu. Yellow when it is nearly full" },
		{ "Start in", FE_ROW_VALUE, "The main menu, or the list with the game you played last" },
		{ "Download pictures", FE_ROW_VALUE, "From the libretro project, when the cursor stops on a game without one" },
		{ "Games are on", FE_ROW_TEXT, "The MiSTer starts again after the change" },
		{ "Joypad buttons", FE_ROW_OPENS, "Tell the MiSTer which button is which" },
		{ "Keyboard", FE_ROW_OPENS, "Give a key the place of another one" },
		{ "Mouse buttons", FE_ROW_OPENS, "Tell the MiSTer which button is which" },
		{ "Forget the buttons", FE_ROW_OPENS, "Joypad and mouse as they were at first" },
		{ "Rumble", FE_ROW_VALUE, "The controller shakes when the game asks for it, if it can" },
		{ "Turn off when idle", FE_ROW_VALUE, "A Bluetooth controller that nobody uses goes off after this time" },
		{ "Buttons by", FE_ROW_VALUE, "Name: A is the button with an A. Position: A is where the console of the game had it. From the next game on" },
		{ "Autofire", FE_ROW_VALUE, "Buttons that repeat by themselves. Off: never by accident" },
		{ "SD card", FE_ROW_SPACE, "" },
		{ "MiSTer.ini", FE_ROW_VALUE, "Left and right to choose, if you have more than one" },
		{ "Hide the menu", FE_ROW_VALUE, "Without a key for a while only the wallpaper stays. The time is osd_timeout in the MiSTer.ini" },
		{ "Use on a CRT", FE_ROW_VALUE, "Not tested yet: some things may look wrong or strange on the screen. Counts from the next start" },
		{ "New versions", FE_ROW_VALUE, "Looks every 4 hours on the internet and tells you. Sends nothing about you, and installs only when you want it" },
		{ "Information", FE_ROW_TEXT, "" },
		{ "Restart", FE_ROW_VALUE, "" },
	};
	const bool open = panel == OPTIONS_PANEL, here = open && set_in;
	double room = 0; // GB
	if (!here || ini_at < 0) ini_at = altcfg();
	if (!here || panel_at != SET_MODE) mode_at = -1;
	s.set_group = open ? set_group : FE_SET_CLOSED;
	setstr(s.version, "MiSTer Hi " FE_VERSION, sizeof(s.version));
	const int first = open && set_group >= 0 ? set_first[set_group] : 0, end = open && set_group >= 0 ? set_first[set_group + 1] : 0;
	s.rows = end - first;
	s.row_at = here ? panel_at - first : -1;
	memset(s.row, 0, sizeof(s.row));
	for (int n = first; n < end; n++)
	{
		auto &r = s.row[n - first];
		setstr(r.name, tr(rows[n].name), sizeof(r.name));
		r.kind = rows[n].kind;
		const char *v = "";
		switch (n)
		{
		case SET_VOLUME:
			if (get_volume() & 0x10) { r.kind = FE_ROW_VALUE; v = tr("Mute"); }
			else r.value[0] = (char)(8 - (get_volume() & 7));
			break;
		case SET_SPACE:
			if (getStorage(0)) setstr(r.name, tr("USB disk"), sizeof(r.name));
			setstr(r.value, space_text(&room).c_str(), sizeof(r.value));
			break;
		case SET_CORE_VOLUME:
		{
			const int c = get_core_volume();
			r.value[0] = (char)(8 - (c & 7));
			r.value[1] = (char)(c & 0x40 ? 2 : c & 0x20 ? 1 : 0); // louder than the core
			break;
		}
		case SET_MODE:     { static std::string name; name = mode_name(mode_at < 0 ? mode_in_use() : mode_at); v = name.c_str(); break; }
		case SET_INI:      { static std::string name; name = ini_name(ini_at); v = name.c_str(); break; }
		case SET_NEWS:     v = tr(options.news ? "Tell me" : "Off"); break;
		case SET_INFO:     { static std::string mode; mode = output_text(); v = mode.c_str(); break; }
		case SET_LANGUAGE: v = fe_language_name(options.language); break;
		case SET_IP:       v = tr(options.ip ? "On" : "Off"); break;
		case SET_FREE:     v = tr(options.space ? "On" : "Off"); break;
		case SET_TOP:      v = tr(options.top ? "Capsules" : "Square"); break;
		case SET_SIGNS:    v = tr(options.top_signs ? "On" : "Off"); break;
		case SET_LOOK:     v = tr(options.icons ? "On" : "Off"); break;
		case SET_STRIPES:  v = tr(options.stripes ? "On" : "Off"); break;
		case SET_THEME:    { static const char *names[FE_THEMES] = { "Original", "Blue", "Green", "Purple", "Yellow", "Gray", "Cyan", "Black" }; v = tr(names[options.theme]); break; }
		case SET_CLEAR:    { static const char *steps[FE_CLEARS] = { "95%", "85%", "75%", "65%", "50%" }; v = steps[options.clear]; break; }
		case SET_SIZE:     v = tr(!options.smaller || !small_fits() ? "Large" : options.smaller == 1 ? "Medium" : "Small"); break;
		case SET_WIDTH:    { static const char *steps[FE_WIDTHS] = { "100%", "95%", "90%", "85%", "80%" }; v = steps[options.narrow]; break; }
		case SET_HIDE:     v = tr(hides() ? "On" : "Off"); break;
		case SET_CRT:      v = tr(options.crt ? "On" : "Off"); break;
		case SET_START:    v = tr(options.last_list ? "Last list" : "Main menu"); break;
		case SET_COVERS:   v = tr(options.covers == FE_GET_COVERS ? "Cover" : options.covers == FE_GET_SCREENS ? "Game screen" : options.covers == FE_GET_DAY ? "Game of the day" : "Off"); break;
		case SET_STORAGE:  v = getStorage(0) ? "USB" : tr("SD card"); break;
		case SET_RESTART:  v = tr(restart_asked ? "OK again: yes" : cold ? "Everything" : "Only the menu"); break;
		case SET_SYNC: case SET_VRR: case SET_FIT: case SET_GAME_MODE: case SET_BRIGHT: case SET_CONTRAST: case SET_SATURATION: case SET_HUE: case SET_HDR: case SET_NITS: case SET_RANGE:
		case SET_RUMBLE: case SET_IDLE_OFF: case SET_BUTTONS: case SET_AUTOFIRE: { static std::string word; word = ini_words(n); v = word.c_str(); break; }
		}
		if (r.kind == FE_ROW_VALUE || r.kind == FE_ROW_TEXT) setstr(r.value, v, sizeof(r.value));
	}
	std::string note;
	if (here) note = tr(rows[panel_at].note);
	if (here && panel_at == SET_MODE && cfg.direct_video) note = tr("Not with direct_video");
	else if (here && panel_at == SET_MODE && mode_trying)
	{
		char b[96];
		const unsigned long left = mode_until - GetTimer(0);
		snprintf(b, sizeof(b), tr("OK keeps it. Goes back by itself in %d"), left > 15000 ? 0 : (int)(left + 999) / 1000);
		note = b;
	}
	else if (here && panel_at == SET_MODE && mode_at >= 0 && mode_at != mode_in_use()) note = tr("OK to try it for 15 seconds");
	if (here && panel_at == SET_SYNC) { static const char *t[] = { "The TV keeps its own pace. Right for most", "Smoother: the TV follows the game. Not all TVs can", "Smoother and with the least delay. Not all TVs can" }; note = tr(t[std::max(0, std::min(2, ini_value(SET_SYNC)))]); }
	if (here && panel_at == SET_SIZE && !small_fits()) note = tr("This resolution has too few pixels for smaller letters");
	if (here && panel_at == SET_COVERS && options.covers == FE_GET_DAY) note = tr("Only its cover and its screen, two small files a day. Nothing for the lists");
	else if (here && panel_at == SET_COVERS && !covers_text().empty()) note = covers_text();
	for (size_t p; (p = note.find("\n\n")) != std::string::npos;) note.replace(p, 2, p ? ". " : "");
	if (here && panel_at == SET_STORAGE && !getStorage(1) && !isUSBMounted()) note = tr("No USB disk is connected");
	if (here && panel_at == SET_RESTART) note = tr(cold ? "The whole system, as when the power comes on. Left and right to choose" : "Quick, the system stays on. Left and right to choose");
	if (here && panel_at == SET_INFO) note = network_text() + ram_text();
	if (here && panel_at == SET_SPACE) 
	{
		char b[64];
		snprintf(b, sizeof(b), tr("%.1f GB free"), room);
		if (fe_language() == FE_PORTUGUESE) for (char *c = b; *c; c++) if (*c == '.') *c = ',';
		note = b;
	}
	if (here && panel_at == SET_INI && ini_at != altcfg()) note = tr(ini_has_us(ini_at) ? "OK to use it. The menu starts again" : "OK to use it. It opens the official menu of the MiSTer until it is turned off");
	if (note.empty() && (!open || here || set_group == FE_SET_SYSTEM)) { static const std::string about = about_system(); note = about; }
	setstr(s.note, note.c_str(), sizeof(s.note));
	touched = true;
}

// On the card at once, but the menu does not wait for it
static std::atomic<bool> options_lost(false);
static void keep_options()
{
	static std::mutex lock, file;
	static FeOptions last;
	{ std::lock_guard<std::mutex> l(lock); last = options; }
	std::thread([]
	{
		to_core0();
		std::lock_guard<std::mutex> f(file);
		FeOptions o;
		{ std::lock_guard<std::mutex> l(lock); o = last; } // as it is now: two of these may come in any order
		if (!fe_options_save(o)) options_lost = true;
	}).detach();
}

static void change_setting(int n, int by)
{
	if (n == SET_MODE)
	{
		const int now = mode_in_use(), all = FE_MODES + !mode_own.empty();
		mode_at = ((mode_at < 0 ? now : mode_at) + by + all) % all;
		return;
	}
	if (change_ini(n, by)) return;
	switch (n)
	{
	case SET_VOLUME: set_volume(by); return;
	case SET_CORE_VOLUME: set_core_volume(by); return;
	case SET_INI: next_ini(by); return;
	case SET_LANGUAGE:
		options.language = (options.language + by + FE_LANGUAGES) % FE_LANGUAGES;
		fe_language_set(options.language);
		find_space(true); // "5,0GB"
		{ std::lock_guard<std::mutex> l(cmtx); ready.clear(); } // some facts hold words
		break;
	case SET_IP:
		options.ip = !options.ip;
		cur.st.no_ip = !options.ip;
		break;
	case SET_FREE:
		options.space = !options.space;
		find_space(true);
		break;
	case SET_TOP:
		options.top = !options.top;
		cur.st.top = options.top;
		break;
	case SET_SIGNS:
		options.top_signs = !options.top_signs;
		cur.st.top_signs = options.top_signs;
		break;
	case SET_LOOK:
		options.icons = !options.icons;
		cur.st.no_icons = !options.icons;
		break;
	case SET_STRIPES:
		options.stripes = !options.stripes;
		cur.st.stripes = options.stripes;
		break;
	case SET_THEME:
		options.theme = (options.theme + by + FE_THEMES) % FE_THEMES;
		cur.st.theme = options.theme;
		break;
	case SET_CLEAR: // right: more
		options.clear = (options.clear - by + FE_CLEARS) % FE_CLEARS;
		cur.st.clear = options.clear;
		break;
	case SET_SIZE:
		if (!small_fits()) return;
		options.smaller = (options.smaller - by + 3) % 3; // right: larger
		cur.st.smaller = options.smaller;
		break;
	case SET_WIDTH: // right: more
		options.narrow = (options.narrow - by + FE_WIDTHS) % FE_WIDTHS;
		cur.st.narrow = options.narrow;
		break;
	case SET_RESTART: cold = !cold; return;
	case SET_HIDE: options.hide = !hides(); break;
	case SET_CRT: options.crt = !options.crt; break;
	case SET_NEWS: options.news = !options.news; break;
	case SET_START: options.last_list = !options.last_list; break;
	case SET_COVERS:
	{
		static const int order[] = { FE_GET_DAY, FE_GET_COVERS, FE_GET_SCREENS, FE_GET_NOTHING };
		int at = 0;
		while (at < 3 && order[at] != options.covers) at++;
		options.covers = order[(at + by + 4) % 4];
	}
		cover_kind = options.covers;
		fe_covers_set(options.covers);
		{ std::lock_guard<std::mutex> l(cmtx); ready.clear(); } // the other picture may be there
		break;
	default: return;
	}
	keep_options();
}

// The text about the game whose options are open. The card is slow: it is read aside
static struct { std::mutex lock; std::string of; FeDayText about; } tale;
static std::atomic<bool> tale_new(false);

static void read_tale(const FeGame &g)
{
	const std::string of = std::to_string(fe_language()) + g.path;
	{
		std::lock_guard<std::mutex> l(tale.lock);
		if (tale.of == of) return;
		tale.of = of;
		tale.about = FeDayText();
	}
	day_reading = false;
	day_from = 0;
	std::thread([g, of]
	{
#ifdef __linux__
		cpu_set_t set; CPU_ZERO(&set); CPU_SET(0, &set);
		pthread_setaffinity_np(pthread_self(), sizeof(set), &set);
#endif
		FeDayText t;
		if (!fe_about(FE_INFO, g, t)) return;
		std::lock_guard<std::mutex> l(tale.lock);
		if (tale.of != of) return;
		tale.about = t;
		tale_new = true;
	}).detach();
}

static void show_tale()
{
	FeState &s = cur.st;
	memset(&s.day, 0, sizeof(s.day));
	if (panel != GAME_PANEL) return;
	std::lock_guard<std::mutex> l(tale.lock);
	setstr(s.day.folder, subject.sys < 0 ? "Arcade" : fe_sys_folder(subject.sys), sizeof(s.day.folder));
	setstr(s.day.text, tale.about.text[fe_language() == FE_PORTUGUESE].c_str(), sizeof(s.day.text));
	s.day.stars = tale.about.stars;
	s.day.reading = day_reading;
	s.day.from = day_from;
}

enum { ALL_SYSTEMS = -2 };
static int search_in = ALL_SYSTEMS;           // or one console, or -1: the arcade

static void fill_panel()
{
	FeState &s = cur.st;
	in_root = false;
	s.rail = 0;
	rail_on = false;
	if (panel == OPTIONS_PANEL)
	{
		// a part of the main menu
		s.is_list = s.home = 1;
		s.games = s.page = s.search = s.shots = s.full = s.asking = 0;
		memset(s.hint, 0, sizeof(s.hint));
		s.path[0] = 0;
		s.total = 0;
		if (!s.root_count) scan_root(s);
		extra = FE_SETTINGS;
		set_card();
		return;
	}
	const bool games = of_games(panel);
	std::string help, message;
	s.is_list = s.games = 1;
	s.home = is_menu();
	// during a game the side of the list tells the console: the one being chosen, not the running one
	const char *other = panel == SYSTEMS_PANEL ? fe_sys_folder(core.systems[0]) : foreign ? foreign->folder : "";
	setstr(s.place, is_menu() ? "" : other, sizeof(s.place));
	s.search = panel == SEARCH_PANEL ? FE_SEARCHING : panel == FILTER_PANEL ? FE_FILTERING : panel == NAME_PANEL ? FE_NAMING : FE_NOTHING;
	s.page = panel == GAME_PANEL ? 2 : panel == LISTS_PANEL || panel == COLLECT_PANEL;
	s.shots = panel == SHOTS_PANEL;
	s.full = s.shots && full;
	s.kb = s.search ? kb : -1;
	s.extra = -1;
	setstr(s.query, panel == NAME_PANEL ? new_name.c_str() : query.c_str(), sizeof(s.query));
	const char *title = "";
	switch (panel)
	{
	case SYSTEMS_PANEL: title = fe_systems[core.systems[0]].rbf; break;
	case SEARCH_PANEL:  title = search_in == ALL_SYSTEMS ? "Search" : search_in < 0 ? "Arcade" : fe_sys_folder(search_in); break;
	case FILTER_PANEL:  title = "Filter"; break;
	case GAMES_PANEL:   title = list_name.empty() ? "Most played" : list_name.c_str(); break;
	case LISTS_PANEL:   title = "My lists"; break;
	case SHOTS_PANEL:   title = "Screenshots"; break;
	case GAME_PANEL:    title = "Options"; break;
	default:            title = "Collections"; break;
	}
	const bool one = panel == SEARCH_PANEL && search_in != ALL_SYSTEMS;
	const bool filtered = memcmp(filter.v, FeFilter().v, sizeof(filter.v)) != 0;
	setstr(s.hint, panel == FILTER_PANEL && kb >= 0 && filtered ? tr("X: clear  Y: this row") :
		one ? tr("Start: all") :
		panel == SHOTS_PANEL && found.size() ? tr(doomed.empty() ? "X: delete" : "Delete? X: yes  B: no") : "", sizeof(s.hint));
	s.asking = panel == SHOTS_PANEL && !doomed.empty();
	setstr(s.path, panel == GAMES_PANEL && !list_name.empty() ? title : tr(title), sizeof(s.path));
	memset(&s.card, 0, sizeof(s.card));
	if (panel == COLLECT_PANEL || panel == NAME_PANEL || panel == GAME_PANEL) show_game(s.card, subject);
	show_tale();
	memset(s.field, 0, sizeof(s.field));
	if (panel == FILTER_PANEL)
	{
		static const char *names[FE_FILTERS] = { "Console", "Genre", "Year", "Players", "Order" };
		for (int i = 0; i < FE_FILTERS; i++)
		{
			setstr(s.field[i].name, i ? tr(names[i]) : names[i], sizeof(s.field[i].name));
			setstr(s.field[i].value, fe_filter_text(i, filter.v[i]).c_str(), sizeof(s.field[i].value));
		}
	}

	s.lead = panel == SYSTEMS_PANEL || s.page ? (int)found.size() : 0; // no games: nothing to count
	s.total = (int)found.size();
	panel_at = std::max(0, std::min(panel_at, s.total - 1));
	s.selected = panel_at;
	s.first = std::max(0, std::min(s.selected - FE_ENTRIES / 2, s.total - FE_ENTRIES));
	s.count = std::min(FE_ENTRIES, s.total - s.first);
	memset(s.entry, 0, sizeof(s.entry));
	for (int i = 0; i < s.count; i++)
	{
		FeEntry &e = s.entry[i];
		const int n = found[s.first + i];
		const bool here = s.first + i == panel_at;
		if (games)
		{
			show_game(e, lib->games[n]);
			FeTime t;
			if (panel == GAMES_PANEL && list_name.empty() && fe_time_of(fe_time_key(lib->games[n]), t)) setstr(e.tag, fe_time_text(t.seconds).c_str(), sizeof(e.tag));
			continue;
		}
		switch (panel)
		{
		case SYSTEMS_PANEL:
			if (n == NO_GAME) setstr(e.name, tr("Open without a game"), sizeof(e.name));
			else
			{
				e.is_dir = 1;
				setstr(e.name, fe_sys_title(n), sizeof(e.name));
				if (lib) snprintf(e.tag, sizeof(e.tag), "%d", lib->count[n]);
			}
			snprintf(e.key, sizeof(e.key), "!%s", fe_sys_folder(n == NO_GAME ? core.systems[0] : n));
			break;
		case SHOTS_PANEL:
			e.game = 1;
			setstr(e.name, shots[n].name.c_str(), sizeof(e.name));
			setstr(e.tag, shots[n].core.c_str(), sizeof(e.tag));
			setstr(e.key, ("@" + shots[n].file + "\n" + shots[n].core + "\n" + shots[n].date).c_str(), sizeof(e.key));
			break;
		case COLLECT_PANEL:
			if (n == (int)collections.size()) setstr(e.name, tr("New collection..."), sizeof(e.name));
			else
			{
				setstr(e.name, collections[n].name.c_str(), sizeof(e.name));
				setstr(e.tag, fe_collection_has(collections[n].name, subject.path) ? "[X]" : "[ ]", sizeof(e.tag));
			}
			break;
		case GAME_PANEL:
			setstr(e.name, tr(n == GAME_MANUAL ? "Read the manual" : n == GAME_COLLECTIONS ? "Collections" : "Favorite"), sizeof(e.name));
			if (n == GAME_MANUAL) setstr(e.tag, "PDF", sizeof(e.tag));
			if (n == GAME_FAVORITE) setstr(e.tag, s.card.fav ? "[X]" : "[ ]", sizeof(e.tag));
			break;
		case LISTS_PANEL:
		{
			const std::vector<int> g = n ? find_games(collections[n - 1].paths) : most_played();
			setstr(e.name, n ? collections[n - 1].name.c_str() : tr("Most played"), sizeof(e.name));
			if (lib) snprintf(e.tag, sizeof(e.tag), "%d", (int)g.size());
			if (!here) break;
			if (!doomed.empty()) { help = tr("Press X again to delete this collection. The games stay."); break; }
			help = n ? "" : std::string(tr("The games you have spent the most time with.")) + "\n\n";
			for (size_t k = 0; k < g.size() && k < (n ? 11u : 7u); k++) help += "\t" + lib->games[g[k]].name + "\n"; // one line each
			if (!n && g.empty()) help += tr("Play a game for a minute and it will be here.");
			if (n) help += std::string("\n") + tr("X: delete the collection");
			else if (collections.empty()) help += std::string("\n\n") + tr("To make a collection, press X on a game in any list, then Collections.");
			break;
		}
		}
	}
	if (games && !lib) message = tr("Reading the games...");
	else if (panel == FILTER_PANEL && !facts)
	{
		message = tr("Reading the arcade games...");
		message += " " + std::to_string(fe_facts_percent()) + "%\n" + tr("Only this first time");
	}
	else if (panel == SHOTS_PANEL && !s.total) message = std::string(tr("No screenshots yet"));
	else if (!s.total) message = tr(panel == SEARCH_PANEL && query.empty() ? "Write part of a name" : one ? "Nothing found here. Start: all the consoles" : "Nothing found");
	setstr(s.message, message.c_str(), sizeof(s.message));
	memset(s.help, 0, sizeof(s.help));
	setstr(s.help, help.c_str(), sizeof(s.help));
	setstr(cur.file, s.count ? s.entry[s.selected - s.first].name : "", sizeof(cur.file));
	preview_kind = -1;
	touched = true;
}

static std::string manual_file;

static std::string manual_of(const FeGame &g)
{
	return fe_manual(getRootDir(), g.sys < 0 ? "Arcade" : fe_sys_folder(g.sys), g.base);
}

const char *fe_manual_file() { return manual_file.c_str(); }

int fe_find_manual(const char *rom, char *path, int size)
{
	std::string p = rom;
	const size_t zip = p.find(".zip/");
	if (zip != std::string::npos) p.resize(zip + 4);
	FeGame g;
	if (!fe_game_from(getRootDir(), p, g)) return 0;
	const std::string m = manual_of(g);
	if (m.empty() || (int)m.size() >= size) return 0;
	setstr(path, m.c_str(), size);
	return 1;
}

static void look_up()
{
	const int was = panel == SYSTEMS_PANEL && panel_at < (int)found.size() ? found[panel_at] : NO_GAME;
	const auto rows = [&](int n) { for (int i = 0; i < n; i++) found.push_back(i); };
	found.clear();
	lib = fe_library();
	switch (panel)
	{
	case SEARCH_PANEL: 
		if (lib) found = fe_search(*lib, query);
		if (search_in != ALL_SYSTEMS) found.erase(std::remove_if(found.begin(), found.end(), [](int i) { return lib->games[i].sys != search_in; }), found.end());
		break;
	case FILTER_PANEL:
		fe_facts_start(getRootDir());
		facts = fe_facts();
		if (facts) { lib = facts->lib; found = fe_filter(*facts, filter); }
		break;
	case GAMES_PANEL:
		if (list_name.empty()) found = most_played();
		else for (auto &c : fe_collections()) if (c.name == list_name) found = find_games(c.paths);
		if (lib && !list_name.empty()) std::sort(found.begin(), found.end()); // the library is by name
		break;
	case LISTS_PANEL: collections = fe_collections(); rows(1 + (int)collections.size()); break;
	case COLLECT_PANEL: collections = fe_collections(); rows((int)collections.size() + 1); break;
	case GAME_PANEL:
		if (!manual_of(subject).empty()) found.push_back(GAME_MANUAL);
		found.push_back(GAME_COLLECTIONS);
		found.push_back(GAME_FAVORITE);
		break;
	case SHOTS_PANEL: rows((int)shots.size()); break;
	case SYSTEMS_PANEL:
		found.push_back(NO_GAME);
		for (int n : fe_core_games(getRootDir(), core)) { if (n == was) panel_at = (int)found.size(); found.push_back(n); }
		break;
	}
}

static bool open_settings = false;

static void open_panel(int kind)
{
	restart_asked = cold = false;
	if (panel) below.push_back({ panel, panel_at, kb });
	panel = kind;
	panel_at = 0;
	if (kind == OPTIONS_PANEL)
	{
		ini_open();
		set_in = set_back;
		set_group = 0;
		if (set_back) { panel_at = settings_at; while (panel_at >= set_first[set_group + 1]) set_group++; }
		set_back = false;
	}
	kb = kind == SEARCH_PANEL || kind == NAME_PANEL || kind == FILTER_PANEL ? 0 : -1;
	full = false;
	doomed.clear();
	if (kind == SEARCH_PANEL) query.clear();
	if (kind == NAME_PANEL) new_name.clear();
	if (kind == SHOTS_PANEL) shots = fe_shots(FE_SHOTS_DIR);
	if (kind == GAME_PANEL) { day_reading = false; day_from = 0; read_tale(subject); }
	look_up();
	fill_panel();
}

static void open_search(int in = ALL_SYSTEMS)
{
	search_in = in;
	open_panel(SEARCH_PANEL);
}

// The console of the open list of games
static int system_here()
{
	const std::string path = flist_Path();
	if (inside(path.c_str(), "_Arcade")) return -1;
	const int sys = fe_sys_of(path + "/x");
	return sys < 0 ? ALL_SYSTEMS : sys;
}

// One step back. What fe_home() returns for it
static int close_panel()
{
	if (below.empty()) { leave_panels(); return 8; }
	panel = below.back().kind;
	panel_at = below.back().at;
	kb = below.back().kb;
	below.pop_back();
	look_up();
	if (of_games(panel) && found.empty() && kb < 0) kb = panel == GAMES_PANEL ? -1 : 0;
	fill_panel();
	return 4;
}

// A core with games in more than one folder: Game Boy and Game Boy Color
static void open_systems(int sys)
{
	leave_panels();
	panel = SYSTEMS_PANEL;
	found.assign(1, sys); // look_up() keeps the cursor on it
	panel_at = 0;
	kb = -1;
	look_up();
	fill_panel();
}

// The list with the game played last
static bool open_last()
{
	FeGame g;
	if (!fe_game_from(getRootDir(), fe_last_load(), g)) return false;
	if (g.sys < 0) { folder = g.path.substr(0, g.path.find_last_of('/')); return folder[0] == '_'; }
	const std::string kept = fe_last_core(), usual = std::string("_Console/") + fe_systems[g.sys].rbf;
	std::string r = fe_core_resolve(getRootDir(), kept.empty() ? usual : kept);
	if (r.empty()) r = fe_core_resolve(getRootDir(), usual);
	const FeCore c = r.empty() ? FeCore() : fe_core(getRootDir(), r + ".rbf");
	if (c.rbf.empty()) return false;
	core = c;
	folder = fe_home_in(g.path);
	return true;
}

static bool flip_favorite(const FeGame &g)
{
	const bool on = !fe_is_favorite(getRootDir(), g.path);
	std::string m;
	if (on)
	{
		const std::string file = file_of_game(g);
		if (file.empty()) return false;
		if (g.sys >= 0) m = fe_mgl(g, core_path(g, file));
	}
	if (fe_favorite_set(getRootDir(), g, m, on)) return true;
	tell("This could not be saved on the card");
	return false;
}

static char typed(unsigned int key)
{
	static const char *rows[] = { "1234567890", "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM" };
	static const unsigned int first[] = { KEY_1, KEY_Q, KEY_A, KEY_Z };
	for (int i = 0; i < 4; i++) if (key >= first[i] && key < first[i] + strlen(rows[i])) return rows[i][key - first[i]];
	return 0;
}

static bool is_ok(unsigned int key) { return key == KEY_ENTER || key == KEY_KPENTER || key == KEY_SPACE; }

// The keys of the search and of a new name. True: handled
static bool write_key(unsigned int key, bool back)
{
	const bool name = panel == NAME_PANEL;
	std::string &t = name ? new_name : query;
	const std::string was = t;
	const char c = typed(key);
	const bool space = key == KEY_SPACE, ok = is_ok(key) && !space; // a joypad has no space: it is typed
	if (c || space) { kb = -1; t += space ? ' ' : c; } // a real keyboard
	else if (key == KEY_BACKSPACE || (kb >= 0 && (key == KEY_F5 || (ok && kb == FE_KB_DEL)))) { if (!t.empty()) t.pop_back(); }
	else if (kb >= 0 && ok && kb < FE_KB_DEL) t += (char)(kb < 26 ? 'A' + kb : '0' + kb - 26);
	else if (ok && kb == FE_KB_SPACE) t += ' ';
	if (t == " " || t.size() > (name ? 20u : sizeof(cur.st.query) - 1)) t = was;
	if (t != was)
	{
		if (!name)
		{
			panel_at = 0;
			look_up();
			if (!found.size() && kb < 0) kb = 0;
		}
		fill_panel();
		return true;
	}
	if (c || space) { if (kb < 0 && !name && found.empty()) kb = 0; fill_panel(); return true; }
	if (name && (key == KEY_F6 || (ok && (kb < 0 || kb == FE_KB_OK))))
	{
		while (!t.empty() && t.back() == ' ') t.pop_back();
		if (t.empty() || !fe_collection_set(t, subject.path, true)) { fill_panel(); return true; }
		const std::string made = t;
		close_panel();
		for (size_t i = 0; i < collections.size(); i++) if (!strcasecmp(collections[i].name.c_str(), made.c_str())) panel_at = (int)i;
		fill_panel();
		return true;
	}
	if (key == KEY_F6 && search_in != ALL_SYSTEMS) // Start again: everywhere
	{
		search_in = ALL_SYSTEMS;
		panel_at = 0;
		look_up();
		fill_panel();
		return true;
	}
	if (key == KEY_F6) { kb = kb < 0 ? 0 : found.size() ? -1 : kb; fill_panel(); return true; }
	if (back && kb < 0 && !name) { kb = 0; fill_panel(); return true; }
	if (name && kb < 0 && !back) kb = 0;
	return false;
}

// Moves between the keys, or the rows of the filter
static void above_key(unsigned int key)
{
	const int n = (int)found.size();
	const auto to_list = [&] { if (n) { kb = -1; panel_at = 0; } };
	if (panel == FILTER_PANEL)
	{
		if (key == KEY_UP) kb = std::max(0, kb - 1);
		else if (key == KEY_DOWN) { if (kb < FE_FILTERS - 1) kb++; else to_list(); }
		else if (is_ok(key)) to_list();
		else if ((key == KEY_LEFT || key == KEY_RIGHT) && facts)
		{
			const std::vector<int> v = fe_filter_values(*facts, kb);
			int i = (int)(std::find(v.begin(), v.end(), filter.v[kb]) - v.begin());
			i = i >= (int)v.size() ? 0 : (i + (key == KEY_RIGHT ? 1 : (int)v.size() - 1)) % (int)v.size();
			filter.v[kb] = v[i];
			panel_at = 0;
			look_up();
		}
		else if (key == KEY_F5 || key == KEY_TAB)
		{
			if (key == KEY_TAB) filter = FeFilter();
			else filter.v[kb] = FeFilter().v[kb];
			panel_at = 0;
			look_up();
		}
		fill_panel();
		return;
	}
	const bool name = panel == NAME_PANEL;
	if (kb >= FE_KB_SPACE)
	{
		if (key == KEY_UP) kb = kb == FE_KB_SPACE ? 26 : FE_KB_DEL;
		else if (name && (key == KEY_LEFT || key == KEY_RIGHT)) kb = kb == FE_KB_SPACE ? FE_KB_OK : FE_KB_SPACE;
		else if (!name && key == KEY_DOWN) to_list();
		fill_panel();
		return;
	}
	int row = kb / FE_KB_COLS, col = kb % FE_KB_COLS;
	const int last = row == 2 ? 10 : FE_KB_COLS - 1;
	if (key == KEY_LEFT) col = col ? col - 1 : last;
	else if (key == KEY_RIGHT) col = col < last ? col + 1 : 0;
	else if (key == KEY_UP) { if (row) row--; }
	else if (key == KEY_DOWN)
	{
		if (row < 2) row++;
		else
		{
			kb = !name || col < 6 ? FE_KB_SPACE : FE_KB_OK;
			fill_panel();
			return;
		}
	}
	else return;
	kb = std::min(row * FE_KB_COLS + col, (int)FE_KB_DEL);
	fill_panel();
}

int fe_pdf = 0;
const char *fe_slow_pdf(int line) { return tr(line ? "Each page may take some seconds. PDFs in ordinary JPEG are quicker." : "This PDF uses JPEG 2000, a heavy format for the MiSTer."); }

// Held keys repeat in the lists: good for moving, not for what starts, saves or deletes something
int fe_once(unsigned int key)
{
	if (fe_state <= 0 || !cur.st.visible || !cur.st.is_list) return 0;
	const bool writing = (panel == SEARCH_PANEL || panel == NAME_PANEL) && kb >= 0; // Y takes letters away
	const bool setting = panel == OPTIONS_PANEL && (!set_in || (panel_at != SET_VOLUME && panel_at != SET_CORE_VOLUME && (panel_at < SET_BRIGHT || panel_at > SET_HUE)));
	const bool root = is_menu() && !panel && cur.st.home && !cur.st.path[0]; // the tabs turn once
	if (root && extra == FE_GUEST) return key == KEY_MINUS || key == KEY_EQUAL;
	if ((root || (is_menu() && !panel && cur.st.home && !cur.st.games) || (is_menu() && panel == OPTIONS_PANEL)) && (key == KEY_MINUS || key == KEY_EQUAL)) return 1;
	if (root && extra != FE_RANDOM && (key == KEY_LEFT || key == KEY_RIGHT)) return 1;
	if ((key == KEY_DOWN || key == KEY_UP) && !day_reading) // only a new press goes round: a short list would flicker
	{
		const bool down = key == KEY_DOWN;
		int at, n;
		if (panel == OPTIONS_PANEL)
		{
			if (!set_in) { at = set_group - FE_SET_BACK; n = FE_SETS - FE_SET_BACK; }
			else { at = panel_at - set_first[set_group]; n = set_first[set_group + 1] - set_first[set_group]; }
		}
		else if (panel)
		{
			if (kb >= 0) return 0;
			at = panel_at; n = (int)found.size();
			if (!down && (panel == SEARCH_PANEL || panel == FILTER_PANEL)) return 0; // to the letters above
		}
		else if (root)
		{
			const std::vector<int> l = tab_entries(tab_here());
			at = (int)(std::find(l.begin(), l.end(), place_here()) - l.begin()); n = (int)l.size();
		}
		else if (rail_on) return 0;
		else { at = flist_iSelectedEntry(); n = flist_nDirEntries(); }
		return down ? at >= n - 1 : at <= 0;
	}
	return is_ok(key) || key == KEY_TAB || (key == KEY_F5 && !writing) || (setting && (key == KEY_LEFT || key == KEY_RIGHT));
}

static void delete_shot()
{
	const std::string &file = shots[found[panel_at]].file;
	if (unlink(file.c_str()) && !access(file.c_str(), F_OK)) { tell("This could not be deleted"); return; }
	shots.erase(shots.begin() + found[panel_at]);
	look_up();
	if (found.empty()) full = false;
}

static int settings_key(unsigned int key)
{
	const bool was = restart_asked;
	int r = 4;
	if (mode_trying) // only these count: who sees nothing may press anything
	{
		if (is_ok(key)) mode_keep();
		else if (key == (KEY_BACK | UPSTROKE) || key == (KEY_ESC | UPSTROKE) || key == KEY_TAB || key == KEY_F12) mode_back();
		fill_panel();
		return 4;
	}
	if (key == KEY_F12) return close_panel(); // its release does nothing
	if (key == (KEY_BACK | UPSTROKE) || key == (KEY_ESC | UPSTROKE) || key == KEY_TAB)
	{
		restart_asked = false;
		if (!set_in) return close_panel();
		set_in = false; // one step
		fill_panel();
		return 4;
	}
	if (key & UPSTROKE) return 4;
	restart_asked = false;
	switch (key)
	{
	case KEY_F6: open_search(); return 4;
	case KEY_MINUS: case KEY_EQUAL:
		leave_panels();
		turn_tab(key == KEY_EQUAL ? 1 : -1);
		return 8;
	}
	if (!set_in)
	{
		const bool ok = is_ok(key);
		if (key == KEY_UP) set_group = set_group > FE_SET_BACK ? set_group - 1 : FE_SETS - 1;
		if (key == KEY_DOWN) set_group = set_group + 1 < FE_SETS ? set_group + 1 : FE_SET_BACK;
		if (ok && set_group == FE_SET_BACK) return close_panel();
		if ((ok || key == KEY_RIGHT) && set_group >= 0) { set_in = true; panel_at = set_first[set_group]; }
		fill_panel();
		return 4;
	}
	const int first = set_first[set_group], count = set_first[set_group + 1] - first;
	switch (key)
	{
	case KEY_UP: case KEY_DOWN:
		do panel_at = first + (panel_at - first + (key == KEY_UP ? count - 1 : 1)) % count; while (panel_at == SET_COLOURS);
		break;
	case KEY_LEFT: case KEY_RIGHT: change_setting(panel_at, key == KEY_RIGHT ? 1 : -1); break;
	default:
		if (!is_ok(key)) break;
		switch (panel_at)
		{
		case SET_VOLUME: set_volume(0); break;
		case SET_MODE:   mode_try(); break;
		case SET_BRIGHT: case SET_CONTRAST: case SET_SATURATION: case SET_HUE: case SET_NITS: change_ini(panel_at, 0); break;
		case SET_PAD:    r = 11; break;
		case SET_MOUSE:  r = 12; break;
		case SET_KEYS:   r = 13; break;
		case SET_FORGET: r = 14; break;
		case SET_INI:    if (ini_at != altcfg()) user_io_set_ini(ini_at); break;
		case SET_CORE_VOLUME: case SET_SPACE: case SET_INFO: break;
		case SET_STORAGE: if (getStorage(1) || isUSBMounted()) setStorage(!getStorage(1)); break;
		case SET_RESTART:
			if (was) restart();
			restart_asked = true;
			break;
		default: change_setting(panel_at, 1); break;
		}
	}
	settings_at = panel_at;
	if (r != 4) { set_back = true; leave_panels(); return r; }
	fill_panel();
	return r;
}

// The resolution that nobody has confirmed goes back, and the MiSTer.ini is written
static void settings_poll()
{
	static unsigned long second = 0;
	if (mode_trying && (CheckTimer(mode_until) || panel != OPTIONS_PANEL || !cur.st.visible)) { mode_back(); if (panel == OPTIONS_PANEL) fill_settings(); }
	else if (mode_trying && (!second || CheckTimer(second))) { second = GetTimer(500); fill_settings(); }
	if (ini_timer && !mode_trying && (CheckTimer(ini_timer) || panel != OPTIONS_PANEL || !set_in))
	{
		ini_timer = 0;
		std::thread([] { to_core0(); fe_settings_flush(); }).detach();
	}
	if (ini_kept.exchange(false) && !ini_timer) { mode_kept = false; ini_touched.clear(); }
	if (ini_lost.exchange(false)) { tell("The MiSTer.ini could not be changed"); ini_undo(); if (panel == OPTIONS_PANEL) fill_settings(); }
}

int fe_stays() { return fe_state > 0 && is_menu() && (panel || !hides() || (cur.st.extra == FE_GUEST && !cur.st.path[0])); }

// Keys taken here are not for the menu any more. list: one of its lists is open
int fe_menu_button(uint32_t *key, unsigned char *menu, bool list)
{
	static bool hidden = false, down = false;
	static uint32_t release = 0; // of the key that hid or showed it
	const uint32_t c = *key;
	bool button = *menu;
	if (c == KEY_F12)
	{
		if (down) { *key = 0; return 0; } // it repeats while it is held
		down = button = true;
	}
	else if (c == (KEY_F12 | UPSTROKE))
	{
		if (!down) button = true; // the button of the board has no press
		down = false;
	}
	if (c && c == release) { release = 0; *key = 0; return 0; }
	const uint32_t next = c && !(c & UPSTROKE) ? c | UPSTROKE : 0;
	if (hidden)
	{
		if ((c == KEY_LEFT || c == KEY_RIGHT) && list && turn_wallpaper(c == KEY_RIGHT ? 1 : -1))
		{
			release = next;
			*menu = false;
			*key = 0;
			return 0;
		}
		const bool show = button || next || !list;
		if (show) { hidden = false; release = next; near_walls(false); }
		*menu = false;
		*key = 0;
		return show;
	}
	if (!button || !list || fe_state <= 0 || !cur.st.visible) return 0; // idle: it only wakes
	if (mode_trying || (mode_calm && !CheckTimer(mode_calm))) // who sees nothing presses it: the resolution goes back, and the menu stays
	{
		if (mode_trying) { mode_back(); if (panel == OPTIONS_PANEL) fill_panel(); }
		release = next;
		*menu = false;
		*key = 0;
		return 0;
	}
	if (panel) // only the main menu itself hides, to show the wallpaper: a page of ours just closes
	{
		*key = KEY_F12; // the button of the board comes as a release
		*menu = false;
		release = next;
		return 0;
	}
	hidden = true;
	near_walls(true);
	release = next;
	restart_asked = false;
	*menu = false;
	*key = 0;
	return -1;
}

int fe_settings()
{
	if (fe_state <= 0 || !is_menu()) return 0;
	leave_panels();
	if (came_from) { extra = came_from; came_from = 0; return 1; }
	open_settings = true; // once the list of cores is there
	return 1;
}

static int panel_key(unsigned int key)
{
	if (!key) return 4;
	if (panel == OPTIONS_PANEL) return settings_key(key);
	if ((key & ~UPSTROKE) == KEY_F12) { leave_panels(); return 0; } // the menu button closes everything
	const int n = (int)found.size();
	const bool on_game = of_games(panel) && kb < 0 && n;
	const bool x_here = on_game || (panel == LISTS_PANEL && panel_at) || (panel == SHOTS_PANEL && n) || (panel == FILTER_PANEL && kb >= 0);
	const bool back = key == (KEY_BACK | UPSTROKE) || key == (KEY_ESC | UPSTROKE) || (key == KEY_TAB && !x_here);
	if ((key & UPSTROKE) && !back) return 4;
	const bool ok = is_ok(key);

	if (panel == SHOTS_PANEL && back && !doomed.empty()) { doomed.clear(); fill_panel(); return 4; }
	if (full && (back || ok)) { full = false; fill_panel(); return 4; }
	if ((panel == SEARCH_PANEL || panel == NAME_PANEL) && write_key(key, back)) return 4;
	if (panel == FILTER_PANEL && back && kb < 0) { kb = 0; fill_panel(); return 4; }
	if (panel == GAME_PANEL && !(key == KEY_TAB))
	{
		const int r = text_key(key, key == KEY_UP, key == KEY_DOWN);
		if (r >= 0) { fill_panel(); return r; }
	}
	if (back) return close_panel();
	if (key == KEY_F6 && panel != SEARCH_PANEL && panel != COLLECT_PANEL && panel != GAME_PANEL) { open_search(); return 4; }
	if (key == KEY_BACK || key == KEY_ESC) return 4; // its release counts
	if (key == KEY_TAB && panel == SHOTS_PANEL)
	{
		const std::string file = shots[found[panel_at]].file;
		if (doomed == file) { doomed.clear(); delete_shot(); }
		else doomed = file;
		fill_panel();
		return 4;
	}
	if (key == KEY_TAB && !(panel == FILTER_PANEL && kb >= 0))
	{
		if (on_game) { subject = lib->games[found[panel_at]]; open_panel(GAME_PANEL); return 4; }
		const std::string name = collections[found[panel_at] - 1].name; // LISTS_PANEL
		if (doomed == name) { fe_collection_delete(name); doomed.clear(); look_up(); }
		else doomed = name;
		fill_panel();
		return 4;
	}
	doomed.clear();
	if (kb >= 0) { above_key(key); return 4; }
	if (!n) return 4;

	const int page = std::max(1, OsdGetSize() - (panel == SEARCH_PANEL ? 8 : panel == FILTER_PANEL ? 7 : 0));
	const bool above = panel == SEARCH_PANEL || panel == FILTER_PANEL;
	switch (key)
	{
	case KEY_UP:
		if (panel_at) panel_at--;
		else if (above) kb = panel == SEARCH_PANEL ? 26 : FE_FILTERS - 1;
		else panel_at = n - 1;
		break;
	case KEY_DOWN: panel_at = panel_at + 1 < n ? panel_at + 1 : 0; break;
	case KEY_LEFT: case KEY_RIGHT:
		if (full) { panel_at = (panel_at + (key == KEY_RIGHT ? 1 : n - 1)) % n; break; }
		panel_at = key == KEY_LEFT ? std::max(0, panel_at - page) : std::min(n - 1, panel_at + page);
		break;
	case KEY_PAGEUP: case KEY_MINUS: panel_at = std::max(0, panel_at - page); break;
	case KEY_PAGEDOWN: case KEY_EQUAL: panel_at = std::min(n - 1, panel_at + page); break;
	case KEY_F5: if (on_game) flip_favorite(lib->games[found[panel_at]]); break;
	default:
		if (!ok) return 4;
		if (on_game) { start_game(lib->games[found[panel_at]]); return 4; }
		switch (panel)
		{
		case SHOTS_PANEL: full = true; break;
		case LISTS_PANEL:
			list_name = found[panel_at] ? collections[found[panel_at] - 1].name : "";
			open_panel(GAMES_PANEL);
			return 4;
		case GAME_PANEL:
			if (found[panel_at] == GAME_COLLECTIONS) { open_panel(COLLECT_PANEL); return 4; }
			if (found[panel_at] == GAME_FAVORITE) { flip_favorite(subject); break; }
			manual_file = manual_of(subject);
			if (manual_file.empty()) { look_up(); break; } // taken away meanwhile
			return 19;
		case COLLECT_PANEL:
			if (found[panel_at] == (int)collections.size()) { open_panel(NAME_PANEL); return 4; }
			{
				const std::string name = collections[found[panel_at]].name;
				fe_collection_set(name, subject.path, !fe_collection_has(name, subject.path));
				look_up();
			}
			break;
		case SYSTEMS_PANEL:
		{
			const int choice = found[panel_at];
			leave_panels();
			if (choice == NO_GAME) return 10;
			folder = fe_home_best(getRootDir(), choice);
			return 7;
		}
		}
	}
	fill_panel();
	return 4;
}

const char *fe_folder() { return folder.c_str(); }

// The game under the cursor of the file browser
static bool game_here(FeGame &g)
{
	if (!cur.st.games || panel || !flist_nDirEntries()) return false;
	const direntext_t *d = flist_SelectedItem();
	if (!strcmp(d->de.d_name, "..")) return false;
	if (const FeGame *f = favorite_at(d)) { g = *f; return true; }
	std::string path = std::string(flist_Path()) + "/" + d->de.d_name;
	if (is_mra(d) && inside(path.c_str(), "_Favorites") && fe_game_from(getRootDir(), std::string("_Arcade/") + d->de.d_name, g)) return true;
	if (fe_game_from(getRootDir(), path, g))
	{
		if (choosing() && foreign) g.rbf = fe_core_memo(getRootDir(), g, core.rbf);
		return true;
	}
	if (!is_mra(d)) return false;
	g.path = path; // a favorite taken away a moment ago
	g.name = g.base = std::string(d->de.d_name, strlen(d->de.d_name) - 4);
	g.sys = -1;
	return true;
}

static void library_poll()
{
	static std::shared_ptr<const FeLibrary> seen;
	static unsigned long timer = 0;
	static unsigned known = 0;
	if (known != counted) { known = counted; show_numbers(); }
	auto l = fe_library();
	if (l == seen)
	{
		// what changes while the player looks at it
		if ((panel != OPTIONS_PANEL && !(panel == FILTER_PANEL && !facts)) || !CheckTimer(timer)) return;
		timer = GetTimer(500);
		look_up();
		fill_panel();
		return;
	}
	seen = l;
	if (panel) { look_up(); fill_panel(); }
	else if (cur.st.is_list && cur.st.home && !cur.st.path[0] && extra >= 0)
	{
		if (has_last) for (auto &g : l->games) if (g.path == last_game.path) last_game.name = g.name;
		set_card();
	}
	else if (cur.st.is_list && cur.st.home && cur.st.path[0] && !foreign && !cur.st.tool) fe_dirlist(SCANO_CORES, "", 0); // how many games each core has
}

static void fill_rail();
static bool list_discs = false; // the list that is open may have folders which are games

// Folders that turned out to be none
static void disc_poll()
{
	if (!disc_new.exchange(false) || panel || !list_discs || !cur.st.is_list) return;
	FeState &s = cur.st;
	for (int i = 0; i < s.count && s.first + i < flist_nDirEntries(); i++)
	{
		FeEntry &e = s.entry[i];
		if (e.is_dir && !e.up && e.game && !(flist_DirItem(s.first + i)->flags & DT_EXT_ZIP) && !disc_folder(std::string(s.path) + "/" + flist_DirItem(s.first + i)->de.d_name)) { e.game = 0; touched = true; }
	}
}

static void day_poll()
{
	if (!is_menu() || !has_day() || !fe_day_poll(getRootDir(), FE_INFO, options.covers != FE_GET_NOTHING)) return;
	day_game = fe_day();
	day_reading = false;
	day_from = 0;
	FeState &s = cur.st;
	const bool root = !panel && s.is_list && s.home && !s.path[0];
	if (day_game.state == FE_DAY_NONE)
	{
		day_there = 0;
		s.has_day = 0;
		if (extra == FE_DAY)
		{
			extra = -1;
			if (root) { const std::vector<int> l = tab_entries(FE_TAB_SYSTEMS); go_to(l.empty() ? -1 - FE_SEARCH : l[0]); fe_dirlist(SCANO_CORES, "", 0); }
		}
		touched = true;
	}
	else if (root && extra == FE_DAY) set_card();
}

static void news_poll()
{
	static bool waiting = false;
	if (!is_menu()) return;
	if (options.news && fe_news_poll(FE_VERSION)) waiting = true;
	static bool was = true;
	if (options.news != was) { was = options.news; waiting = true; }
	if (!waiting) return;
	const FeNews now = options.news ? fe_news() : FeNews();
	// no entry comes in under the cursor: the player is told when out of this tab
	if (now.version.empty() == has_news() && cur.st.visible && tab_here() == FE_TAB_MISTER && !(panel == OPTIONS_PANEL && has_news())) return;
	waiting = false;
	news = now;
	if (extra == FE_NEWS && !has_news()) extra = FE_NEWS + 1;
	fill_news();
	if (cur.st.home && !panel) cur.st.extra = extra;
	touched = true;
}

void fe_dirlist(int options, const char *ext, int row)
{
	FeState &s = cur.st;
	if (open_settings && is_menu() && (options & SCANO_CORES))
	{
		open_settings = false;
		open_panel(OPTIONS_PANEL);
		return;
	}
	if (panel) { fill_panel(); return; }
	s.search = s.page = s.shots = s.full = s.asking = 0;
	memset(s.hint, 0, sizeof(s.hint)); // of a panel that was open before
	s.lead = flist_nDirEntries() && !strcmp(flist_DirItem(0)->de.d_name, "..") ? 1 : 0;
	if (s.lead && flist_nDirEntries() > 1 && !strcmp(flist_DirItem(1)->de.d_name, FE_NO_GAME)) s.lead = 2;
	s.message[0] = 0;
	const bool cores = options & SCANO_CORES, console = choosing() && foreign, roms = !cores && (!is_menu() || console), inside_game = cores && !is_menu();
	s.games = 0;
	if (roms) s.games = !(options & (SCANO_TXT | SCANO_SAVES)) && strcasecmp(ext, "PAL"); // not settings, documents, saves
	else for (int i = 0; i < flist_nDirEntries() && !s.games; i++) s.games = is_mra(flist_DirItem(i)) || favorite_at(flist_DirItem(i));
	if (inside_game) s.games = 1;
	if (s.games && is_menu()) setstr(s.hint, tr("Start: search"), sizeof(s.hint));
	s.is_list = 1;
	s.tool = !is_menu() || cores || console ? 0 : !strncasecmp(ext, "PDF", 3) ? FE_DOCS : !strcasecmp(ext, "SH") ? FE_SCRIPTS : 0;
	s.home = (cores || console || s.tool) && is_menu();
	s.total = flist_nDirEntries();
	s.selected = s.total ? flist_iSelectedEntry() : 0;
	s.first = std::max(0, std::min(s.selected - FE_ENTRIES / 2, s.total - FE_ENTRIES));
	s.count = std::min(FE_ENTRIES, s.total - s.first);
	setstr(s.path, flist_Path(), sizeof(s.path));
	memset(s.entry, 0, sizeof(s.entry));
	const bool discs = list_discs = roms && s.games && has_disc(ext);
	if (inside_game)
	{
		const char *n = strrchr(s.path, '/');
		n = n ? n + 1 : s.path;
		setstr(s.place, n + (n[0] == '_'), sizeof(s.place));
	}
	else if (!roms || foreign || inside(s.path, origin)) setstr(s.place, foreign ? foreign->folder : "", sizeof(s.place));
	else
	{
		const char *n = strrchr(s.path, '/');
		setstr(s.place, n ? n + 1 : s.path[0] ? s.path : "MiSTer", sizeof(s.place));
	}
	for (int i = 0; i < s.count; i++)
	{
		direntext_t *d = flist_DirItem(s.first + i);
		FeEntry &e = s.entry[i];
		e.is_dir = d->de.d_type == DT_DIR;
		e.up = e.is_dir && !strcmp(d->altname, "..");
		const FeGame *fav = cores && s.games ? favorite_at(d) : nullptr;
		e.game = s.games && !e.up && (roms ? (!e.is_dir || (d->flags & DT_EXT_ZIP)) : is_mra(d) || fav);
		if (is_mra(d)) setstr(e.file, d->de.d_name, sizeof(e.file));
		if (console && !strcmp(d->de.d_name, FE_NO_GAME))
		{
			setstr(e.name, d->altname, sizeof(e.name));
			snprintf(e.key, sizeof(e.key), "!%s", foreign->folder);
			e.game = 0;
			continue;
		}
		if (discs && e.is_dir && !e.up && abs(s.first + i - s.selected) <= 16) e.game = disc_folder(std::string(s.path) + "/" + d->de.d_name);
		setstr(e.name, d->altname + ((e.is_dir && cores && d->altname[0] == '_') ? 1 : 0), sizeof(e.name));
		const char *dot = strrchr(e.name, '.');
		size_t len = dot ? strlen(dot) : 0;
		const char *kind = strrchr(d->de.d_name, '.'); // "After Burner (Ver 1.0)" has lost its own already
		const bool there = !is_mra(d) || (kind && dot && !strcasecmp(kind, dot));
		if (!e.is_dir && there && len >= 2 && len <= 5 && dot != e.name && !strchr(dot, ' ')) memset(e.name + strlen(e.name) - len, 0, len);
		if (s.tool == FE_DOCS && !e.is_dir && len >= 2 && len <= 5)
		{
			setstr(e.tag, d->altname + strlen(d->altname) - len + 1, sizeof(e.tag));
			for (char *t = e.tag; *t; t++) *t = toupper((unsigned char)*t);
			continue;
		}
		const char *c = d->datecode;
		if (!e.is_dir && !cfg.rbf_hide_datecode && strlen(c) >= 6) snprintf(e.tag, sizeof(e.tag), "%.2s.%.2s.%.2s", c, c + 2, c + 4);
		if (cores && s.path[0] && !e.is_dir && !fav && !is_mra(d) && fe_library())
		{
			int n = 0;
			for (int y : fe_core_games(getRootDir(), core_at(std::string(s.path) + "/" + d->de.d_name))) n += fe_library()->count[y];
			const std::string date = e.tag;
			e.count = n;
			if (n && (cfg.rbf_hide_datecode || inside_game)) // the list is narrow during a game
				 snprintf(e.tag, sizeof(e.tag), "%d", n);
			else if (n) snprintf(e.tag, sizeof(e.tag), "%d  %-8s", n, date.c_str());
		}
		if (fav)
		{
			setstr(e.key, art_key(*fav).c_str(), sizeof(e.key));
			setstr(e.tag, fe_sys_folder(fav->sys), sizeof(e.tag));
		}
		if (s.games && !e.up) e.fav = fe_is_favorite(getRootDir(), fav ? fav->path : std::string(s.path) + "/" + d->de.d_name);
	}
	if (s.home && !s.path[0])
	{
		s.root_count = 0;
		memset(s.root, 0, sizeof(s.root));
		for (int i = 0; i < s.total && i < FE_ROOT; i++)
		{
			const char *n = flist_DirItem(i)->altname;
			setstr(s.root[s.root_count++], n + (n[0] == '_'), sizeof(s.root[0]));
		}
		if (!in_root)
		{
			in_root = true;
			count_folders();
			s.extra_num[FE_LISTS] = (int)fe_collections().size();
		}
		show_numbers();
		static bool first = true;
		if (first)
		{
			first = false;
			has_last = fe_game_from(getRootDir(), fe_last_load(), last_game);
			last_game.rbf = fe_last_core();
			const std::vector<int> systems = tab_entries(FE_TAB_SYSTEMS);
			if (systems.empty()) extra = FE_SEARCH;
			else go_to(systems[0]);
			s.selected = flist_iSelectedEntry();
			std::string place;
			if (FILE *f = fopen(FE_PLACE_BACK, "r")) { char b[256]; if (fgets(b, sizeof(b), f)) place = b; fclose(f); }
			fe_forget_place();
			for (int t = 0; t < FE_TABS; t++) for (int i : tab_entries(t)) if (place_name(i) == place) { go_to(i); s.selected = flist_iSelectedEntry(); }
		}
		if (turning)
		{
			for (int t = 0; t < FE_TABS; t++) for (int i : tab_entries(t)) if (place_name(i) == turn_from) go_to(i);
			turn_tab(turning);
			turning = 0;
			s.selected = flist_iSelectedEntry();
		}
		set_card();
	}
	else
	{
		extra = -1;
		in_root = false;
		if (s.home && !s.root_count) scan_root(s); // opened in a subfolder
	}
	s.extra = extra;
	fill_rail();
	setstr(cur.file, s.total ? flist_SelectedItem()->de.d_name : "", sizeof(cur.file));

	preview_kind = in_dir(s.path, COEFF_DIR) ? 0 : in_dir(s.path, GAMMA_DIR) ? 1 : in_dir(s.path, SMASK_DIR) ? 2 : -1;
	preview_type = 0;
	if (!is_menu() && in_dir(s.path, PRESET_DIR)) preview_kind = 3;
	if (preview_kind == 0)
	{
		if (row >= 2 && row <= 8 && !(row & 1)) preview_type = row / 2 - 1; // rows of Video Processing
		else preview_kind = -1;
	}
	preview_want.clear();
	if (preview_kind >= 0 && s.total && flist_SelectedItem()->de.d_type != DT_DIR)
	{
		const char *sub = strchr(s.path, '/');
		preview_want = (preview_kind == 3 ? std::string(s.path) + "/" : sub ? std::string(sub + 1) + "/" : "") + cur.file;
	}
	preview_timer = GetTimer(FE_PREVIEW_MS);
	touched = true;
}

// Letter an entry is found under; folders come first and count on their own
static int letter_of(int item)
{
	const direntext_t *d = flist_DirItem(item);
	const unsigned char *n = (const unsigned char*)d->altname;
	if (n[0] == '_' && n[1]) n++;
	if (!strcmp(d->de.d_name, FE_NO_GAME)) return '#'; // with ".."
	return (isalpha(n[0]) ? toupper(n[0]) : '#') + (flist_is_folder(d) ? 0 : 256);
}

int fe_slot(const char *entry, const char *path)
{
	const char *dot = strrchr(path, '.');
	if (!entry || (*entry != 'F' && *entry != 'S') || !dot || !dot[1] || strlen(dot + 1) > 3) return 0;
	if (*entry == 'S' && strcasecmp(dot, ".cue") && strcasecmp(dot, ".chd")) return 0; // the disks of a computer: not into another drive
	entry++;
	if (*entry == 'S') entry++;
	if (*entry == 'C') entry++;
	if (*entry >= '0' && *entry <= '9') entry++;
	if (*entry++ != ',') return 0;

	char x[4];
	snprintf(x, sizeof(x), "%-3s", dot + 1);
	const size_t len = strcspn(entry, ",;");
	for (size_t i = 0; i < len; i += 3) // three letters each, the last may be shorter
	{
		int same = 0;
		for (; same < 3; same++)
		{
			const char c = i + same < len ? entry[i + same] : ' ';
			if (c != '?' && toupper((unsigned char)c) != toupper((unsigned char)x[same])) break;
		}
		if (same == 3) return 1;
	}
	return 0;
}

static int rail_of(int item) { const int c = letter_of(item) & 255; return c == '#' ? 0 : c - 'A' + 1; }

// The letters beside the list that is shown
static void fill_rail()
{
	FeState &s = cur.st;
	static std::string known;
	static int known_total = 0;
	if (known != s.path || known_total != s.total || !s.games) rail_on = false;
	const bool same = s.games && s.rail && known == s.path && known_total == s.total;
	known = s.path;
	known_total = s.total;
	if (!same)
	{
		s.rail = 0;
		memset(s.rail_has, 0, sizeof(s.rail_has));
		int kinds = 0;
		if (s.games && s.total - s.lead >= 8) for (int i = s.lead; i < s.total; i++) { char &h = s.rail_has[rail_of(i)]; kinds += !h; h = 1; }
		if (kinds < 2) return; // nowhere to jump to
	}
	s.rail = rail_on ? 2 : 1;
	s.rail_at = s.selected >= s.lead ? rail_of(s.selected) : -1;
}

// Keys while the cursor is in the letters. Below zero: not for them
static int rail_key(unsigned int key, bool up, bool down, bool select)
{
	FeState &s = cur.st;
	if (up || down)
	{
		int l = s.rail_at < 0 ? (down ? -1 : 0) : s.rail_at;
		for (int i = 0; i < FE_LETTERS; i++) { l = (l + (down ? 1 : FE_LETTERS - 1)) % FE_LETTERS; if (s.rail_has[l]) break; }
		// Folders come first in the list, with an alphabet of their own: the games are where most of the entries are
		const int n = flist_nDirEntries();
		int files = 0, to = -1;
		for (int i = s.lead; i < n; i++) files += (letter_of(i) & 256) ? 1 : -1;
		for (int i = s.lead; i < n; i++) if (rail_of(i) == l)
		{
			if (((letter_of(i) & 256) != 0) == (files >= 0)) { to = i; break; }
			if (to < 0) to = i;
		}
		if (to >= 0) flist_select(to);
		return 8;
	}
	const bool back = key == KEY_BACK || key == KEY_ESC;
	if (key == KEY_LEFT || key == KEY_RIGHT) return -1; // fe_letter()
	if ((key & UPSTROKE) && key != (KEY_BACK | UPSTROKE) && key != (KEY_ESC | UPSTROKE)) return -1;
	if (back) return 4; // its release counts
	rail_on = false;
	return select || (key & UPSTROKE) ? 8 : -1;
}

int fe_letter(unsigned int key, int hold)
{
	if (!key || (key & UPSTROKE) || fe_state <= 0 || !cur.st.visible || !cur.st.is_list || !cur.st.games) return 0;
	if ((key != KEY_LEFT && key != KEY_RIGHT) || hold <= 1)
	{
		if (rail_on && (key == KEY_LEFT || key == KEY_RIGHT)) { rail_on = false; cur.st.rail = 1; touched = true; } // a tap: a page, as ever
		return 0;
	}
	const int n = flist_nDirEntries();
	if (!n) return 0;
	if (!CheckTimer(letter_timer)) return 2;
	letter_timer = GetTimer(FE_LETTER_MS);

	const int from = flist_iSelectedEntry(), was = letter_of(from);
	int to = from;
	if (key == KEY_RIGHT)
	{
		while (to < n && letter_of(to) == was) to++;
		if (to == n) to = from; // the last letter
	}
	else
	{
		while (to > 0 && letter_of(to) == was) to--;
		const int l = letter_of(to);
		while (to > 0 && letter_of(to - 1) == l) to--;
	}
	flist_select(to);
	rail_on = cur.st.rail != 0; // it stays there when the button is let go
	return 1;
}

int fe_home(unsigned int key, bool up, bool down, bool select)
{
	FeState &s = cur.st;
	if (fe_state <= 0 || !s.is_list || (!is_menu() && !s.visible)) { leave_panels(); return 0; }
	if (panel) return panel_key(key);
	if (key && rail_on && s.rail) { const int r = rail_key(key, up, down, select); if (r >= 0) return r; }
	const bool root = s.home && !s.path[0];
	static bool fresh = true; // since the power came on or a game was left
	if (fresh && root)
	{
		fresh = false;
		if (options.last_list && extra != FE_GUEST && open_last()) return 7;
	}
	if (root && extra == FE_GUEST && guest_script) { came_from = FE_GUEST; return 20; }
	if (!key) return 0;
	if (root && extra == FE_GUEST)
	{
		if (key == KEY_MINUS || key == KEY_EQUAL) return turn_tab(key == KEY_EQUAL ? 1 : -1);
		if (!(key & UPSTROKE)) guest_say('K', key & 0x3FF, get_key_mod() & (LSHIFT | RSHIFT));
		return 4;
	}
	if (key == KEY_F6 && (s.home || s.games)) { open_search(s.games ? system_here() : ALL_SYSTEMS); return 4; }
	if (key == KEY_F5 && !root)
	{
		FeGame g;
		return game_here(g) && flip_favorite(g) ? 8 : 4;
	}
	if (key == KEY_TAB && !(root && extra == FE_DAY && s.day.text[0]))
	{
		if (!root && game_here(subject)) { open_panel(GAME_PANEL); return 4; }
		if (root && s.card.key[0]) { subject = card_game(); open_panel(GAME_PANEL); return 4; }
	}
	if (choosing() && foreign && (key == (KEY_BACK | UPSTROKE) || key == (KEY_ESC | UPSTROKE))) return 9;
	if (fe_turn(key)) return 18;
	if (s.tool)
	{
		// its own folder is the top: one step more is the main menu
		const char *n = strrchr(s.path, '/');
		const bool top = !strcasecmp(n ? n + 1 : s.path, s.tool == FE_DOCS ? "docs" : "Scripts");
		const bool above = flist_nDirEntries() && !strcmp(flist_SelectedItem()->de.d_name, "..");
		const bool back = key == (KEY_BACK | UPSTROKE) || key == (KEY_ESC | UPSTROKE);
		if (back || (above && (select || key == KEY_TAB)))
		{
			if (!top) return 9;
			came_from = s.tool;
			return 17;
		}
		return 0;
	}
	if (select && flist_nDirEntries() && (s.home || cores_open) && !foreign)
	{
		const direntext_t *d = flist_SelectedItem();
		const char *x = strrchr(d->de.d_name, '.');
		if (d->de.d_type != DT_DIR && x && (!strcasecmp(x, ".mra") || !strcasecmp(x, ".mgl")) && !(root && extra >= 0) && !core_there(std::string(flist_Path()) + "/" + d->de.d_name)) return 4;
	}
	if (select && choosing() && flist_nDirEntries())
	{
		const direntext_t *d = flist_SelectedItem();
		if (foreign && !strcmp(d->de.d_name, FE_NO_GAME)) { plain = true; return 10; }
		if ((s.home || cores_open) && !root && !foreign && d->de.d_type != DT_DIR && !is_mra(d) && !favorite_at(d))
		{
			// a core with games on the card shows them first
			const FeCore &c = core_at(std::string(flist_Path()) + "/" + d->de.d_name);
			const std::vector<int> y = fe_core_games(getRootDir(), c);
			if (y.empty()) return 0;
			core = c;
			if (y.size() > 1) { open_systems(y[0]); return 4; }
			folder = fe_home_best(getRootDir(), y[0]);
			return 7;
		}
	}
	if (root) { const int r = day_key(key, up, down); if (r >= 0) return r; }
	// one step back, with the cursor on the folder; the stock menu opens the settings here
	if (is_menu() && s.home && (key == (KEY_BACK | UPSTROKE) || key == (KEY_ESC | UPSTROKE))) return root ? 4 : 9;
	if (!root) return 0;

	came_from = 0;
	// L and R turn the tabs, and so do left and right where they do nothing else
	if (key == KEY_MINUS || key == KEY_EQUAL) return turn_tab(key == KEY_EQUAL ? 1 : -1);
	if (extra == FE_RESTART && !(key & UPSTROKE) && !up && !down)
	{
		// A twice; anything else in between is a no
		if (select && restart_asked) restart();
		restart_asked = select && !restart_asked;
		if (key == KEY_LEFT || key == KEY_RIGHT) cold = !cold;
		set_card();
		if (select || key == KEY_LEFT || key == KEY_RIGHT) return 4;
	}
	if ((key == KEY_LEFT || key == KEY_RIGHT) && extra != FE_RANDOM && !(extra == FE_SETTINGS && key == KEY_RIGHT)) return turn_tab(key == KEY_RIGHT ? 1 : -1);
	if (key == KEY_HOME || key == KEY_END || key == KEY_PAGEUP || key == KEY_PAGEDOWN) return 4;
	if (select && extra < 0) return 0;
	if (select || (extra == FE_SETTINGS && key == KEY_RIGHT))
	{
		switch (extra)
		{
		case FE_DAY: if (day_game.state == FE_DAY_READY) start_game(day_game.game); return 4;
		case FE_CONTINUE: start_game(last_game); return 4;
		case FE_RANDOM: if (has_drawn) start_game(drawn); return 4;
		case FE_SEARCH: open_search(); return 4;
		case FE_FILTER: open_panel(FILTER_PANEL); return 4;
		case FE_LISTS: open_panel(LISTS_PANEL); return 4;
		case FE_SHOTS: open_panel(SHOTS_PANEL); return 4;
		case FE_SETTINGS: open_panel(OPTIONS_PANEL); return 4;
		case FE_RECENT: return 1;
		case FE_NEWS:
			if (access(getFullPath(fe_updater()), R_OK)) { tell("The installer was not found in the folder Scripts"); return 4; }
			came_from = FE_NEWS;
			return 20;
		case FE_DOCS: came_from = FE_DOCS; return 16;
		default: came_from = FE_SCRIPTS; return 2;
		}
	}
	if (up || down)
	{
		const std::vector<int> l = tab_entries(tab_here());
		const int n = (int)l.size();
		if (!n) return 4;
		const int i = (int)(std::find(l.begin(), l.end(), place_here()) - l.begin());
		return go_to(l[(i + (down ? 1 : n - 1)) % n]);
	}
	if ((key & UPSTROKE) || extra < 0) return 0;
	if (extra == FE_RANDOM && (key == KEY_LEFT || key == KEY_RIGHT)) { draw_game(); set_card(); return 4; }
	if (key == KEY_F5)
	{
		if (s.card.key[0]) { flip_favorite(card_game()); set_card(); }
		return 4;
	}
	if (key == KEY_BACK || key == KEY_ESC || key == KEY_TAB) return 4; // the release of the first two counts
	if (typed(key)) { extra = -1; set_card(); } // to the folder with this letter
	return 0;
}

int fe_menu_bg(int n, int idle)
{
	if (!fe_active()) return 0;
	if (n >= 0) { cur.st.idle = idle; cur.st.wallpaper = n; wallpaper_known = true; }
	touched = true;
	return 1;
}

void fe_page_lost() { if (fe_state > 0 && !terminal) force_repaint(); }

int fe_fb_565(int page) { return fe_state > 0 && page == FE_PAGE; }

int fe_fb_request(int enable, int page)
{
	if (bypass || fe_state <= 0) return 0;
	if (enable)
	{
		if (!page)
		{
			terminal = true;
			guest_stop();
			shown = false;
		}
		return 0;
	}
	if (terminal)
	{
		if (is_menu()) // black until it is drawn, not what the console has left there
		{
			bool fast;
			if (void *page = video_fe_page(cur.w, cur.h, &fast)) memset(page, 0, std::min((size_t)cur.w * cur.h, (size_t)video_get_fb_size()) * 2);
		}
		terminal = false;
		touched = true;
		force_repaint();
		if (!is_menu()) return 0;
		fb_enable(1, FE_PAGE);
		shown = true;
		return 1;
	}
	return shown; // stock code closes the console this way; the overlay is not a console
}

// The address comes and goes with the network: looked up every few seconds
static void find_ip()
{
	static unsigned long timer = 0;
	if (timer && !CheckTimer(timer)) return;
	timer = GetTimer(3000);
	if (cur.st.no_ip) return;
	char ip[sizeof(cur.st.ip)] = "";
#ifdef __linux__
	struct ifaddrs *all;
	if (getifaddrs(&all)) return;
	for (struct ifaddrs *i = all; i; i = i->ifa_next)
	{
		if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET) continue;
		const bool cable = !strcmp(i->ifa_name, "eth0");
		if (!cable && (ip[0] || strncmp(i->ifa_name, "wlan", 4))) continue;
		const struct in_addr &a = ((struct sockaddr_in*)i->ifa_addr)->sin_addr;
		if ((ntohl(a.s_addr) >> 16) == 0xA9FE) continue; // 169.254.x.x: no answer from the router
		inet_ntop(AF_INET, &a, ip, sizeof(ip));
	}
	freeifaddrs(all);
#endif
	if (strcmp(ip, cur.st.ip))
	{
		memset(cur.st.ip, 0, sizeof(cur.st.ip));
		strcpy(cur.st.ip, ip);
		touched = true;
	}
}

static unsigned long open_from = 0, open_took = 0; // how long our first picture took, ms

// For tools/fe_log.sh: what was on screen when the machine froze
static void note_state()
{
#ifdef __linux__
	static std::string was;
	const FeState &s = cur.st;
	const std::string now = "menu " + std::to_string(s.visible) + " idle " + std::to_string(s.idle) + " ours " + std::to_string(want_ours()) + " shown " + std::to_string(shown) + " live " + std::to_string(live) + " terminal " + std::to_string(terminal) + " list " + std::to_string(s.is_list) + " item " + std::to_string(s.selected) + "/" + std::to_string(s.total) + " " + s.path + " > " + cur.file + " opened in " + std::to_string(open_took) + " ms page " + std::to_string(video_get_fb_width()) + "x" + std::to_string(video_get_fb_height()) + (small_shown && shown ? " live " + std::to_string(small_fps) + " fps " + std::to_string(small_ms / 10) + "." + std::to_string(small_ms % 10) + " ms, odd " + std::to_string(small_odd) + ", game " + std::to_string(cur.game_w) + "x" + std::to_string(cur.game_h) : "") + (on_chip() ? " chip" : "");
	if (now == was) return;
	was = now;
	if (FILE *f = fopen("/tmp/frontend_state", "w")) { fprintf(f, "%s\n", now.c_str()); fclose(f); }
#endif
}

// Counts the time of the running game, not that of the menu over it. Kept on the card now and
// then, as the power may go at any moment, and before the player can leave
static void count_time()
{
	static bool known = false, was_open = false;
	static unsigned long timer = 0;
	static uint32_t played = 0;
	if (is_menu()) return;
	if (!known)
	{
		known = true;
		timer = GetTimer(1000);
		fe_covers_stop_old();
		const std::string t = fe_read_file(FE_CMDLINE, 4096); // an arcade game comes with the program: core, .mra file
		for (size_t p = 0; p < t.size(); p += strlen(t.c_str() + p) + 1)
		{
			FeGame g;
			if (is_ext(t.c_str() + p, ".mra") && fe_game_from(getRootDir(), t.c_str() + p, g)) { fe_time_start(g); tell_playing(g); }
		}
		return;
	}
	const bool open = cur.st.visible;
	if (open && !was_open) fe_time_save(10);
	was_open = open;
	if (!CheckTimer(timer)) return;
	timer += 1000;
	if (CheckTimer(timer)) timer = GetTimer(1000);
	if (open) return;
	fe_time_add(1);
	fe_time_save(++played < 300 ? 60 : 300);
}

// Tells the download what the cursor is on
static void want_cover()
{
	if (!options.covers) return;
	std::string k = side_key(cur);
	const bool scene = scene_key(k);
	if (scene) k.erase(0, 1);
	if (!scene && options.covers == FE_GET_DAY) k.clear(); // the three games of the main menu look alike: each with its screen
	const size_t a = strlen(FE_COVERS), b = k.find('/', a), e = k.find('\n');
	const bool game = !k.compare(0, a, FE_COVERS) && b != std::string::npos && e != std::string::npos && b < e;
	if (game) fe_covers_want(k.substr(a, b - a), k.substr(b + 1, e - b - 1), scene);
	else fe_covers_want("", "");
}

static void show_getting()
{
	int now = options.covers && fe_covers_status().state == FE_COVERS_LOADING;
	if (cur.st.home && !cur.st.path[0] && cur.st.extra == FE_DAY)
	{
		// The network comes up long after the menu. A minute is enough, there may be none
		static unsigned long most = GetTimer(60000);
		now = options.covers && !CheckTimer(most) && fe_covers_status().asking;
	}
	if (now == cur.st.getting) return;
	cur.st.getting = now;
	touched = true;
}

int fe_lens_key(unsigned int key)
{
	if (fe_state <= 0 || !key || !(own || peek || on_chip()) || !may_peek()) return 0;
	const unsigned int k = key & ~UPSTROKE;
	const bool down = !(key & UPSTROKE), was = peek;
	peek = k == KEY_F5 && down;
	const int kind = lens_kind();
	if (k == KEY_TAB && down && kind != FE_LENS_PLAIN) { zoom = !zoom; touched = true; }
	if (down)
	{
		option_key = own && kind == FE_LENS_PLAIN && (k == KEY_ENTER || k == KEY_SPACE || k == KEY_KPENTER || k == KEY_LEFT || k == KEY_RIGHT || k == KEY_MINUS || k == KEY_EQUAL);
		option_title = cur.st.title;
	}
	if (was != peek && !own) hdmi_osd(!peek);
	if (was != peek) fe_poll();
	// left leaves the stock menu, which nobody expects of a line with a value
	return k == KEY_F5 || (k == KEY_TAB && kind != FE_LENS_PLAIN) || (k == KEY_LEFT && kind == FE_LENS_MENU);
}

void fe_poll()
{
	fe_crash_beat();
	fe_box_beat();
	// A game runs and no menu is open: once in some 30 ms is enough for everything here. The
	// controllers wait for the end of each pass, and are not to notice that we exist
	static unsigned passes = 0;
	if (fe_state && !cur.st.visible && !own && !shown && !peek && !small_go && !terminal && !is_menu() && ++passes & 1023) return;
	static bool started = false;
	if (!started && !is_menu()) rename(FE_PLACE, FE_PLACE_BACK);
	started = true;
	count_time();
	if (!fe_active()) { hdmi_poll(); return; }
	if (is_menu()) fe_covers_pause(terminal); // scripts need the network, the card and the processor
	if (terminal) return;
	if (is_menu() && cfg.fb_terminal && !wallpaper_known) return;

	FeState &s = cur.st;
	const bool want = want_ours();
	guest_poll(want && !panel && guest_tab(s) && extra == FE_GUEST);
	static unsigned long wiped = 0;
	if (own && video_fe_page_wiped()) wiped = GetTimer(60); // it may still be at it
	if (wiped && CheckTimer(wiped)) { wiped = 0; force_repaint(); }
	if (peek && !lens_kind()) peek = false;
	if (!is_menu()) fe_covers_pause(!want); // only while the list hides the game
	if (is_menu() && s.visible) { find_ip(); find_space(false); }
	if (want && !own)
	{
		cur.session++; // the stock OSD stays until a frame is ready
		video_fe_page_wiped(); // from now on
		open_from = GetTimer(0);
		memset(&cur.core_fb, 0, sizeof(cur.core_fb));
		cur.game_w = cur.game_h = 0;
		photo_timer = 0;
		cur.small = false;
		if (!is_menu())
		{
			video_core_fb(&cur.core_fb);
			video_game_size(&cur.game_w, &cur.game_h);
			const VideoInfo &v = current_video_info;
			photo_of = { cur.game_w, cur.game_h, v.width, v.height, v.rotated };
			int w = 0, h = 0;
			if (fe_live_size(w, h))
			{
				if (w != cur.game_w || h != cur.game_h) printf("Frontend: game %dx%d, the scaler says %dx%d\n", cur.game_w, cur.game_h, w, h);
			}
		}
		touched = true;
	}
	own = want;
	const bool small = want && !is_menu() && small_possible();
	if (small != cur.small)
	{
		if (!small && want && shown) { int w = 0, h = 0; video_game_size(&w, &h); new_photo(w, h); } // the game went on
		cur.small = small;
		photo_check = true;
		photo_timer = small ? GetTimer(500) : 0;
		touched = true;
	}
	if (!is_menu()) quiet(want && !peek && !small && !option_heard);
	if (peek && shown)
	{
		shown = false; // our page stays as it is
		fb_enable(0, 0);
		live = false;
	}
	if (!want && shown)
	{
		fb_enable(0, 0); // brings the stock OSD back
		shown = false;
		live = s.visible;
	}
	preview_poll();
	photo_poll();
	library_poll();
	day_poll();
	news_poll();
	if (tale_new.exchange(false) && panel == GAME_PANEL) fill_panel();
	disc_poll();
	show_getting();
	if (!s.visible) rail_on = false;
	settings_poll();
	if (options_lost.exchange(false)) tell("This could not be saved on the card");
	if (s.notice[0] && (CheckTimer(notice_shown) || !s.visible)) { memset(s.notice, 0, sizeof(s.notice)); touched = true; }

	if (live && s.visible && !peek)
	{
		int w = 0, h = 0;
		video_get_output(&w, &h);
		if (w != placed.w || h != placed.h || OsdGetSize() != placed.size) hdmi_osd(true);
	}

	if ((!cur.small && (cur.w != video_get_fb_width() || cur.h != video_get_fb_height())) || s.size != OsdGetSize()) touched = true;

	static unsigned long note_timer = 0;
	if ((touched && want) || ((touched || cur.small || live) && CheckTimer(note_timer))) { note_state(); note_timer = GetTimer(1000); }
	if (touched && want)
	{
		touched = false;
		cur.w = video_get_fb_width();
		cur.h = video_get_fb_height();
		video_get_output(&cur.out_w, &cur.out_h);
		fe_page(cur.w, cur.h, cur.out_w, cur.out_h, video_get_wide());
		if (cur.small)
		{
			int dot, line;
			fe_size(cur.out_w, cur.out_h, dot, line);
			cur.w = cur.out_w / dot;
			cur.h = cur.out_h / line;
		}
		s.size = OsdGetSize();
		s.menu_core = is_menu();
		s.lens = lens_kind();
		s.lens_zoom = zoom && s.lens != FE_LENS_PLAIN;
		s.lens_peek = may_peek();
		memset(&cur.before, 0, sizeof(cur.before));
		cur.now = cur.before;
		if (s.lens)
		{
			video_lens_setup(&cur.before);
			if (previewed.kind >= 0) video_lens_setup(&cur.now, previewed.kind, previewed.type, previewed.name.c_str());
			else cur.now = cur.before;
		}
		s.lens_split = memcmp(&cur.before, &cur.now, sizeof(cur.now)) != 0;
		const char *core = CoreName2;
		setstr(s.core, (core && core[0]) ? core : OsdCoreNameGet(), sizeof(s.core));
		if (memcmp(&cur, &sent, sizeof(cur)))
		{
			memcpy(&sent, &cur, sizeof(cur));
			fe_box(BOX_JOB, s.extra, s.selected, s.total, s.visible + s.home * 2);
			want_cover();
			std::lock_guard<std::mutex> l(mtx);
			memcpy(&job, &cur, sizeof(cur));
			job_new = true;
			cv.notify_one();
		}
	}

	const bool go = want && cur.small && sent.small && !peek && !terminal;
	if (go != small_go)
	{
		std::lock_guard<std::mutex> l(mtx);
		small_go = go;
		cv.notify_one();
	}
	const bool drawn = want && !peek && !terminal && drawn_session.load() == cur.session && cur.session == sent.session && drawn_small == cur.small && sent.small == cur.small;
	const int next = drawn && cur.small ? small_new.load() : -1;
	if (next >= 0)
	{
		video_fb_lines(next, sent.out_w, small_lines, (sent.out_h - sent.game_h) / 2, sent.game_h, sent.before.filter);
		small_new = -1;
	}
	if (drawn && (!shown || small_shown != cur.small) && (next >= 0 || !cur.small))
	{
		if (!cur.small)
		{
			if (shown) wait_vsync();
			fb_enable(1, FE_PAGE);
		}
		small_shown = cur.small;
		shown = true;
		live = false;
		if (open_from) { open_took = GetTimer(0) - open_from; open_from = 0; }
		note_state();
	}
	if (!want || shown || peek || (is_menu() && cur.st.wallpaper == 1 && !wallpaper_done)) watchdog = 0;
	else if (!watchdog) watchdog = GetTimer(FE_WATCHDOG_MS);
	else if (CheckTimer(watchdog)) give_up();
}
