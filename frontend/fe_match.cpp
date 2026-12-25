#include "fe_match.h"
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <linux/input.h>
#include <string>
#include <vector>
#include "../hardware.h"
#include "../osd.h"
#include "../user_io.h"
#include "../fpga_io.h"
#include "../input.h"
#include "../menu.h"
#include "frontend.h"
#include "fe_seal.h"
#include "../scaler.h"
#include "../support/arcade/mra_loader.h"
#include "../lib/md5/md5.h"

static int phase = MATCH_NO;
struct Dot { int x, y; unsigned rgb; };
typedef std::vector<Dot> Screen; // some of the pixels of a picture that stands still
static struct Order
{
	std::string round, title, mra, sum, rom; // the last two: MD5 of the .mra and of the game itself
	std::vector<uint8_t> table; // sent before each match
	std::string key;            // of the server, for the seal of the score. It is never on the card
	long since = 0;             // when the order came, by the clock of the system
	int from = 0, len = 0;      // the scores in it: another one there is the one of this match
	int boot = 8000;            // ms until the game takes a coin
	bool go = false;            // it counts from the first moment
	std::vector<std::string> force, block;
	std::vector<Screen> over;   // what the game shows only when nobody plays
	std::string text;           // all of the above, as it was written
} order;

static uint32_t coin_bits = 0, block_bits = 0;
static bool coin_in = false;           // the only one is in
static bool coin_wait = false;         // held since before the game takes it
static unsigned long earliest = 0; // no match ends before
static unsigned long coin_from = 0, notice = 0, look = 0, hold = 0, began = 0;
static bool notice_on = false;
static std::vector<uint8_t> seen;
static std::string info_text; static int info_ms = 0; // came while the notice was there

static std::vector<uint8_t> bytes_of(const std::string &h)
{
	std::vector<uint8_t> r;
	for (size_t i = 0; i + 1 < h.size(); i += 2) r.push_back((uint8_t)strtoul(h.substr(i, 2).c_str(), nullptr, 16));
	return r;
}

static std::string sum_of(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (!f) return "";
	MD5Context c;
	MD5Init(&c);
	uint8_t b[4096], d[16];
	size_t n;
	while ((n = fread(b, 1, sizeof(b), f)) > 0) MD5Update(&c, b, n);
	fclose(f);
	MD5Final(d, &c);
	std::string r;
	char h[3];
	for (uint8_t x : d) { snprintf(h, sizeof(h), "%02x", x); r += h; }
	return r;
}

int fe_match() { return phase; }

void fe_match_open(const char *mra)
{
	FILE *f = fopen(FE_MATCH_ORDER, "r");
	if (!f) return;
	unlink(FE_MATCH_ORDER);
	char line[4096];
	Order o;
	while (fgets(line, sizeof(line), f))
	{
		const std::string whole = line;
		char *v = strchr(line, '=');
		if (!v) continue;
		*v++ = 0;
		v[strcspn(v, "\r\n")] = 0;
		const std::string k = line;
		if (k == "go") { o.go = true; continue; }
		o.text += whole;
		if (k == "round") o.round = v;
		else if (k == "title") o.title = v;
		else if (k == "mra") o.mra = v;
		else if (k == "sum") o.sum = v;
		else if (k == "rom") o.rom = v;
		else if (k == "key") o.key = v;
		else if (k == "up") o.since = atol(v);
		else if (k == "table") o.table = bytes_of(v);
		else if (k == "scores") sscanf(v, "%d,%d", &o.from, &o.len);
		else if (k == "boot") o.boot = atoi(v);
		else if (k == "over") // 320x240;x,y,rrggbb;...
		{
			Screen dots;
			int w = 0, h = 0;
			sscanf(v, "%dx%d", &w, &h);
			dots.push_back({ w, h, 0 });
			for (const char *p = strchr(v, ';'); p; p = strchr(p, ';')) { Dot d; if (sscanf(++p, "%d,%d,%x", &d.x, &d.y, &d.rgb) == 3 && d.x >= 0 && d.x < w && d.y >= 0 && d.y < h) dots.push_back(d); }
			if (dots.size() >= 16) o.over.push_back(dots);
		}
		else if (k == "force") o.force.push_back(v);
		else if (k == "block") o.block.push_back(v);
	}
	fclose(f);
	if (o.mra != mra) return; // another game was started instead
	order = o;
	const bool fits = !o.table.empty() && o.from >= 0 && o.len > 0 && o.from + o.len <= (int)o.table.size();
	phase = fits && sum_of(mra) == o.sum ? MATCH_LOADING : MATCH_BROKEN;
	if (phase == MATCH_BROKEN) printf("match: this is not the game everybody plays\n");
}

bool fe_match_table(uint8_t *to, int size)
{
	if (phase == MATCH_NO || (int)order.table.size() != size) return false;
	memcpy(to, order.table.data(), size);
	return true;
}

// Which buttons are the coin, and which ones would help
static void learn_buttons()
{
	coin_bits = block_bits = 0;
	parse_buttons();
	static const char *const never[] = { "Pause", "SS", "Save", "Load", "Rewind", "Fast", "Slow", "Service", "Test", "Tilt", "Cheat", "Debug", "Reset" };
	for (int i = 0; i < joy_bcount && i < 28; i++)
	{
		const char *n = joy_bnames[i];
		const uint32_t bit = 1u << (i + 4);
		if (strcasestr(n, "coin")) { coin_bits |= bit; continue; }
		for (const char *w : never) if (!strcmp(w, "SS") ? !strcasecmp(n, w) : !strncasecmp(n, w, strlen(w))) block_bits |= bit;
		for (auto &w : order.block) if (!strcasecmp(n, w.c_str())) block_bits |= bit;
	}
}

static void set_options()
{
	user_io_status_force(nullptr);
	for (auto &s : order.force) // [12:10]=3
	{
		const size_t e = s.find('=');
		if (e != std::string::npos) user_io_status_force(s.substr(0, e).c_str(), atoi(s.c_str() + e + 1), 0, 1);
	}
}

static void say_live()
{
	OsdSetSize(8);
	for (int i = 0; i < 8; i++) OsdPlain(i, i == 4 ? "1 coin, no continue" : i == 5 ? "No pause, no menu" : i == 6 ? "To give up: hold Menu 3 s" : "");
	OsdPlain(1, "NOW IT COUNTS!", true);
	OsdEnable(OSD_MSG); // the buttons go on to the game
	notice_on = true;
}

static void begin()
{
	coin_in = false;
	coin_wait = false; // a button held since before says nothing until it is let go
	began = GetTimer(0);
	coin_from = GetTimer(order.boot);
	notice = GetTimer(order.boot > 4000 ? order.boot : 4000);
	look = GetTimer(order.boot + 2000);
	phase = MATCH_LIVE;
	say_live();
}

void fe_match_loaded(const char *sum)
{
	if (phase != MATCH_LOADING) return;
	if (order.rom != sum || (int)order.table.size() != arcade_nvm_size()) { phase = MATCH_BROKEN; return; }
	learn_buttons();
	set_options();
	user_io_kbd_plays(); // else the keys chosen in the box would do nothing in most arcades
	phase = MATCH_READY;
	if (order.go) begin();
}

// The game is loaded anew: a reset does not put every core back to its beginning, and after one that of Cave
// can leave us waiting for its table forever
void fe_match_start()
{
	FILE *f = fopen(FE_MATCH_ORDER, "w");
	if (!f) return;
	const bool ok = fputs((order.text + "go=1\n").c_str(), f) >= 0;
	if (fclose(f) || !ok) return;
	xml_load(order.mra.c_str());
}

void fe_match_leave()
{
	phase = MATCH_NO;
	fpga_load_rbf("menu.rbf");
}

static bool kept = false;
static void keep_result()
{
	kept = false;
	timespec now = {};
	clock_gettime(CLOCK_MONOTONIC, &now);
	// after: from the order to the end of this match
	std::string s = "round=" + order.round + "\nseconds=" + std::to_string((unsigned long)(GetTimer(0) - began) / 1000) + "\nafter=" + std::to_string((long)now.tv_sec - order.since) + "\ntable=";
	char h[3];
	for (uint8_t b : seen) { snprintf(h, sizeof(h), "%02x", b); s += h; }
	s += "\n";
	s += "seal=" + fe_seal(order.key, s) + "\n";
	std::string name = FE_MATCH_RESULT, n;
	for (char c : order.round) name += isalnum((unsigned char)c) || c == '-' || c == '_' ? c : '_';
	struct stat st;
	for (int i = 1; !stat((n = name + "." + std::to_string(i)).c_str(), &st); i++) {} // played again: the one before may still be here
	const std::string t = n + ".new"; // its name only when all of it is on the card
	const int f = open(t.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
	if (f < 0) return;
	kept = write(f, s.data(), s.size()) == (ssize_t)s.size() && !fsync(f);
	kept = !close(f) && kept && !rename(t.c_str(), n.c_str());
	if (!kept) { unlink(t.c_str()); return; }
	const int d = open(n.substr(0, n.rfind('/')).c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	if (d >= 0) { fsync(d); close(d); }
}

// Once for each match, when it is over. To hand its table over a core may stop the processor of the game, and
// that of Cave can stay dead afterwards: nothing is asked of it while somebody plays
static bool read_table()
{
	seen.assign(order.table.size(), 0);
	return arcade_nvm_get(seen.data(), seen.size()) && memcmp(&seen[order.from], &order.table[order.from], order.len);
}

// Only the memory of the scaler is looked at, the game does not notice
static bool screen_is_over()
{
	static mister_scaler *ms = nullptr;
	if (!ms && !(ms = mister_scaler_init())) return false;
	const uint8_t *b = (const uint8_t *)ms->map + ms->map_off;
	if (b[0] != 1 || b[1] != 1) return false;
	const int header = b[2] << 8 | b[3], w = b[6] << 8 | b[7], h = b[8] << 8 | b[9], line = b[10] << 8 | b[11];
	for (auto &s : order.over)
	{
		if (s[0].x != w || s[0].y != h || header + h * line > ms->num_bytes) continue;
		bool same = true;
		for (size_t i = 1; i < s.size() && same; i++)
		{
			const uint8_t *p = b + header + s[i].y * line + s[i].x * 3;
			same = ((unsigned)p[0] << 16 | p[1] << 8 | p[2]) == s[i].rgb;
		}
		if (same) return true;
	}
	return false;
}

static void finish()
{
	hold = 0;
	if (notice_on) { notice_on = false; OsdDisable(); }
	const bool scored = read_table();
	if (scored) { keep_result(); if (kept) fe_send_results(); }
	phase = scored ? MATCH_OVER : MATCH_EMPTY;
}

bool fe_match_info(const char *text, int ms)
{
	if (phase != MATCH_LIVE) { info_text.clear(); return false; }
	if (text)
	{
		if (!notice_on) return false;
		info_text = text;
		info_ms = ms;
		return true;
	}
	if (notice_on || info_text.empty()) return false;
	const std::string t = info_text;
	info_text.clear();
	Info(t.c_str(), info_ms);
	return true;
}

void fe_match_poll()
{
	if (phase != MATCH_LIVE) return;
	if (hold && CheckTimer(hold)) { finish(); if (phase == MATCH_EMPTY) fe_match_leave(); return; }
	static bool pushed = false; // the button on the case
	const bool push = user_io_menu_button();
	if (push != pushed) hold = push ? GetTimer(3000) : 0;
	pushed = push;
	if (notice_on && CheckTimer(notice)) { notice_on = false; OsdDisable(); }
	if (!CheckTimer(look)) return;
	look = GetTimer(500);
	static int times = 0;
	times = coin_in && CheckTimer(earliest) && screen_is_over() ? times + 1 : 0;
	if (times == 2) finish();
}

// The only one of a match, and not before the game takes it
static bool take_coin()
{
	if (coin_in || !CheckTimer(coin_from)) return false;
	coin_in = true;
	earliest = GetTimer(15000);
	return true;
}

bool fe_match_key(int key, int press)
{
	if (phase != MATCH_LIVE) return false;
	if (key == KEY_MENU || key == KEY_F12)
	{
		if (press == 1) hold = GetTimer(3000);
		else if (!press) hold = 0;
		return true;
	}
	if (key == KEY_MUTE || key == KEY_VOLUMEDOWN || key == KEY_VOLUMEUP) return false;
	// The arcade cores read the keyboard themselves, all with the same keys. Those of the first player go
	// through, the coin once. The others would pause, reset, or put in one more
	switch (key)
	{
	case KEY_UP: case KEY_DOWN: case KEY_LEFT: case KEY_RIGHT: case KEY_1: return false;
	case KEY_5:
		if (!press) return false;
		return press != 1 || !take_coin();
	}
	static const int buttons[] = { KEY_LEFTCTRL, KEY_LEFTALT, KEY_SPACE, KEY_LEFTSHIFT, KEY_Z, KEY_X };
	for (int i = 0; i < 6; i++) if (key == buttons[i]) return press && (block_bits >> (i + 4) & 1);
	return true;
}

uint32_t fe_match_buttons(uint32_t map)
{
	if (phase != MATCH_LIVE) return map;
	static bool down = false;
	map &= ~block_bits;
	const bool coin = map & coin_bits;
	if (!coin) { down = false; coin_wait = false; return map; }
	if (!down && !coin_wait) down = take_coin();
	if (!down) coin_wait = true;
	return down ? map : map & ~coin_bits;
}

int fe_match_line(int n, char *s, int size)
{
	s[0] = 0;
	const bool over = phase == MATCH_OVER || phase == MATCH_EMPTY;
	if (phase == MATCH_BROKEN)
	{
		if (n == 1) snprintf(s, size, "  %.26s", order.title.c_str());
		if (n == 3) snprintf(s, size, "  Your version is different");
		if (n == 4) snprintf(s, size, "  from the one of the match");
		if (n == 6) snprintf(s, size, "  Leave the game");
		return n == 6;
	}
	switch (n)
	{
	case 1: snprintf(s, size, "  %.26s", order.title.c_str()); break;
	case 3: snprintf(s, size, !over ? "  1 coin, no continue" : phase == MATCH_EMPTY ? "  No score this time" : kept ? "  Your score is kept" : "  It could not be saved"); break;
	case 6: snprintf(s, size, over ? "  Play again" : "  Begin"); return 1;
	case 2: if (over) snprintf(s, size, "  Match over"); break;
	case 8: snprintf(s, size, "  Set up the buttons"); return 1;
	case 10: snprintf(s, size, over ? "  Leave the game" : "  Give up"); return 1;
	case 14: if (!over) snprintf(s, size, "  Check the buttons first"); break;
	}
	return 0;
}

int fe_match_choice(int entry) { return phase == MATCH_BROKEN ? 3 : entry + 1; }
