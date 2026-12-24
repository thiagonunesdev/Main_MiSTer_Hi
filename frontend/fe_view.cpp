#include "fe_view.h"
#include "fe_small.h"
#include "fe_signs.h"
#include "fe_logo.h"
#include "fe_text.h"

#include <math.h>
#include <string.h>
#include <strings.h>
#include <algorithm>

void fe_game_background(FeImage &bg, int w, int h, const FeImage *game, int gw, int gh)
{
	bg.resize(w, h);
	if (!game || !game->ok() || gw <= 0 || gh <= 0) { std::fill(bg.px.begin(), bg.px.end(), 0xFF000000); return; }
	const int x0 = (w - gw) / 2, y0 = (h - gh) / 2;
	const int xa = std::min(w, std::max(0, x0)), xb = std::max(xa, std::min(w, x0 + gw));
	std::vector<int> sx(w);
	for (int x = xa; x < xb; x++) sx[x] = (int)((int64_t)(x - x0) * game->w / gw);
	std::vector<uint32_t> dim(game->w);
	int was = -1; // a line of the game fills several of the screen
	for (int y = 0; y < h; y++)
	{
		uint32_t *d = &bg.px[(size_t)y * w];
		if (y < y0 || y >= y0 + gh) { std::fill_n(d, w, 0xFF000000); continue; }
		const int line = (int)((int64_t)(y - y0) * game->h / gh);
		if (line == was) { memcpy(d, d - w, (size_t)w * 4); continue; }
		was = line;
		fe_behind(&game->px[(size_t)line * game->w], dim.data(), game->w, 115, 0xFF000000); // dimmed, so that the menu stands out
		std::fill_n(d, xa, 0xFF000000);
		for (int x = xa; x < xb; x++) d[x] = dim[sx[x]];
		std::fill_n(d + xb, w - xb, 0xFF000000);
	}
}

static const int BOX = 186;            // game box in the main menu
static const int WIDE = 240, GAP = 2;  // during a game, and the space between it and the list

enum { WHITE, DIM, RED, NAVY, BLUE, YELLOW, GREEN, NIGHT };
static const uint32_t colours[] = { 0xFFFFFFFF, 0xFFCC9C9C, 0xFFC8283A, 0xFF3C3B6E, 0xFF1C4AA8, 0xFFFFD020, 0xFF159048, 0xFF101010 };

// What the picture behind is mixed with, in the main menu and in the others, and every other line
// of a list; the letters; the box of a game without a picture, 0: as the console; less important letters.
// During a game the chip draws most menus, and it has these colours only: one bit of 0x20 for red, green
// and blue (fe_tint.h). The menus drawn here have the same
static const struct { uint32_t home, game, shade, ink, tint, soft; } themes[FE_THEMES] =
{
	{ 0x1A0004, 0x200000, 0x38141A, 0xE0C0C0, 0,        0xCC9C9C },
	{ 0x00041A, 0x000020, 0x141A38, 0xC0C0E0, 0x1F5FA8, 0x9C9CCC },
	{ 0x001A04, 0x002000, 0x14381A, 0xC0E0C0, 0x23804A, 0x9CCC9C },
	{ 0x1A001A, 0x200020, 0x381438, 0xE0C0E0, 0x6E48B0, 0xCC9CCC },
	{ 0x1A1800, 0x202000, 0x383414, 0xE0E0C0, 0x8A7418, 0xCCCC9C },
	{ 0x1A1A1A, 0x202020, 0x343434, 0xE0E0E0, 0x606468, 0xBCBCBC },
	{ 0x001A1A, 0x002020, 0x143838, 0xC0E0E0, 0x1F7F86, 0x9CCCCC },
	{ 0x000000, 0x000000, 0x1C1C1C, 0xC0C0C0, 0x404448, 0x9C9C9C },
};

// Dark enough for white letters
static uint32_t tint_of(const char *console)
{
	static const struct { const char *name; uint32_t c; } tints[] =
	{
		{ "Arcade", 0xB0402A }, { "SNES", 0x6E5AB8 }, { "NES", 0xB4303A }, { "N64", 0x23804A }, { "GAMEBOY", 0x5F7A2A }, { "GAMEBOY2P", 0x5F7A2A }, { "SGB", 0x5F7A2A },
		{ "GBC", 0x7A3FA0 }, { "GBA", 0x4B46B0 }, { "GBA2P", 0x4B46B0 }, { "MegaDrive", 0x2458B0 }, { "Genesis", 0x2458B0 }, { "MegaCD", 0x2B6C98 },
		{ "S32X", 0xA8551C }, { "SMS", 0xB03038 }, { "GameGear", 0x1F7A80 }, { "Saturn", 0x4A5C8C }, { "PSX", 0x5C6470 }, { "NEOGEO", 0xA07818 },
		{ "NeoGeo-CD", 0xA07818 }, { "TGFX16", 0xC05A1C }, { "TurboGrafx16", 0xC05A1C }, { "TGFX16-CD", 0xC05A1C }, { "Atari2600", 0x8C5A2C },
		{ "ATARI5200", 0x8C5A2C }, { "ATARI7800", 0x8C5A2C }, { "AtariLynx", 0x8A6A20 }, { "Jaguar", 0xA02828 }, { "3DO", 0x8A4A30 }, { "CD-i", 0x3A6A8A },
		{ "Coleco", 0x35608C }, { "Intellivision", 0x7A5530 }, { "VECTREX", 0x3C5C70 }, { "WonderSwan", 0x40788C }, { "WonderSwanColor", 0x40788C },
	};
	for (auto &t : tints) if (!strcasecmp(t.name, console)) return 0xFF000000 | t.c;
	return 0xFF985058; // close to the pink of the OSD
}

// Pixel size as in sys/osd.v
static std::atomic<int> page_x{1}, page_y{1}, page_wide{1}; // pixels of the output for one of the page; on the screen for one of the output
static int page_line(int h) { return h < 320 ? 1 : h < 640 ? 2 : h < 960 ? 3 : h < 1280 ? 4 : 5; }

void fe_page(int w, int h, int ow, int oh, int wide)
{
	const bool fits = w >= 512; // a quarter of the resolution has no room: as if it was the whole
	page_x = fits ? std::max(1, ow / w) : 1;
	page_y = fits && h > 0 ? std::max(1, oh / h) : 1;
	page_wide = std::max(1, wide);
}

// Letters are up to twice as high as wide, and never wider than high
void fe_size(int ow, int oh, int &dot, int &line)
{
	const int high = page_line(oh / page_y), d = std::max(1, std::min(ow / page_x >> 9, high));
	dot = d * page_x;
	line = std::min(high, d == 1 ? 2 : d * 3 / 2) * page_y;
}

bool fe_has_small(int ow, int oh)
{
	int dot, line;
	fe_size(ow, oh, dot, line);
	return dot / page_x > 1 && line / page_y > 1;
}

void fe_window(int ow, int oh, int h, int &x, int &y)
{
	int dot, line;
	fe_size(ow, oh, dot, line);
	x = (ow / dot - 256 - GAP - WIDE) / 2;
	y = (oh / line - h) / 2;
}

// One byte for each letter: Latin-1, the rest is drawn as a question mark
static const int LENS_X = 12, LENS_END = LENS_X + 256; // the menu beside the game
FeLensPlace fe_lens_place(const FeState &s, int ow, int oh)
{
	int dot, line;
	fe_size(ow, oh, dot, line);
	const int cols = ow / dot, rows = oh / line, half = s.lens_w * cols / std::max(1, ow) / 2;
	FeLensPlace p = { LENS_END, 0, cols, 0, rows };
	if (s.lens_zoom)
	{
		p.from += 15; p.to -= 8; p.top = 5; p.bottom -= 5;
		p.cut = (p.from + p.to) / 2;
	}
	else p.cut = std::min(cols, std::max(LENS_END + 60, (std::max(LENS_END, cols / 2 - half) + std::min(cols, cols / 2 + half)) / 2));
	return p;
}

static std::string plain(const std::string &s)
{
	std::string o;
	for (size_t i = 0; i < s.size(); i++)
	{
		unsigned char ch = s[i];
		if (ch >= 32 && ch < 127) o += (char)ch;
		else if (ch == 0xC3 && i + 1 < s.size()) o += (char)(((unsigned char)s[++i] & 63) | 0xC0);
		else if (ch >= 0xC0) o += '?';
	}
	return o;
}

static std::string T(const char *english) { return plain(tr(english)); }

static std::string fit(const std::string &s, int n) { return s.substr(0, std::max(0, n)); }

// Shortened in the middle: region and revision tell the versions of a game apart
static std::string brief(const std::string &s, int n)
{
	if ((int)s.size() <= n) return s;
	const auto part = [](const std::string &t, size_t from) { return std::min(t.find(" (", from), t.find(" [", from)); };
	size_t at = part(s, 0);
	std::string end = at == std::string::npos ? "" : s.substr(at);
	while ((int)end.size() > n / 2 && (at = part(end, 1)) != std::string::npos) end.erase(0, at);
	if ((int)end.size() > n / 2) end.clear();
	std::string o = fit(s, n - 3 - (int)end.size());
	while (o.size() > 1 && (o.back() == ' ' || o.back() == '-')) o.pop_back();
	return o + "..." + end;
}

// The first lines, and dots when there were more
static void shorten(std::vector<std::string> &l, size_t lines, int n)
{
	if (l.size() <= lines) return;
	l.resize(lines);
	std::string &s = l.back();
	s = fit(s, n - 3);
	while (!s.empty() && strchr(" /-,", s.back())) s.pop_back();
	s += "...";
}

// Lines of at most n letters, broken at spaces where possible
static std::vector<std::string> wrap(std::string s, int n)
{
	std::vector<std::string> o;
	n = std::max(1, n);
	while ((int)s.size() > n)
	{
		size_t cut = s.rfind(' ', n);
		if (cut == std::string::npos || !cut || ((int)cut < n / 3 && (int)(std::min(s.find(' ', cut + 1), s.size()) - cut - 1) > n)) cut = n; // only a word longer than a line is broken
		o.push_back(s.substr(0, cut));
		s.erase(0, s[cut] == ' ' ? cut + 1 : cut);
	}
	o.push_back(s);
	return o;
}

static std::string no_zip(std::string n)
{
	if (n.size() > 4 && !strcasecmp(n.c_str() + n.size() - 4, ".zip")) n.resize(n.size() - 4);
	return n;
}

void FeView::fill(int x, int y, int w, int h, int v)
{
	int x1 = std::min(cols, x + w), y1 = std::min(rows, y + h);
	x = std::max(0, x);
	for (y = std::max(0, y); y < y1; y++) if (x < x1) memset(&now[(size_t)y * cols + x], v, x1 - x);
}

// Latin-1 from 0xC0 on: the letter and its mark
static const char *base = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
//                         `'^~":  ,`'^"`'^" ~`'^~" /`'^"'  the same for small letters
static const char *marks = "`'^~\"o ,`'^\"`'^\" ~`'^~\" /`'^\"' ";

// The eight columns of a letter, bit 1 is its top row. The font has no accents: they are put on
// its letters. Capitals leave no room for them and lose a row
void FeView::columns(unsigned char ch, uint16_t *c)
{
	if (ch < 0xC0) { for (int i = 0; i < 8; i++) c[i] = font[ch][i] << 1; return; }
	const char b = base[ch - 0xC0], m = marks[(ch - 0xC0) & 31];
	unsigned ink = 0, dotless = ~0u;
	for (int i = 0; i < 8; i++) ink |= font[(unsigned char)b][i];
	if (b == 'i' && m != ' ') for (int y = 1; y < 4; y++) if (!(ink >> y & 1) && (ink & ((1u << y) - 1))) { dotless = ~((1u << y) - 1); break; } // no dot below another mark
	const bool capital = (b >= 'A' && b <= 'Z') || (ink & dotless & 3); // many fonts have small letters as high as capitals
	int from = 8, to = 0;
	for (int i = 0; i < 8; i++)
	{
		unsigned v = font[(unsigned char)b][i] & dotless;
		if (v) { from = std::min(from, i); to = std::max(to, i); }
		if (capital && !strchr(" ,/", m)) v = (v & 0xF8) | ((v & 3) << 1) | ((v & 6) & 4); // the third row goes
		c[i] = v << 1;
	}
	const int mid = (from + to) / 2, top = capital ? 0 : 1; // rows of the mark: top, top + 1
	const auto dot = [&](int x, int y) { if (x >= 0 && x < 8) c[x] |= 1 << (top + y); };
	switch (m)
	{
	case '`': dot(mid - 1, 0); dot(mid, 0); dot(mid, 1); dot(mid + 1, 1); break;
	case '\'': dot(mid + 2, 0); dot(mid + 1, 0); dot(mid + 1, 1); dot(mid, 1); break;
	case '^': dot(mid, 0); dot(mid + 1, 0); dot(mid - 1, 1); dot(mid + 2, 1); break;
	case '~': dot(mid - 1, 1); dot(mid, 0); dot(mid + 1, 1); dot(mid + 2, 0); break;
	case '"': dot(mid - 1, 0); dot(mid - 1, 1); dot(mid + 2, 0); dot(mid + 2, 1); break;
	case 'o': dot(mid, 0); dot(mid + 1, 0); break;
	case ',':
		if (ink >> 7 & 1) for (int i = 0; i < 8; i++) c[i] >>= 1; // the letter reaches the last row
		c[mid] |= 1 << 8; c[mid + 1] |= 1 << 8; break;
	case '/': for (int i = 0; i < 5; i++) if (from + 1 + i < 8) c[from + 1 + i] |= 1 << (6 - i); break;
	}
}

void FeView::text(int x, int y, const std::string &s, int v)
{
	uint16_t c[8];
	for (unsigned char ch : s)
	{
		if (x >= 0 && x + 8 <= cols && y >= 1 && y + 8 <= rows)
		{
			columns(ch, c);
			for (int i = 0; i < 8; i++) for (int b = 0; c[i] >> b; b++) if (c[i] >> b & 1) now[(size_t)(y + b - 1) * cols + x + i] = v;
		}
		x += 8;
	}
}

// The white stripe with the title, bottom to top
void FeView::strip(int x, int y, int h, const std::string &title)
{
	fill(x, y, 20, h, bar);
	std::vector<uint16_t> c;
	uint16_t of[8];
	int zeros = 0;
	for (unsigned char ch : title)
	{
		if ((int)c.size() > h - 12) break;
		columns(ch, of);
		for (int j = 0; j < 8; j++)
		{
			const uint16_t v = of[j];
			if (v) { zeros = 0; c.push_back(v); }
			else if (!zeros || (ch == ' ' && zeros < 5)) { c.push_back(0); zeros++; }
		}
	}
	int start = y + h - 1 - (h - (int)c.size()) / 2;
	for (size_t k = 0; k < c.size(); k++) for (int b = 0; b < 9; b++) if (c[k] >> b & 1) fill(x + 1 + 2 * b, start - k, 2, 1, on);
}

// Marks a favorite
void FeView::star(int x, int y, int v)
{
	static const unsigned char rows[] = { 0x08, 0x08, 0x7F, 0x3E, 0x1C, 0x36, 0x22 };
	for (int j = 0; j < 7; j++) for (int i = 0; i < 7; i++) if (rows[j] >> i & 1) fill(x + i, y + j, 1, 1, v);
}

// What was written and the keys to write with. Returns the height
int FeView::search_keys(const FeState &s, int x, int y, int w)
{
	const bool naming = s.search == FE_NAMING;
	const int step = std::min(17, (w - 6) / FE_KB_COLS), left = x + (w - step * FE_KB_COLS) / 2;
	const std::string count = s.query[0] && !naming ? std::to_string(s.total) : "";
	fill(x, y, w, 11, INK);
	const std::string what = std::string(s.query) + "_", name = naming ? T("Name: ") : s.hint[0] ? plain(s.path) + ": " : T("Search: "); // in one console, or in all
	const bool titled = (s.menu_core || naming) && (int)(name.size() + what.size() + count.size() + 1) * 8 + 12 <= w;
	text(x + 6, y + 2, (titled ? name : "") + what, on);
	text(x + w - 6 - (int)count.size() * 8, y + 2, count, on);
	// a thin grid, and the selected key filled: up to its lines
	const int D = COLOURS + DIM, high = 11, top = y + 13, lines = 4, wide = step * FE_KB_COLS;
	for (int r = 0; r <= lines; r++) fill(left, top + r * high, wide + 1, 1, D);
	const auto key = [&](int k, int col, int line, int span, const std::string &t)
	{
		const int kx = left + col * step, ky = top + line * high, kw = span * step;
		fill(kx, ky, 1, high, D);
		fill(kx + kw, ky, 1, high + 1, D);
		if (k == s.kb) fill(kx, ky, kw + 1, high + 1, bar);
		text(kx + (kw + 1 - (int)t.size() * 8) / 2, ky + 2, t, k == s.kb ? on : INK);
	};
	const auto all = [&](bool sel) // the selected one last: its neighbours share its lines
	{
		for (int k = 0; k < FE_KB_DEL; k++) if ((k == s.kb) == sel) key(k, k % FE_KB_COLS, k / FE_KB_COLS, 1, std::string(1, (char)(k < 26 ? 'A' + k : '0' + k - 26)));
		if ((s.kb == FE_KB_DEL) == sel) key(FE_KB_DEL, FE_KB_DEL % FE_KB_COLS, 2, 3, T("DEL"));
		if ((s.kb == FE_KB_SPACE) == sel) key(FE_KB_SPACE, 0, 3, naming ? 7 : FE_KB_COLS, T("SPACE"));
		if (naming && (s.kb == FE_KB_OK) == sel) key(FE_KB_OK, 7, 3, 6, T("OK"));
	};
	all(false);
	all(true);
	const int end = 13 + lines * high + 3;
	fill(x, y + end, w, 1, INK);
	return end + 2;
}

// The rows of the filter. Left and right change the selected one
int FeView::fields(const FeState &s, int x, int y, int w)
{
	const std::string count = s.message[0] ? "" : std::to_string(s.total), name = plain(s.path);
	fill(x, y, w, 11, INK);
	text(x + 6, y + 2, name, on);
	text(x + w - 6 - (int)count.size() * 8, y + 2, count, on);
	int ly = y + 14;
	size_t longest = 0;
	for (auto &f : s.field) longest = std::max(longest, plain(f.name).size());
	const int at = w < 270 ? std::min(90, 14 + (int)longest * 8) : 90; // a narrow menu
	for (int i = 0; i < FE_FIELDS; i++, ly += 10)
	{
		const bool sel = s.kb == i;
		if (sel) fill(x, ly - 1, w, 10, bar);
		text(x + 10, ly, plain(s.field[i].name), sel ? on : COLOURS + DIM);
		const std::string v = brief(plain(s.field[i].value), (w - at) / 8 - 4);
		text(x + at, ly, (sel ? "< " : "  ") + v + (sel ? " >" : ""), sel ? on : INK);
	}
	fill(x, ly + 1, w, 1, INK);
	return ly + 3 - y;
}

int FeView::above(const FeState &s, int x, int y, int w) { return s.search == FE_FILTERING ? fields(s, x, y, w) : search_keys(s, x, y, w); }

// # and A to Z beside a list: how wide, then the five rows
static const unsigned char tiny[FE_LETTERS][6] =
{
	{ 3, 0x05, 0x07, 0x05, 0x07, 0x05 }, { 3, 0x02, 0x05, 0x07, 0x05, 0x05 }, { 3, 0x06, 0x05, 0x06, 0x05, 0x06 },
	{ 3, 0x03, 0x04, 0x04, 0x04, 0x03 }, { 3, 0x06, 0x05, 0x05, 0x05, 0x06 }, { 3, 0x07, 0x04, 0x06, 0x04, 0x07 },
	{ 3, 0x07, 0x04, 0x06, 0x04, 0x04 }, { 3, 0x03, 0x04, 0x05, 0x05, 0x03 }, { 3, 0x05, 0x05, 0x07, 0x05, 0x05 },
	{ 3, 0x07, 0x02, 0x02, 0x02, 0x07 }, { 3, 0x01, 0x01, 0x01, 0x05, 0x02 }, { 3, 0x05, 0x05, 0x06, 0x05, 0x05 },
	{ 3, 0x04, 0x04, 0x04, 0x04, 0x07 }, { 5, 0x11, 0x1b, 0x15, 0x11, 0x11 }, { 4, 0x09, 0x0d, 0x0b, 0x09, 0x09 },
	{ 3, 0x02, 0x05, 0x05, 0x05, 0x02 }, { 3, 0x06, 0x05, 0x06, 0x04, 0x04 }, { 4, 0x06, 0x09, 0x09, 0x0a, 0x05 },
	{ 3, 0x06, 0x05, 0x06, 0x05, 0x05 }, { 3, 0x03, 0x04, 0x02, 0x01, 0x06 }, { 3, 0x07, 0x02, 0x02, 0x02, 0x02 },
	{ 3, 0x05, 0x05, 0x05, 0x05, 0x07 }, { 3, 0x05, 0x05, 0x05, 0x05, 0x02 }, { 5, 0x11, 0x11, 0x15, 0x1b, 0x11 },
	{ 3, 0x05, 0x05, 0x02, 0x05, 0x05 }, { 3, 0x05, 0x05, 0x02, 0x02, 0x02 }, { 3, 0x07, 0x01, 0x02, 0x04, 0x07 },
};
enum { RAIL = 9 }; // its width

// Letters to jump to, at the right end of a list. Without room for all, those around the cursor
void FeView::letters(const FeState &s, int x, int y, int h)
{
	const bool lit = s.rail == 2;
	const int at = std::max(0, s.rail_at), fit = std::min((int)FE_LETTERS, h / 6), first = std::max(0, std::min(FE_LETTERS - fit, at - fit / 2)), top = y + (h - fit * 6) / 2;
	fill(x + 1, y, RAIL - 1, h, lit ? bar : PANEL);
	for (int i = 0; i < fit; i++)
	{
		const int l = first + i, ly = top + i * 6;
		const bool here = l == s.rail_at;
		if (here) fill(x + 1, std::max(y, ly - 1), RAIL - 1, 7, lit ? on : bar);
		const int v = here ? (lit ? bar : on) : !s.rail_has[l] ? (lit ? COLOURS + DIM : SHADE) : lit ? on : COLOURS + DIM;
		for (int r = 0; r < 5; r++) for (int c = 0; c < tiny[l][0]; c++) if (tiny[l][1 + r] >> (tiny[l][0] - 1 - c) & 1) fill(x + 1 + (RAIL - 1 - tiny[l][0]) / 2 + c, ly + r, 1, 1, v);
	}
	if (!lit) return;

	// the one under the cursor, to be read from afar
	const int size = 30, bx = x - size, by = std::max(y, std::min(y + h - size, top + (at - first) * 6 + 2 - size / 2));
	fill(bx - 2, std::max(y, by - 2), size + 2, std::min(y + h, by + size + 2) - std::max(y, by - 2), on);
	fill(bx, by, size + 1, size, bar);
	const unsigned char *g = font[at ? 'A' + at - 1 : '#'];
	int a = 7, b = 0; // columns in use
	for (int i = 0; i < 8; i++) if (g[i]) { a = std::min(a, i); b = std::max(b, i); }
	const int gx = bx + (size - (b - a + 1) * 3) / 2;
	for (int i = a; i <= b; i++) for (int j = 0; j < 8; j++) if (g[i] >> j & 1) fill(gx + (i - a) * 3, by + 5 + j * 3, 3, 3, on);
}

void FeView::list(const FeState &s, int x, int y, int w, int h, int step, int left, int right)
{
	const int wide = w;
	if (s.rail) w -= RAIL;
	const int lines = h / step, k = s.selected - s.first;
	const auto name = [&](const FeEntry &e)
	{
		std::string n = plain(no_zip(e.name));
		if (e.is_dir && s.home && n[0] == '_') n.erase(0, 1);
		return n;
	};
	const auto tag = [](const FeEntry &e) { return std::string(e.up ? "<UP-DIR>" : e.is_dir && !e.game && !e.tag[0] ? "<DIR>" : plain(e.tag)); };
	const auto room = [&](const FeEntry &e) { int t = (int)tag(e).size(); return (w - left - (t || (s.menu_core && s.games) ? right : 0)) / 8 - (t ? t + 1 : 0); };

	// The selected name is shown in full, on more lines when needed
	std::vector<std::string> full;
	if (k >= 0 && k < s.count) full = wrap(name(s.entry[k]), room(s.entry[k]));
	if ((int)full.size() > lines - 2) full.resize(std::max(1, lines - 2));
	const int extra = std::max(0, (int)full.size() - 1);

	if (top_path != s.path) { top = s.selected - lines / 2; top_path = s.path; }
	// moves only when the cursor reaches an edge
	if (s.selected < top + 1) top = s.selected - 1;
	if (s.selected + extra > top + lines - 2) top = s.selected + extra - lines + 2;
	top = std::max(0, std::min(top, s.total + extra - lines));
	if (s.stripes && s.search != FE_NAMING) for (int i = 0; i < lines && i < s.total + extra; i += 2) fill(x, y + i * step - (step - 8) / 2, wide, step, SHADE);

	if (!s.total)
	{
		std::string m = s.message[0] ? s.message : tr("No files!");
		int ly = y + h / 2 - 4;
		for (size_t p = 0, e; p <= m.size() && s.search != FE_NAMING; p = e + 1)
		{
			e = std::min(m.size(), m.find('\n', p));
			for (auto &l : wrap(plain(m.substr(p, e - p)), (w - 8) / 8)) { text(x + (w - (int)l.size() * 8) / 2, ly, l); ly += 11; }
		}
	}
	for (int row = 0, i = top - s.first; row < lines && i < s.count; i++)
	{
		if (i < 0) { row++; continue; }
		const FeEntry &e = s.entry[i];
		const bool sel = i == k && (!s.search || s.kb < 0);
		const int ly = y + row * step, n = sel ? (int)full.size() : 1, ink = sel ? on : INK;
		if (sel) fill(x, ly - (step - 8) / 2, w, step * n, bar);
		if (sel) for (int j = 0; j < n; j++) text(x + left, ly + j * step, full[j], ink);
		else text(x + left, ly, brief(name(e), room(e)), ink);
		if (e.fav) star(x + left - 8, ly, sel ? on : COLOURS + YELLOW);
		const std::string t = tag(e);
		text(x + w - right - (int)t.size() * 8, ly, t, ink);
		row += n;
	}
	if (s.total > lines) // position in the list
	{
		int th = std::max(6, h * lines / s.total), bx = x + w - 1;
		if (!s.menu_core || !s.games) fill(bx - 1, y, 2, h, PANEL);
		fill(bx, y + (h - th) * top / std::max(1, s.total + extra - lines), 1, th, INK);
	}
	if (s.rail) letters(s, x + w, y, h);
}

static void size_in(const FeImage &m, int w, int h, float pixel, int &cw, int &ch)
{
	const float iw = m.w / pixel, f = std::min(w / iw, (float)h / m.h);
	cw = std::max(1, (int)(iw * f));
	ch = std::max(1, (int)(m.h * f));
}

// The artwork blurred, darker at the bottom, where the letters are; or the plain colour of the console
static void shade(FeImage &m, bool art)
{
	for (int y = 0; y < m.h; y++)
	{
		const float at = (float)y / m.h, dark = std::max(0.f, std::min(1.f, (at - .55f) / .15f));
		const int k = (int)(art ? 166 * (1 - .85f * dark) : 130 - 95 * at);
		uint32_t *d = &m.px[(size_t)y * m.w];
		for (int x = 0; x < m.w; x++) d[x] = (0xFF000000 | (((d[x] & 0xFF00FF) * k >> 8) & 0xFF00FF) | (((d[x] & 0xFF00) * k >> 8) & 0xFF00)) + 0x080000;
	}
}

static void blur(const FeCover &c, int w, int h)
{
	if (c.blur.w == w && c.blur.h == h) return;
	FeImage tiny;
	fe_scale(c.img, tiny, 14, 10);
	fe_scale(tiny, c.blur, w, h);
	shade(c.blur, true);
}

// The console of a game: from the key of its artwork, <covers>/<console>/<name>, for the tag of a list may be something else
static std::string console_of(const std::string &key, const std::string &tag)
{
	const std::string base = key.substr(0, key.find('\n'));
	const size_t n = base.find_last_of('/'), d = n && n != std::string::npos ? base.find_last_of('/', n - 1) : std::string::npos;
	const std::string of = d == std::string::npos ? tag : base.substr(d + 1, n - d - 1);
	return of == "Mame" ? "Arcade" : of;
}

void FeView::prepare(const FeCover &c, const std::string &name, const std::string &system)
{
	if (!c.img.ok()) return;
	int w, h, cw, ch, box_h, play_h;
	float shape, px, py;
	{ std::lock_guard<std::mutex> l(room_lock); w = room.w; box_h = room.box_h; h = room.h; play_h = room.play_h; shape = room.pixel; px = room.px; py = room.py; }
	if (box_h && play_h && !name.empty()) h = play_h - 9 - tell(told(name, system, &c), 0, 0, WIDE - 12, play_h - 60, false); // as play_box() will do it
	if (box_h) blur(c, WIDE, box_h);
	if (!w || !h) return;
	size_in(c.img, w, h, shape, cw, ch);
	fe_scale(c.img, c.scaled, (int)(cw * px), (int)(ch * py));
}

// As large as fits, centred
void FeView::picture(const FeCover &c, int x, int y, int w, int h, bool usual)
{
	int cw, ch;
	size_in(c.img, w, h, pixel, cw, ch);
	if (usual) { std::lock_guard<std::mutex> l(room_lock); room.w = w; room.h = h; room.pixel = pixel; room.px = (float)img_w / cols; room.py = (float)img_h / rows; }
	art.c = &c;
	art.r = { x + (w - cw) / 2, y + (h - ch) / 2, cw, ch };
	fill(art.r.x, art.r.y, cw, ch, ART);
}

static std::string number(int n, const char *many, const char *one)
{
	char b[48];
	snprintf(b, sizeof(b), tr(n == 1 ? one : many), n);
	return plain(b);
}

// The box when the cursor is not on a game: it never disappears, so the layout never changes
void FeView::note(const FeState &s, const FeEntry *e, int x, int y, int w, int h, const FeCover *c, bool wait)
{
	const int chars = w / 8 - 1;
	std::string title, count, hint, more, last;
	if (e && !e->up)
	{
		title = plain(e->name);
		hint = T(e->is_dir ? "Open folder" : "Start");
		if (e->count) hint = number(e->count, "%d games", "%d game"); // they come first
		else if (e->is_dir && e->tag[0]) hint = number(atoi(e->tag), "%d games", "%d game"); // a console
	}
	else
	{
		const std::string path = s.path;
		title = plain(path.substr(path.find_last_of('/') + 1));
		if (title[0] == '_') title.erase(0, 1);
		if (title.empty()) title = plain(s.core);
		const int n = s.total - s.lead;
		bool games = false;
		for (int i = 0; i < s.count && !games; i++) games = s.entry[i].game;
		count = games ? number(n, "%d games", "%d game") : number(n, "%d items", "%d item");
		if (s.search) count.clear();
		else if (e && games)
		{
			hint = "Y      " + T("Favorite"); more = "X      " + T("Options"); last = "Start  " + T("Search");
			const size_t n = std::max(hint.size(), std::max(more.size(), last.size()));
			for (auto *l : { &hint, &more, &last }) l->resize(n, ' ');
		}
		else if (e) hint = T("Back to previous folder");
	}
	std::vector<std::string> t = wrap(title, chars);
	shorten(t, 3, chars);
	const int title_h = (int)t.size() * 9 + 7;
	const int block = title_h + 4 + (count.empty() ? 0 : 12) + (hint.empty() ? 0 : 12) + (more.empty() ? 0 : 20);
	int ly = y + (h - block) / 2;
	if (c || wait) // the console above the text
	{
		ly = y + h - block - 2;
		if (c) picture(*c, x + 4, y + 4, w - 8, ly - y - 8);
	}
	const auto line = [&](const std::string &l, int v) { text(x + (w - (int)l.size() * 8) / 2, ly, l, v); };
	fill(x, ly, w, title_h, bar);
	ly += 4;
	for (auto &l : t) { line(l, on); ly += 9; }
	ly += 7;
	if (!count.empty()) { line(count, INK); ly += 12; }
	line(fit(hint, chars), INK);
	ly += 10;
	line(more, INK);
	ly += 10;
	line(last, INK);
}

// The box of the main menu: artwork, the name in a bar, and the facts. The artwork keeps its
// size, whatever the length of the name
void FeView::game_box(const FeState &s, int x, int y, int w, int h, const FeSide &side, const FeEntry *card)
{
	split = x;
	const int k = s.selected - s.first;
	if (!card && (k < 0 || k >= s.count)) { note(s, nullptr, x, y, w, h); return; }
	const FeEntry &e = card ? *card : s.entry[k];
	const FeCover *c = side.data;
	const bool art_ok = c && c->img.ok(), system = side.key[0] == '!';
	if (!card && (system || (!e.game && !art_ok))) { note(s, &e, x, y, w, h, system && art_ok ? c : nullptr, system && side.pending); return; }

	const std::string console = card || s.search || !strncasecmp(s.path, "_Favorites", 10) ? console_of(side.key, e.tag) : ""; // inside a console it is known
	const int ah = std::max(16, h - 8 - 88);
	if (art_ok) picture(*c, x + 6, y + 5, w - 12, ah);
	else if (c && c->stand && c->stand->img.ok()) picture(*c->stand, x + 6, y + 4, w - 12, ah - 11, false);
	if (!art_ok && (!side.pending || (c && c->stand))) { const std::string t = T(s.getting ? "Downloading..." : "No artwork"); text(x + (w - (int)t.size() * 8) / 2, y + ah - 5, t, COLOURS + DIM); }
	tell(told(e.name, console, c), x + 7, y + ah + 11, w - 12, h - ah - 12, true);
}

// --- What is told of a game: the look of it is only here ---------------------------
static bool has_flag(const std::string &r) { for (auto *i : { "USA", "Japan", "Europe", "Brazil", "France", "Italy", "Germany", "Netherlands", "Spain", "Sweden" }) if (r == i) return true; return false; }

FeView::Told FeView::told(const std::string &name, const std::string &system, const FeCover *c)
{
	Told g;
	const auto fact = [&](const char *label) -> std::string
	{
		if (c) for (auto &i : c->info) if (i.size() > 8 && !i.compare(0, strlen(label), label)) return i.substr(8);
		return "";
	};
	g.name = plain(no_zip(name));
	for (auto *cut : { " (", " [" }) { const size_t n = g.name.find(cut); if (n && n != std::string::npos) g.name.resize(n); }
	std::string genre = plain(tr_list(fact("Genre"), " / ")), players = fact("Players"), region = fact("Region");
	for (auto *cut : { " (", " /", " and ", " with " }) genre = genre.substr(0, genre.find(cut));
	const size_t last = players.find_last_of("0123456789");
	players = last == std::string::npos ? "" : players.substr(0, last + 1) + "P";
	g.labels = { plain(system), fact("Year"), genre, players };
	for (int n = 0; n < 2 && !region.empty(); n++)
	{
		const size_t e = region.find(',');
		const std::string one = region.substr(0, e);
		g.labels.push_back(has_flag(one) ? "\1" + one : plain(T(one.c_str())));
		region = e == std::string::npos ? "" : region.substr(region.find_first_not_of(", ", e));
	}
	g.version = plain(tr_list(fact("Version")));
	g.maker = plain(fact("Maker"));
	std::string day = plain(fact("Last"));
	if (day.rfind(' ') != std::string::npos) day.erase(day.rfind(' ')); // without the year
	g.played = plain(fact("Played"));
	if (!day.empty()) g.played += (g.played.empty() ? "" : ", ") + day;
	return g;
}

int FeView::tell(const Told &g, int x, int y, int w, int most, bool draw)
{
	const int W = COLOURS + WHITE, D = COLOURS + DIM;
	std::vector<std::string> l = wrap(g.name, w / 8);
	shorten(l, 3, w / 8);
	std::vector<std::string> labels;
	for (auto &i : g.labels) if (!i.empty()) labels.push_back((int)i.size() * 8 + 6 > w ? fit(i, (w - 6) / 8) : i);
	const int rows = labels.empty() ? 0 : tags(labels, x, 0, w, false);
	int room = most - (int)l.size() * 10 - rows * 14 - 4 - (g.stars ? 13 : 0);
	const bool played = !g.played.empty() && room >= 10; if (played) room -= 10;
	const bool maker = !g.maker.empty() && room >= 10; if (maker) room -= 10;
	const bool version = !g.version.empty() && room >= 10;
	int at = y;
	for (auto &i : l) { if (draw) for (int turn = 1; turn >= 0; turn--) text(x + turn, at + turn, i, turn ? BLACK : W); at += 10; }
	if (version) { if (draw) small_text(x, at, fit(g.version, w / 6), D); at += 10; }
	at += 4;
	if (rows) { if (draw) tags(labels, x, at, w, true); at += rows * 14; }
	if (g.stars) { if (draw) for (int i = 0; i < 5; i++) star(x + i * 10, at, i < g.stars ? COLOURS + YELLOW : D); at += 13; }
	if (maker) { if (draw) small_text(x, at, fit(g.maker, w / 6), W); at += 10; }
	if (played)
	{
		std::string t = T("Played: ") + g.played;
		if ((int)t.size() > w / 6 && t.rfind(", ") != std::string::npos) t.erase(t.rfind(", ")); // without the day
		if (draw) small_text(x, at, fit(t, w / 6), D);
		at += 10;
	}
	return at - y;
}

// 24 x 12
bool FeView::flag(int x, int y, const std::string &r)
{
	const auto put = [&](int fx, int fy, int w, int h, int c) { fill(x + fx, y + fy, w, h, COLOURS + c); };
	const auto disc = [&](float rx, float ry, int c)
	{
		for (int j = 0; j < 12; j++) for (int i = 0; i < 24; i++)
		{
			const float dx = (i - 11.5f) / rx, dy = (j - 5.5f) / ry;
			if (dx * dx + dy * dy <= 1) put(i, j, 1, 1, c);
		}
	};
	const auto three = [&](bool side, int a, int b, int c)
	{
		put(0, 0, 24, 12, b);
		if (side) { put(0, 0, 8, 12, a); put(16, 0, 8, 12, c); }
		else { put(0, 0, 24, 4, a); put(0, 8, 24, 4, c); }
	};
	if (r == "USA")
	{
		for (int j = 0; j < 12; j++) put(0, j, 24, 1, j & 1 ? WHITE : RED);
		put(0, 0, 11, 7, NAVY);
		for (int j = 1; j < 7; j += 2) for (int i = 1; i < 11; i += 2) put(i, j, 1, 1, WHITE);
	}
	else if (r == "Japan") { put(0, 0, 24, 12, WHITE); disc(4.8f, 3.6f, RED); }
	else if (r == "Europe")
	{
		static const signed char star[12][2] = { {0,-4},{3,-3},{5,-2},{6,0},{5,2},{3,3},{0,4},{-3,3},{-5,2},{-6,0},{-5,-2},{-3,-3} };
		put(0, 0, 24, 12, BLUE);
		for (auto &p : star) put(12 + p[0], 6 + p[1], 1, 1, YELLOW);
	}
	else if (r == "Brazil")
	{
		put(0, 0, 24, 12, GREEN);
		for (int j = 1; j < 11; j++) { const int half = 2 * (j < 6 ? j : 11 - j); put(12 - half, j, half * 2, 1, YELLOW); }
		disc(3.6f, 2.7f, BLUE);
	}
	else if (r == "France") three(true, BLUE, WHITE, RED);
	else if (r == "Italy") three(true, GREEN, WHITE, RED);
	else if (r == "Germany") three(false, NIGHT, RED, YELLOW);
	else if (r == "Netherlands") three(false, RED, WHITE, BLUE);
	else if (r == "Spain") { put(0, 0, 24, 12, YELLOW); put(0, 0, 24, 3, RED); put(0, 9, 24, 3, RED); }
	else if (r == "Sweden") { put(0, 0, 24, 12, BLUE); put(7, 0, 3, 12, YELLOW); put(0, 5, 24, 2, YELLOW); }
	else return false;
	return true;
}

// What is behind the contents of the box: the artwork itself, blurred, or the colour of the console
void FeView::backdrop(int bx, int by, int w, int h, const FeSide &side)
{
	{ std::lock_guard<std::mutex> l(room_lock); room.box_h = h; }
	const bool art_ok = !side.pending && side.data && side.data->img.ok() && side.key[0] != '!';
	if (side.pending && drop.w == w && drop.h == h) return; // the old one stays meanwhile
	const std::string key = (art_ok ? side.key : "") + "," + std::to_string(w) + "," + std::to_string(h) + "," + std::to_string(tint);
	if (key == drop_key) return;
	drop_key = key;
	if (art_ok)
	{
		blur(*side.data, w, h);
		drop = side.data->blur;
	}
	else { drop.resize(w, h); std::fill(drop.px.begin(), drop.px.end(), tint); shade(drop, false); }
	// cells may be the same, their contents are not
	for (int y = std::max(0, by); y < std::min(rows, by + h); y++) memset(&last[(size_t)y * cols + bx], 255, std::min(w, cols - bx));
}

// The box during a game: large artwork, below it the name, the maker, and short facts
void FeView::play_box(const FeState &s, int x, int y, int w, int h, const FeSide &side)
{
	const int k = s.selected - s.first;
	fill(x, y, w, h, TINT);
	fill(x + 1, y + 1, w - 2, h - 2, DROP);
	if (s.search != FE_NAMING && (k < 0 || k >= s.count)) { note(s, nullptr, x, y, w, h); return; }
	const FeEntry &e = s.page || s.search == FE_NAMING ? s.card : s.entry[k];
	const FeCover *c = side.data;
	const bool picture = c && c->img.ok(), system = side.key[0] == '!';
	if (system || (!e.game && !picture)) { note(s, &e, x, y, w, h, system && picture ? c : nullptr, system && side.pending); return; }

	const Told g = told(e.name, console_of(side.key, e.tag), c);
	const int high = tell(g, x + 6, 0, w - 12, h - 60, false), ly = y + h - 3 - high;
	{ std::lock_guard<std::mutex> l(room_lock); room.play_h = h; }
	tell(g, x + 6, ly, w - 12, h - 60, true);
	if (picture) this->picture(*c, x + 4, y + 3, w - 8, ly - y - 6);
	else if (!side.pending) { const std::string t = T(s.getting ? "Downloading..." : "No artwork"); text(x + (w - (int)t.size() * 8) / 2, (y + ly) / 2 - 4, t); }

}

enum { SIGN_LOGO_LARGE = -2, SIGN_LOGO_SMALL };

int FeView::sign(int x, int y, int h, int id, int look)
{
	int w = std::max(1, (int)(h / pixel + .5f));
	if (id == SIGN_LOGO_LARGE) w = (int)ceilf(h / pixel * LOGO_LARGE_W / LOGO_LARGE_H - .01f);
	if (id == SIGN_LOGO_SMALL) w = (int)ceilf(h / pixel * LOGO_SMALL_W / LOGO_SMALL_H - .01f);
	if (x < 0 || y < 0 || x + w > cols || y + h > rows || signs.size() >= 256 - SIGNS) return w;
	signs.push_back({ { x, y, w, h }, id, look });
	fill(x, y, w, h, SIGNS + (int)signs.size() - 1);
	return w;
}

// The cat looks around while something is loading: where its eyes are, and how far they are closed
static const struct { int from, look, lid; } looks[] = {
	{ 0, 0, 0 }, { 600, -3, 0 }, { 640, -6, 0 }, { 680, -9, 0 }, { 1300, -5, 0 }, { 1340, 0, 0 }, { 1380, 5, 0 }, { 1420, 9, 0 }, { 2100, 5, 0 }, { 2140, 0, 0 },
	{ 2600, 0, 6 }, { 2640, 0, 12 }, { 2680, 0, 16 }, { 2760, 0, 8 }, { 2800, 0, 0 }, { 2950, 0, 6 }, { 2990, 0, 12 }, { 3030, 0, 16 }, { 3110, 0, 8 }, { 3150, 0, 0 } };
enum { FE_LOOKS = sizeof(looks) / sizeof(looks[0]), FE_LOOK_MS = 4200 };

template<class T> static void cat_eyes(const T &l, unsigned char *out)
{
	const int n = FE_CAT, eye[2] = { 40, 87 }, brow = 56, low = 72; // the middle of both, the edge above and the lowest line in them
	memcpy(out, fe_cat[0], n * n / 2);
	const auto put = [&](int x, int y, int v) { unsigned char &c = out[(y * n + x) / 2]; c = x & 1 ? (c & 0xF0) | v : (c & 15) | v << 4; };
	const auto get = [&](int x, int y) { return out[(y * n + x) / 2] >> (x & 1 ? 0 : 4) & 15; };
	for (int e : eye)
	{
		for (int y = brow; y < brow + 7; y++) for (int x = e - 8; x <= e + 8; x++) put(x, y, 0);
		for (int y = brow; y < low; y++)
		{
			int a = e, b = e; // as far as the frame of the glasses
			while (a > 0 && !get(a - 1, y)) a--;
			while (b < n - 1 && !get(b + 1, y)) b++;
			if (get(e, y)) continue;
			for (int x = a; x <= b; x++)
			{
				const float dx = x - e - .5f - l.look, dy = y - brow + 1.f, d = 7 - sqrtf(dx * dx + dy * dy);
				if (y < brow + l.lid || d >= 1) put(x, y, 15);
				else if (d > 0) put(x, y, (int)(d * 15));
			}
		}
	}
}

enum { SIGN_BUTTON = 300 }; // and the place of its name in this list
static std::vector<std::string> buttons;

enum { SIGN_BALL = 200 }; // green, with a white arrow: there is a newer version

const uint8_t *FeView::ink_of(int id, int w, int h)
{
	for (auto &i : inks) if (i.id == id && i.w == w && i.h == h) return i.px.data();
	if (inks.size() >= 64) inks.clear();
	inks.push_back({ id, w, h, std::vector<uint8_t>((size_t)w * h) });
	std::vector<uint8_t> &ink = inks.back().px;
	if (id == SIGN_BALL) // up to 100 how much of the ball, from 100 on how much of the arrow
	{
		for (int j = 0; j < h; j++) for (int i = 0; i < w; i++)
		{
			int ball = 0, arrow = 0;
			for (int b = 0; b < 8; b++) for (int a = 0; a < 8; a++)
			{
				const float u = (i + (a + .5f) / 8) / w * 2 - 1, v = (j + (b + .5f) / 8) / h * 2 - 1, side = u < 0 ? -u : u;
				if (u * u + v * v > 1) continue;
				ball++;
				if ((side < .13f && v > -.62f && v < .2f) || (v > -.05f && v < .5f && side < .5f - v)) arrow++;
			}
			ink[(size_t)j * w + i] = arrow ? 100 + arrow * 100 / 64 : ball * 100 / 64;
		}
		return ink.data();
	}
	if (id >= SIGN_BUTTON) // a round piece, the letters cut out of it
	{
		std::vector<uint16_t> c;
		uint16_t of[8], used = 0;
		for (unsigned char ch : buttons[id - SIGN_BUTTON]) { columns(ch, of); c.insert(c.end(), of, of + 8); }
		while (!c.empty() && !c.back()) c.pop_back();
		while (!c.empty() && !c[0]) c.erase(c.begin());
		for (auto i : c) used |= i;
		int from = 0, to = 15;
		while (from < 15 && !(used >> from & 1)) from++;
		while (to > from && !(used >> to & 1)) to--;
		const float du = mixed ? broad / 4.f : std::max(1, img_w / cols), dv = mixed ? mixed / 4.f : std::max(1, img_h / rows);
		const float ry = h / 2.f, aspect = pixel * dv / du; // of a pixel of the page
		const float r = std::min(w / 2.f, ry / aspect);
		const int ox = (int)((w - c.size() * du) / 2), oy = (int)((h - (to - from + 1) * dv) / 2);
		for (int j = 0; j < h; j++) for (int i = 0; i < w; i++)
		{
			int in = 0;
			for (int b = 0; b < 8; b++) for (int a = 0; a < 8; a++)
			{
				const float px = i + (a + .5f) / 8, dx = px < r ? r - px : px > w - r ? px - (w - r) : 0, dy = j + (b + .5f) / 8 - ry, u = dx / r, q = dy / ry, d = sqrtf(u * u + q * q);
				const float cx = (px - ox) / du, cy = (j + (b + .5f) / 8 - oy) / dv;
				const bool letter = cx >= 0 && cx < c.size() && cy >= 0 && cy < to - from + 1 && (c[(int)cx] >> (from + (int)cy) & 1);
				if (d <= 1 && !letter) in++;
			}
			ink[(size_t)j * w + i] = in * 255 / 64;
		}
		return ink.data();
	}
	const int n = id == SIGN_LOGO_LARGE ? (int)LOGO_LARGE_W : id == SIGN_LOGO_SMALL ? (int)LOGO_SMALL_W : id >= SIGN_CAT ? (int)FE_CAT : FE_SIGN, high = id == SIGN_LOGO_LARGE ? (int)LOGO_LARGE_H : id == SIGN_LOGO_SMALL ? (int)LOGO_SMALL_H : n;
	unsigned char moved[FE_CAT * FE_CAT / 2];
	const unsigned char *m = id == SIGN_LOGO_LARGE ? fe_logo_large : id == SIGN_LOGO_SMALL ? fe_logo_small : id == SIGN_CAT ? fe_cat[0] : id > SIGN_CAT ? moved : fe_signs[id];
	if (id > SIGN_CAT) cat_eyes(looks[id - SIGN_CAT - 1], moved);
	// the share of every pixel that is covered
	for (int j = 0; j < h; j++) for (int i = 0; i < w; i++)
	{
		const float x0 = (float)i * n / w, x1 = (float)(i + 1) * n / w, y0 = (float)j * high / h, y1 = (float)(j + 1) * high / h;
		float sum = 0;
		for (int y = (int)y0; y < high && y < y1; y++) for (int x = (int)x0; x < n && x < x1; x++)
		{
			const float a = (std::min(x + 1.f, x1) - std::max((float)x, x0)) * (std::min(y + 1.f, y1) - std::max((float)y, y0));
			sum += a * (m[(y * n + x) / 2] >> (x & 1 ? 0 : 4) & 15);
		}
		ink[(size_t)j * w + i] = (uint8_t)std::min(255.f, sum * 17 / ((x1 - x0) * (y1 - y0)) + .5f);
	}
	return ink.data();
}

// The small letters of the header. The signs of the stock font stay as they are
static bool is_small(unsigned char ch) { return (ch >= 32 && ch < 127) || ch >= 0xC0; }

static int small_width(const std::string &s)
{
	int n = 0;
	for (unsigned char ch : s) n += is_small(ch) ? 6 : 8;
	return n;
}

void FeView::small_text(int x, int y, const std::string &s, int v)
{
	for (unsigned char ch : s)
	{
		if (!is_small(ch)) { text(x, y, std::string(1, ch), v); x += 8; continue; }
		unsigned char c[5];
		memcpy(c, fe_small[(ch < 127 ? ch : base[ch - 0xC0]) - 32], 5);
		if (ch >= 0xE0) switch (marks[ch & 31]) // no room for them on capitals
		{
		case '`': c[1] |= 1; c[2] |= 2; break;
		case '\'': c[3] |= 1; c[2] |= 2; break;
		case '^': c[2] |= 1; c[1] |= 2; c[3] |= 2; break;
		case '~': c[2] |= 1; c[4] |= 1; c[1] |= 2; c[3] |= 2; break;
		case '"': c[1] |= 1; c[3] |= 1; break;
		case 'o': c[2] |= 1; break;
		case ',': c[2] |= 128; break;
		}
		if (x >= 0 && x + 5 <= cols && y >= 0 && y + 8 <= rows)
			for (int i = 0; i < 5; i++) for (int b = 0; b < 8; b++) if (c[i] >> b & 1) now[(size_t)(y + b) * cols + x + i] = v;
		x += 6;
	}
}

// Signs of the bar on top, a byte for each row, the highest bit is on the left
enum { NO_PIC, PIC_NET, PIC_CARD, PIC_DAY, PIC_CLOCK, PIC_CABLE, PIC_WIFI };
static const unsigned char top_pics[][8] =
{
	{},
	{ 0x18, 0x18, 0x18, 0x7E, 0x42, 0xDB, 0xDB, 0x00 },
	{ 0x7C, 0x56, 0x56, 0x7E, 0x7E, 0x7E, 0x7E, 0x00 },
	{ 0x42, 0xFF, 0xFF, 0x81, 0xA9, 0x81, 0xFF, 0x00 },
	{ 0x3C, 0x42, 0x91, 0x91, 0x9D, 0x42, 0x3C, 0x00 },
	{ 0x38, 0x38, 0x10, 0xFE, 0x44, 0xEE, 0xEE, 0x00 },
	{ 0x7C, 0x82, 0x38, 0x44, 0x10, 0x28, 0x10, 0x00 },
};

// The bar on top: name, address, room on the card, icons, date and time. The name stands on a light piece
// and the others on the ground of the menu, or all of it is light with dark capsules
void FeView::header(const FeState &s, int x, int y, int w, int h, bool wide)
{
	const int ty = y + (h - 8) / 2;
	const std::string who = wide ? "MiSTer Hi" : "MiSTer";
	const int cat = wide ? std::max(1, (int)(9 / pixel + .5f)) + 5 : 0;
	int end = x + 12 + cat + (int)who.size() * 8;
	const bool logo = wide && line >= 3; // on less lines the cat and its name are easier to read
	fill(x, y, w, h, s.top ? INK : PANEL);
	if (!s.top) fill(x, y, end - x, h, INK);
	if (logo) // the size in which a pixel of the drawing is one of the screen, for 720 and 1080 lines
	{
		const int high = line % 3 ? 12 : 10;
		end = x + 12 + sign(x + 6, y + (h - high) / 2, high, line % 3 ? SIGN_LOGO_LARGE : SIGN_LOGO_SMALL, ON_INK);
	}
	else
	{
		if (wide) sign(x + 6, ty - 1, 9, SIGN_CAT, ON_INK); // as high as the name
		text(x + 6 + cat, ty, who, PANEL);
	}

	// " MiSTer", up to four icons, date, time
	std::string net, icons, date, clock;
	if (!strncmp(s.status, " MiSTer ", 8)) for (const char *c = s.status + 8; *c; c++)
	{
		const unsigned char ch = *c;
		if (ch == 0x1c || ch == 0x1d) net += *c;
		else if (ch < 32 || ch > 127) icons += *c;
		else if (ch != ' ' || !date.empty()) date += *c;
	}
	while (!date.empty() && date.back() == ' ') date.pop_back();
	const size_t gap = date.find_last_of(' ');
	if (gap != std::string::npos)
	{
		clock = date.substr(gap + 1);
		date.resize(date.find_last_not_of(' ', gap) + 1);
		// the menu cuts the day of the week to two letters
		for (auto *day : { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" })
			if (date.size() > 3 && !date.compare(date.size() - 3, 3, std::string(" ") + day[0] + day[1])) { date.replace(date.size() - 2, 2, T(day)); break; }
		if (fe_language() == FE_PORTUGUESE && date.size() == 10) date = date.substr(7) + date.substr(3, 4) + T(date.substr(0, 3).c_str()); // Ter 22 Dez
	}

	struct Item { std::string label, t; bool low; int pic; }; // the label is less important than the text
	std::vector<Item> items;
	if (!wide || s.no_ip) icons = net + icons;
	else if (s.ip[0]) items.push_back({ s.top_signs ? "" : "IP", s.ip, false, PIC_NET });
	else items.push_back({ "", T("No network"), false, NO_PIC });
	const std::string space = wide ? s.space : ""; // "SD 5.1GB"
	const size_t unit = space.find(' ');
	if (unit != std::string::npos) items.push_back({ s.top_signs ? "" : space.substr(0, unit), space.substr(unit + 1), s.space_low != 0, PIC_CARD });
	if (!icons.empty()) items.push_back({ "", icons, false, NO_PIC });
	if (date.size() == 10) // with the day of the week
	{
		if (fe_language() == FE_PORTUGUESE) items.push_back({ date.substr(0, 3), date.substr(4), false, PIC_DAY });
		else items.push_back({ date.substr(7), date.substr(0, 6), false, PIC_DAY });
	}
	else if (!date.empty()) items.push_back({ "", date, false, PIC_DAY });
	if (!clock.empty()) items.push_back({ "", clock.substr(0, 5), false, PIC_CLOCK });
	if (items.empty()) return;

	const int n = (int)items.size(), from = s.top ? end : end + 2, edge = s.top ? 4 : 0, least = s.top ? 2 : 5;
	const auto wide_of = [&](const Item &i) { return 2 * edge + (s.top_signs && i.pic ? 11 : 0) + small_width(i.t) + (i.label.empty() ? 0 : small_width(i.label) + 4); };
	const auto left_over = [&] { int r = x + w - 6 - from; for (auto &i : items) r -= wide_of(i); return r; };
	if (left_over() < least * n) for (auto &i : items) if (i.label != "SD" && i.label != "USB") i.label.clear();
	if (left_over() < least * n) for (auto &i : items) i.label.clear();
	if (left_over() < least * n) for (auto &i : items) if (i.pic == PIC_DAY || i.pic == PIC_CLOCK) i.pic = NO_PIC; // these explain themselves
	const int room = std::max(0, left_over());
	int left = from;
	for (int i = 0; i < n; i++)
	{
		const Item &c = items[i];
		left += room * (i + 1) / n - room * i / n;
		int tx = left + edge, ink = c.low ? COLOURS + YELLOW : INK, soft = c.low ? ink : COLOURS + DIM;
		if (s.top)
		{
			const int ground = c.low ? COLOURS + YELLOW : PANEL, cw = wide_of(c);
			fill(left, y + 2, cw, h - 4, ground);
			fill(left + 1, y + 1, cw - 2, h - 2, ground); // round corners
			if (c.low) ink = soft = COLOURS + NIGHT;
		}
		if (s.top_signs && c.pic)
		{
			const int pic = c.pic == PIC_NET && !net.empty() ? net[0] == 0x1c ? PIC_CABLE : PIC_WIFI : c.pic; // not from the font: some have other signs there
			for (int b = 0; b < 8; b++) for (int k = 0; k < 8; k++) if (top_pics[pic][b] >> (7 - k) & 1) fill(tx + k, ty + b, 1, 1, ink);
			tx += 11;
		}
		if (!c.label.empty())
		{
			small_text(tx, ty, c.label, soft);
			tx += small_width(c.label) + 4;
		}
		small_text(tx, ty, c.t, ink);
		left += wide_of(c);
	}
}

static const int FOOT = 15;

// What the buttons do on this screen, the ones to leave out first at the end
std::vector<FeView::Key> FeView::keys(const FeState &s, const FeSide &side, bool stock)
{
	std::vector<Key> k;
	if (stock) return { { "A", "OK" }, { "B", "Back" } };
	const bool root = s.menu_core && !s.path[0] && !s.page && !s.search && !s.shots;
	const int at = s.selected - s.first;
	const FeEntry *e = at >= 0 && at < s.count ? &s.entry[at] : nullptr;
	if (root && s.extra >= 0) e = s.card.game ? &s.card : nullptr;
	const bool day = root && s.extra == FE_DAY && s.day.text[0];
	if (day && s.day.reading) return { { "A", "Play" }, { "\x12\x13", "Scroll" }, { "X", "Close" }, { "B", "Back" } };
	const char *x = day ? "Synopsis" : "Options"; // what is there besides the favorites and collections
	if (e && side.data && !day) for (auto &i : side.data->info)
	{
		if (!i.compare(0, 5, "Story")) x = "Synopsis";
		else if (!i.compare(0, 6, "Manual") && *x == 'O') x = "Manual";
	}
	if (s.asking) return { { "X", "Yes" }, { "B", "No" } };
	if (s.shots) return { { "A", "Enlarge" }, { "X", "Delete" }, { "Start", "Search" }, { "B", "Back" } };
	if (root && s.extra == FE_SETTINGS && s.set_group != FE_SET_CLOSED) return { { "A", "Choose" }, { "B", "Back" } };
	if (s.page) return { { "A", "Choose" }, { "B", "Back" } };
	if (s.search == FE_NAMING) return { { "A", "Choose" }, { "Y", "Erase" }, { "Start", "OK" }, { "B", "Back" } };
	if (s.search == FE_FILTERING && s.kb >= 0) return { { "A", "List" }, { "X", "Clear" }, { "Y", "This row" }, { "Start", "Search" }, { "B", "Back" } };
	if (s.search == FE_SEARCHING && s.kb >= 0) return { { "A", "Choose" }, { "Y", "Erase" }, { "Start", s.hint[0] ? "In all" : "List" }, { "B", "Back" } };
	const bool game = e && e->game && !e->up;
	k.push_back({ "A", game ? "Play" : "Open" });
	if (game) { k.push_back({ "X", x }); k.push_back({ "Y", "Favorite" }); }
	if (s.home || s.games || s.search) k.push_back({ "Start", s.search == FE_SEARCHING ? s.hint[0] ? "In all" : "Keyboard" : "Search" });
	if (!root) k.push_back({ "B", "Back" });
	else k.push_back({ "L R", "Tabs" });
	return k;
}

int FeView::button(int x, int y, const std::string &name, bool draw)
{
	const int h = 11, w = name.size() == 1 ? std::max(1, (int)(h / pixel + .5f)) : (int)name.size() * 8 + 6;
	if (!draw || x < 0 || y < 0 || x + w > cols || y + h > rows || signs.size() >= 256 - SIGNS) return w;
	size_t i = std::find(buttons.begin(), buttons.end(), name) - buttons.begin();
	if (i == buttons.size()) buttons.push_back(name);
	signs.push_back({ { x, y, w, h }, SIGN_BUTTON + (int)i, ON_PANEL });
	fill(x, y, w, h, SIGNS + (int)signs.size() - 1);
	return w;
}

void FeView::footer(const std::vector<Key> &k, int x, int y, int w)
{
	const auto wide = [&](const std::string &key, int at, bool draw) // "L R" are two of them
	{
		int o = 0;
		for (size_t a = 0, e; a < key.size(); a = e + 1) { e = std::min(key.find(' ', a), key.size()); if (o) o += 2; o += button(at + o, y, key.substr(a, e - a), draw); }
		return o;
	};
	std::vector<std::string> t;
	int all = 0;
	for (auto &i : k) { t.push_back(plain(tr(i.does))); all += wide(i.key, 0, false) + (int)t.back().size() * 8 + 4; }
	const int n = (int)k.size(), gap = n > 1 ? std::max(3, std::min(40, (w - 8 - all) / (n - 1))) : 0;
	int kx = x + 4;
	for (int i = 0; i < n; i++)
	{
		const int kw = wide(k[i].key, 0, false), tw = (int)t[i].size() * 8;
		if (kx + kw + 4 + tw > x + w) break;
		wide(k[i].key, kx, true);
		text(kx + kw + 4, y + 2, t[i]);
		kx += kw + 4 + tw + gap;
	}
}

// Lists of games: on the left with a title and the position, on the right the box
void FeView::games_menu(const FeState &s, int x, int y, int w, int h, const FeSide &side)
{
	const int box = BOX - 4 * s.narrow, lw = w - box - 5, step = 11;
	int top = 13;
	if (s.search) top = above(s, x, y, lw);
	else
	{
		const std::string path = s.path;
		std::string title = plain(s.asking ? s.hint : path.substr(path.find_last_of('/') + 1)), count;
		if (title[0] == '_') title.erase(0, 1);
		const int n = s.total - s.lead, at = s.selected - s.lead + 1;
		if (n > 0) count = (at > 0 ? std::to_string(at) + " / " : "") + std::to_string(n);
		fill(x, y, lw, top, bar);
		text(x + 8, y + 3, brief(title, (lw - 24) / 8 - (int)count.size()), on);
		text(x + lw - 8 - (int)count.size() * 8, y + 3, count, on);
	}
	top += 3;
	const int lines = (h - top) / step;
	list(s, x, y + top, lw, lines * step, step, 10, 8);
	fill(x + lw + 1, y, 1, h, INK);
	game_box(s, x + w - box, y, box, h, side, s.search == FE_NAMING ? &s.card : nullptr);
}

// Lists that do not hold games: on the right the game they are about, or an explanation
void FeView::page(const FeState &s, int x, int y, int w, int h, const FeSide &side)
{
	const int box = BOX - 4 * s.narrow, lw = w - box - 5, step = 12;
	fill(x, y, lw, 13, bar);
	text(x + 8, y + 3, brief(plain(s.path), lw / 8 - 2), on);
	const int lines = (h - 18) / step;
	list(s, x, y + 18, lw, lines * step, step, 10, 8);
	fill(x + lw + 1, y, 1, h, INK);
	const int bx = x + w - box, below = y + 18 + s.total * step + 6;
	if (s.page == 2) about(s, x, below, lw, y + h - below);
	if (s.card.game) { game_box(s, bx, y, box, h, side, &s.card); return; }
	int ly = y + 8;
	const std::string t = s.help;
	for (size_t p = 0, e; p < t.size() && ly + 8 <= y + h; p = e + 1)
	{
		e = std::min(t.size(), t.find('\n', p));
		const std::string part = plain(t.substr(p + (t[p] == '\t'), e - p - (t[p] == '\t')));
		if (t[p] == '\t') { text(bx + 6, ly, brief(part, (box - 10) / 8), COLOURS + DIM); ly += 11; continue; }
		for (auto &l : wrap(part, (box - 10) / 8)) { if (ly + 8 <= y + h) text(bx + 6, ly, l); ly += part.empty() ? 6 : 11; }
	}
}

// A screenshot on the whole screen
void FeView::whole(const FeState &s, const FeSide &side)
{
	fill(0, 0, cols, rows, BLACK);
	const int k = s.selected - s.first;
	if (k < 0 || k >= s.count) return;
	if (side.data && side.data->img.ok()) picture(*side.data, 0, 0, cols, rows - 14, false);
	std::string at = std::to_string(s.selected + 1) + " / " + std::to_string(s.total);
	if (s.hint[0]) at = plain(s.hint) + "   " + at;
	std::string t = brief(plain(s.entry[k].name), cols / 8 - 5 - (int)at.size());
	text(8, rows - 11, t, COLOURS + WHITE);
	text(cols - 8 - (int)at.size() * 8, rows - 11, at, COLOURS + DIM);
}

static std::string upper(std::string n)
{
	for (auto &c : n) c = (c >= 'a' && c <= 'z') || (unsigned char)c >= 0xE0 ? c - 32 : c;
	return n;
}

// The tabs of the main menu, 13 high, between the buttons that turn them
void FeView::tabs(int x, int y, int w, int at)
{
	static const char *names[FE_TABS] = { "Systems", "Library", "MiSTer" };
	const int from = x + 24, each = (w - 48) / FE_TABS;
	const int to = from + each * FE_TABS, right = x + w - to;
	const unsigned most = 160;
	if (!clock || !slide.seen) { slide.to = at; slide.from = slide.now = at; slide.since = at_ms - most; }
	else if (slide.to != at) { slide.from = slide.now; slide.to = at; slide.since = at_ms - 30; }
	const float gone = clock ? std::min(1.f, (at_ms - slide.since) / (float)most) : 1;
	slide.now = slide.from + (slide.to - slide.from) * gone * gone * (3 - 2 * gone);
	if (gone < 1) soon(beat ? 1 : 16);
	slide.drawn = true;
	slide.row = y + 12;
	const int lit = from + (int)(slide.now * each + .5f);
	fill(x, y - 2, 24, 14, BLACK); // all the room beside the tabs, up to the bar on top
	fill(to, y - 2, right, 14, BLACK);
	text(x + 8, y + 2, "L", INK);
	text(to + (right - 8) / 2, y + 2, "R", INK);
	for (int i = 0; i < FE_TABS; i++)
	{
		const std::string n = upper(T(names[i]));
		const int edge = from + i * each;
		if (i && (edge < lit || edge > lit + each)) fill(edge, y - 2, 1, 14, INK); // the chosen one has its own edges
		text(edge + (each - (int)n.size() * 8) / 2, y + 2, n, INK);
	}
	for (int j = std::max(0, y); j < std::min(rows, y + 12); j++) for (int i = lit; i < lit + each; i++) // the other way round
	{
		uint8_t &p = now[(size_t)j * cols + i];
		p = p == INK ? PANEL : INK;
	}
	fill(x, y + 12, w, 1, INK);
}

// Name of a group with a line behind it
void FeView::heading(int x, int y, int w, const std::string &t)
{
	const std::string n = upper(plain(t));
	text(x + 2, y + 1, n, COLOURS + DIM);
	const int from = 6 + (int)n.size() * 8;
	fill(x + from, y + 5, w - from - 4, 1, COLOURS + DIM);
}

static const struct { const char *name; int sign; } set_groups[FE_SETS] =
	{ { "Sound", SIGN_SOUND }, { "Appearance", SIGN_LOOK }, { "Top of the menu", SIGN_TOP }, { "Games", SIGN_CONSOLE }, { "Controllers", SIGN_ARCADE }, { "System", SIGN_COMPUTER } };

// The groups of the settings, in the place of the folders
void FeView::groups(const FeState &s, int x, int y, int w, int h)
{
	heading(x, y, w, tr("Settings"));
	const int top = y + 12, step = std::min(17, (h - 24) / (FE_SETS + 1));
	for (int i = FE_SET_BACK; i < FE_SETS; i++)
	{
		const int yy = top + (i + 1) * step, high = step - 1, size = std::min({ 10, high - 1, (int)(13 * pixel) });
		const bool here = i == s.set_group, lit = here && s.row_at < 0;
		if (here) fill(x, yy, w, high, INK);
		if (here && !lit) fill(x + 1, yy + 1, w - 2, high - 2, SHADE); // the cursor is on the right
		const int c = lit ? PANEL : INK, ty = yy + (high - 8) / 2;
		if (i == FE_SET_BACK) { text(x + 8, ty, "< " + T("Back"), c); continue; }
		if (!s.no_icons) sign(x + (s.narrow > 2 ? 3 : 5), yy + (high - size) / 2, size, set_groups[i].sign, lit ? ON_INK : ON_SIDE);
		text(x + (s.no_icons ? 8 : s.narrow > 2 ? 19 : 22), ty, fit(T(set_groups[i].name), (w - 24) / 8), c);
	}
	small_text(x + 4, y + h - 9, s.version, COLOURS + DIM);
}

// The settings of a group, or what groups there are while they are not open
void FeView::settings(const FeState &s, int x, int y, int w, int h)
{
	const int step = 16;
	const std::vector<std::string> note = wrap(plain(s.note), (w - 6) / 8);
	const int lines = std::max(3, std::min((h - 21 - std::max(s.rows, 1) * step) / 9, (int)note.size())); // of the explanation: three, or more if the settings leave room
	if (s.set_group >= 0) heading(x, y, w, tr(set_groups[s.set_group].name));
	else for (int i = 0; i < FE_SETS; i++)
	{
		if (!s.no_icons) sign(x + 6, y + 2 + i * step, 10, set_groups[i].sign, ON_PANEL);
		text(x + (s.no_icons ? 8 : 23), y + 3 + i * step, T(set_groups[i].name));
	}
	const int end = y + h - 4 - lines * 9;
	int ly = y + 13;
	for (int i = 0; i < s.rows && s.set_group >= 0 && ly + step <= end; i++)
	{
		const auto &r = s.row[i];
		const bool sel = i == s.row_at;
		const int c = sel ? PANEL : INK, ty = ly + (step - 8) / 2, right = x + w - 8;
		if (sel) fill(x, ly, w, step, INK);
		// the value in small letters where the two do not fit, and the name, too, if that is not enough
		const int name_n = (int)plain(r.name).size(), value_n = r.kind == FE_ROW_VALUE || r.kind == FE_ROW_TEXT ? (int)plain(r.value).size() : 0;
		const bool value_small = value_n && x + 8 + (name_n + 1 + value_n) * 8 > right, name_small = value_small && x + 8 + (name_n + 1) * 8 + value_n * 6 > right;
		const int name_end = x + 8 + (name_n + 1) * (name_small ? 6 : 8);
		if (name_small) small_text(x + 8, ty, plain(r.name), c); else text(x + 8, ty, plain(r.name), c);
		if (r.kind == FE_ROW_OPENS) text(right - 8, ty, "\x16", c);
		else if (r.kind == FE_ROW_LEVEL)
		{
			const int bar_w = s.narrow > 2 ? 9 : 11;
			for (int v = 0; v < 8; v++)
			{
				const int vx = right - (8 - v) * bar_w + 2;
				fill(vx, ty, bar_w - 2, 7, c);
				if (v >= r.value[0]) fill(vx + 1, ty + 1, bar_w - 4, 5, sel ? INK : PANEL);
			}
			text(right - 8 * bar_w - 4 - r.value[1] * 8, ty, std::string(r.value[1], '+'), c);
		}
		else if (r.kind == FE_ROW_SPACE)
		{
			const std::string v = plain(r.value + 1);
			const int from = x + 8 + ((int)plain(r.name).size() + 1) * 8, bw = std::max(12, std::min(62, right - (int)v.size() * 8 - 8 - from)), bx = right - (int)v.size() * 8 - 8 - bw, used = std::max(0, std::min(100, r.value[0] - 1));
			text(right - (int)v.size() * 8, ty, v, c);
			fill(bx, ty, bw, 7, c);
			fill(bx + 1 + used * (bw - 2) / 100, ty + 1, bw - 2 - used * (bw - 2) / 100, 5, sel ? INK : PANEL);
		}
		else
		{
			std::string v = plain(r.value);
			const int letter = value_small ? 6 : 8;
			if (sel && r.kind == FE_ROW_VALUE && name_end + ((int)v.size() + 4) * letter <= right) v = "< " + v + " >";
			if (value_small) small_text(right - (int)v.size() * 6, ty, v, c); else text(right - (int)v.size() * 8, ty, v, c);
		}
		ly += step;
	}
	if (!s.note[0]) return;
	fill(x + 2, end, w - 6, 1, COLOURS + DIM);
	for (int i = 0; i < lines && i < (int)note.size(); i++) text(x + 2, end + 4 + i * 9, note[i], COLOURS + DIM);
}

// The folders have the names the player gave them
// Where the cover stands on the stage, in pixels of the screen. Without one: no width
static FeRect cover_at(const FeCover *c, int w, int h, float shape)
{
	const FeImage *m = !c || c->art ? nullptr : c->front && c->front->img.ok() ? &c->front->img : c->box && c->img.ok() ? &c->img : nullptr;
	const int mx = w * 8 / 271, my = h * 8 / 194;
	if (!m) return { mx, h - my, 0, 0 };
	float ch = h * 104 / 194.f, cw = ch * m->w / m->h / shape;
	const float most = w * .42f;
	if (cw > most) { ch *= most / cw; cw = most; }
	const int iw = std::max(1, (int)(cw + .5f)), ih = std::max(1, (int)(ch + .5f));
	return { mx, h - my - ih, iw, ih };
}

static uint32_t times(uint32_t p, int k) // k of 256
{
	uint32_t o = 0xFF000000;
	for (int c = 0; c < 24; c += 8) o |= std::min<uint32_t>(255, (p >> c & 255) * k >> 8) << c;
	return o;
}

// The screen of the game over the whole stage with its cover in front. The dots of the game stay whole, with the
// lines of a television, and it goes black where the letters are
static void beside(const FeCover &c, int w, int h, float shape)
{
	FeImage &o = c.scaled, tiny, part;
	const FeImage &m = c.img;
	const int seen = h * 4 / 5; // below it is black
	o.resize(w, h);
	if (c.box)
	{
		fe_scale(m, tiny, 14, 10);
		fe_scale(tiny, o, w, h);
		for (auto &p : o.px) p = times(p, 110);
	}
	else
	{
		const bool wide = m.w >= 480 && m.h <= 288; // dots half as wide as high
		const bool dots = m.w <= 448 && m.h <= 448;
		int k = 1, sw, sh;
		if (wide)
		{
			k = std::max(1, (seen + m.h - 1) / m.h);
			while (m.h * k * 4 / 3 < w) k++;
			sw = m.h * k * 4 / 3; sh = m.h * k;
			fe_scale(m, part, sw, m.h);
		}
		else if (dots)
		{
			k = std::max((w + m.w - 1) / m.w, (seen + m.h - 1) / m.h);
			sw = m.w * k; sh = m.h * k;
		}
		else
		{
			sw = w; sh = std::max(1, (int)((int64_t)w * m.h / m.w));
			if (sh < seen) { sh = seen; sw = std::max(w, (int)((int64_t)seen * m.w / m.h)); }
			fe_scale(m, part, sw, sh);
		}
		const FeImage &from = wide || !dots ? part : m;
		const int each = wide || dots ? k : std::max(1, (sh + 120) / 240), x0 = (sw - w) / 2, y0 = std::max(0, sh - seen), rows = wide || dots ? k : 1, across = dots && !wide ? k : 1;
		std::vector<int> at(w);
		for (int x = 0; x < w; x++) at[x] = (x + x0) / across;
		for (int y = 0; y < h; y++)
		{
			uint32_t *d = &o.px[(size_t)y * w];
			const int sy = y + y0;
			if (sy >= sh) { std::fill(d, d + w, 0xFF000000); continue; }
			const uint32_t *s = &from.px[(size_t)(sy / rows) * from.w];
			const int light = each < 2 ? 256 : sy % each == each - 1 ? 195 : 281;
			for (int x = 0; x < w; x++) d[x] = times(s[at[x]], light);
		}
	}
	for (int y = h * 3 / 5; y < h; y++)
	{
		float q = std::min(1.f, (y - h * .6f) / (h * .2f));
		q = std::max(0.f, q); q = q * q * (3 - 2 * q);
		const int k = (int)(256 * (1 - q));
		uint32_t *d = &o.px[(size_t)y * w];
		for (int x = 0; x < w; x++) d[x] = times(d[x], k);
	}
	if (c.deep) for (auto &p : o.px) p = times(p, c.box ? 230 : 112);
	const FeRect r = cover_at(&c, w, h, shape);
	if (!r.w) return;
	const int drop = std::max(1, w / 80);
	for (int y = r.y + drop; y < std::min(h, r.y + r.h + drop); y++) for (int x = r.x + drop; x < std::min(w, r.x + r.w + drop); x++) { uint32_t &p = o.px[(size_t)y * w + x]; p = times(p, 128); }
	fe_scale(c.box ? m : c.front->img, part, r.w, r.h);
	for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++)
	{
		const uint32_t p = part.px[(size_t)y * r.w + x], under = o.px[(size_t)(y + r.y) * w + x + r.x], k = p >> 24;
		uint32_t q = p;
		if (k < 255) { q = 0; for (int i = 0; i < 24; i += 8) q |= ((p >> i & 255) * k + (under >> i & 255) * (255 - k)) / 255 << i; }
		o.px[(size_t)(y + r.y) * w + x + r.x] = times(q, w > 500 && (x < 3 || y < 2) ? 333 : 256);
	}
}

static void scene(const FeCover &c, int w, int h, float shape)
{
	if (c.scaled.w == w && c.scaled.h == h) return;
	if (!c.art) { beside(c, w, h, shape); return; }
	// A painting over the whole stage, going black where the letters are. One that is higher than
	// wide is seen in full in front of its own colours
	const FeImage &m = c.img;
	const bool whole = m.w < m.h;
	FeImage &o = c.scaled, part;
	if (whole)
	{
		FeImage tiny;
		fe_scale(m, tiny, 14, 10);
		fe_scale(tiny, o, w, h);
		for (auto &p : o.px) p = 0xFF000000 | (p >> 2 & 0x3F3F3F); // transparent ones are black
		const int ph = h * 3 / 4, pw = std::min(w, ph * 3 / 4);
		fe_scale(m, part, pw, ph);
		const int ox = (w - pw) / 2, oy = h / 40;
		for (int y = 0; y < ph; y++) for (int x = 0; x < pw; x++)
		{
			const uint32_t q = part.px[(size_t)y * pw + x], k = 255 - (q >> 24);
			uint32_t &d = o.px[(size_t)(y + oy) * w + x + ox];
			d = (0xFF000000 | (q & 0xFFFFFF)) + (((d >> 16 & 255) * k / 255 << 16) | ((d >> 8 & 255) * k / 255 << 8) | (d & 255) * k / 255);
		}
	}
	else
	{
		// Many have black borders that no screen showed: up to an eighth of each side
		const auto dark = [&](int x, int y, int dx, int dy, int n) { for (; n--; x += dx, y += dy) if (m.px[(size_t)y * m.w + x] & 0xE0E0E0) return false; return true; };
		int l = 0, t = 0, r = m.w, b = m.h;
		while (l < m.w / 8 && dark(l, 0, 0, 1, m.h)) l++;
		while (r > m.w - m.w / 8 && dark(r - 1, 0, 0, 1, m.h)) r--;
		while (t < m.h / 8 && dark(0, t, 1, 0, m.w)) t++;
		while (b > m.h - m.h / 8 && dark(0, b - 1, 1, 0, m.w)) b--;
		FeImage inner;
		inner.resize(r - l, b - t);
		for (int y = 0; y < inner.h; y++) std::copy_n(&m.px[(size_t)(y + t) * m.w + l], inner.w, &inner.px[(size_t)y * inner.w]);
		const float shape = (float)inner.w / inner.h;
		int fw = w, fh = std::max(1, (int)(w / shape));
		if (fh < h) { fh = h; fw = std::max(w, (int)(h * shape)); }
		const bool less = inner.w > fw;
		if (less) fe_scale(inner, part, fw, fh);
		const FeImage &from = less ? part : inner;
		const int x0 = (fw - w) / 2, y0 = (fh - h) / 2;
		o.resize(w, h);
		std::vector<int> at(w);
		for (int x = 0; x < w; x++) at[x] = (int)((int64_t)(x + x0) * from.w / fw);
		for (int y = 0; y < h; y++)
		{
			const uint32_t *f = &from.px[(size_t)((int64_t)(y + y0) * from.h / fh) * from.w];
			uint32_t *d = &o.px[(size_t)y * w];
			for (int x = 0; x < w; x++) d[x] = 0xFF000000 | f[at[x]];
		}
	}
	for (int y = 0; y < h; y++)
	{
		const int k = (int)(256 * std::max(0.f, std::min(1.f, 1 - ((float)y / h - .35f) / .6f)));
		uint32_t *d = &o.px[(size_t)y * w];
		if (k < 256) for (int x = 0; x < w; x++) d[x] = 0xFF000000 | (((d[x] & 0xFF00FF) * k >> 8) & 0xFF00FF) | (((d[x] & 0xFF00) * k >> 8) & 0xFF00);
	}
}

void FeView::prepare_scene(const FeCover &c)
{
	int w, h;
	float shape;
	{ std::lock_guard<std::mutex> l(room_lock); w = stage.w; h = stage.h; shape = stage.shape; }
	if (w && h && c.img.ok()) scene(c, w, h, shape);
}

// Every dot of the letters k times as large
void FeView::large(int x, int y, const std::string &s, int k, int v)
{
	uint16_t c[8];
	for (unsigned char ch : s)
	{
		columns(ch, c);
		for (int i = 0; i < 8; i++) for (int b = 0; b < 10; b++) if (c[i] >> b & 1) fill(x + i * k, y + (b - 1) * k, k, k, v);
		x += 8 * k;
	}
}

static std::vector<std::string> story_lines(const std::string &t, int chars)
{
	std::vector<std::string> o;
	for (size_t p = 0, e; p <= t.size(); p = e + 1)
	{
		e = std::min(t.size(), t.find('\n', p));
		if (!o.empty()) o.push_back("");
		for (auto &i : wrap(plain(t.substr(p, e - p)), chars)) o.push_back(i);
	}
	return o;
}

int FeView::tags(const std::vector<std::string> &t, int x, int y, int w, bool draw)
{
	int lines = 1, at = 0;
	bool first = true;
	for (auto &i : t)
	{
		if (i.empty()) continue;
		const bool country = i[0] == 1;
		const int tw = country ? 24 : (int)i.size() * 8 + 6;
		if (at && at + tw > w) { lines++; at = 0; } // what does not fit goes to one more line
		if (draw)
		{
			const int ty = y + (lines - 1) * 14;
			if (country) flag(x + at, ty - 2, i.substr(1));
			else
			{
				fill(x + at, ty - 2, tw, 12, first ? INK : COLOURS + DIM);
				text(x + at + 3, ty, i, COLOURS + NIGHT);
			}
		}
		at += tw + 3;
		first = false;
	}
	return lines;
}

// The text about a game, 'most' lines of it, with a bar and what to press when there is more
void FeView::story(const FeState &s, int x, int y, int w, int most, int each, int hint)
{
	const int W = COLOURS + WHITE, D = COLOURS + DIM;
	std::vector<std::string> l = story_lines(s.day.text, w / 8);
	const bool over = (int)l.size() > most + 1;
	if (over) l = story_lines(s.day.text, (w - 4) / 8);
	const int all = (int)l.size(), from = over ? std::max(0, std::min(s.day.from, all - most)) : 0;
	story_more = over ? all - most : 0;
	for (int i = 0; i < (over ? most : all); i++) text(x, y + i * each, l[from + i], W);
	if (!over) return;
	const int lh = most * each - 2, th = std::max(6, lh * most / all);
	fill(x + w + 1, y, 1, lh, D);
	fill(x + w, y + (lh - th) * from / (all - most), 3, th, W);
	text(x, hint, T(s.day.reading ? "Left: back" : "Right: read more"), s.day.reading ? W : D);
}

// Below the options of a game: facts, stars and text, as far as they are known
void FeView::about(const FeState &s, int x, int y, int w, int h)
{
	const int tx = x + 8, wide = w - 16, each = 9;
	if (h < 60 || (!s.day.text[0] && !s.day.stars)) { story_more = 0; return; }
	int ty = y + 6;
	fill(x, y, w, s.day.text[0] ? h : 19, BLACK);
	if (s.day.stars)
	{
		for (int i = 0; i < 5; i++) star(tx + i * 10, ty, COLOURS + (i < s.day.stars ? YELLOW : DIM));
		ty += 11;
	}
	if (!s.day.text[0]) { story_more = 0; return; }
	ty += 1;
	const int hint = y + h - 10;
	story(s, tx, ty, wide, std::max(1, (hint - 1 - ty) / each), each, hint);
}

// The cat looks around until there is something to show
bool FeView::waiting(int x, int y, int w, int h, unsigned since, int show)
{
	const std::string t = T("Loading...");
	const int most = std::min(31, h - 20), cat = most >= 9 ? most : 0, all = cat ? cat + 14 : 8, top = y + (h - all) / 2;
	if (cat)
	{
		int i = 0;
		if (clock)
		{
			const int at = (at_ms - since) % FE_LOOK_MS;
			while (i + 1 < FE_LOOKS && looks[i + 1].from <= at) i++;
			if (show == 16) soon((i + 1 < FE_LOOKS ? looks[i + 1].from : FE_LOOK_MS) - at);
		}
		const int cw = std::max(1, (int)(cat / pixel + .5f));
		for (int j = 0; j < i; j++) if (looks[j].look == looks[i].look && looks[j].lid == looks[i].lid) { i = j; break; } // drawn already
		sign(x + (w - cw) / 2, top, cat, SIGN_CAT + 1 + i, ON_BLACK + show);
	}
	if (show > 4) text(x + (w - (int)t.size() * 8) / 2, top + all - 8, t, COLOURS + (show > 10 ? WHITE : DIM));
	return cat > 0;
}

// The last game: its darker screen over the whole room, its cover, since when and how long, what to press
void FeView::go_on(const FeState &s, int x, int y, int w, int h, const FeSide &side)
{
	const int pw = at_x[x + w] - at_x[x], ph = at_y[y + h] - at_y[y];
	const float shape = pixel * ph / h * w / pw;
	{ std::lock_guard<std::mutex> g(room_lock); stage.w = pw; stage.h = ph; stage.shape = shape; }
	const FeCover *c = side.data;
	const bool shown = c && c->img.ok();
	const FeRect box = cover_at(shown ? c : nullptr, pw, ph, shape);
	int left = x + 8;
	if (box.w) { while (left < x + w / 2 && at_x[left] - at_x[x] < box.x + box.w) left++; left += 9; }
	const int room = x + w - 8 - left;
	if (shown)
	{
		scene(*c, pw, ph, shape);
		art.c = c;
		art.r = { x, y, w, h };
		fill(x, y, w, h, ART);
	}

	// From below, as with the game of the day
	const int foot = std::max(3, h * 8 / 194), gh = std::max(13, h * 18 / 194), gy = y + h - foot - gh;
	const bool dice = s.extra == FE_RANDOM;
	const std::string go = T(dice ? "A: PLAY" : "A: CONTINUE"), other = dice ? "< > " + T("Another") : "";
	const int beside = dice ? (int)other.size() * 8 + 12 : 0;
	const bool side_by_side = dice && room >= beside + 3 + (int)go.size() * 8 + 12, under = dice && !side_by_side;
	const int wide = room - (side_by_side ? beside + 3 : 0), go_y = gy - (under ? gh + 3 : 0), ox = under ? left : left + wide + 3, ow = under ? room : beside;
	fill(left, go_y, wide, gh, INK);
	text(left + (wide - (int)go.size() * 8) / 2, go_y + (gh - 7) / 2, go, PANEL);
	if (dice) { fill(ox, gy, ow, gh, COLOURS + DIM); text(ox + (ow - (int)other.size() * 8) / 2, gy + (gh - 7) / 2, other, COLOURS + NIGHT); }
	const Told g = told(s.card.name, console_of("", s.card.tag), c);
	const int high = tell(g, left, 0, room, go_y - y - 10, false), ty = go_y - 5 - high;
	tell(g, left, ty, room, go_y - y - 10, true);
	const int above = ty - 8 - y;
	if (!shown && c && c->stand && c->stand->img.ok() && above > 30) picture(*c->stand, x + 20, y + 10, w - 40, above - 14, false);
	if (!shown && s.getting) { const std::string t = T("Downloading..."); text(x + (w - (int)t.size() * 8) / 2, y + 4, t, COLOURS + DIM); }
}

void FeView::game_of_the_day(const FeState &s, int x, int y, int w, int h, const FeSide &side)
{
	const int W = COLOURS + WHITE, D = COLOURS + DIM, tx = x + 8;
	fill(x, y, w, h, BLACK);
	if (!s.day.title[0]) { text(tx, y + 8, T("Choosing the game of the day..."), D); return; }

	const int pw = at_x[x + w] - at_x[x], ph = at_y[y + h] - at_y[y];
	const float shape = pixel * ph / h * w / pw;
	{ std::lock_guard<std::mutex> g(room_lock); stage.w = pw; stage.h = ph; stage.shape = shape; }
	const FeCover *c = side.data;
	bool late = s.getting && !(c && (c->art || (c->img.ok() && c->front)));
	int show = 16;
	if (clock)
	{
		const unsigned out = 200, in = 200;
		wait.drawn = true;
		if (wait.on && side.pending) late = true; // they are here, and being read
		if (late) { if (!wait.on) wait.since = at_ms; wait.on = true; wait.going = false; }
		else if (wait.on)
		{
			if (!wait.going) { wait.going = true; wait.gone = at_ms; }
			const unsigned t = at_ms - wait.gone;
			if (t < out) { late = true; show = 16 - 16 * t / out; }
			else if (t < out + in) show = 16 * (t - out) / in;
			else wait.on = wait.going = false;
			if (wait.on) soon(16);
		}
	}
	const bool reading = s.day.reading && s.day.text[0], shown = !late && c && c->img.ok();
	FeRect box = cover_at(shown ? c : nullptr, pw, ph, shape);
	const int foot = std::max(3, h * 8 / 194);
	int left = tx;
	if (box.w) { while (left < x + w / 2 && at_x[left] - at_x[x] < box.x + box.w) left++; left += 9; }
	const int room = x + w - 8 - left;

	if (shown) // the old one stays while there is a newer one to read
	{
		scene(*c, pw, ph, shape);
		art.c = c;
		art.r = { x, y, w, h };
		art.show = show;
		art.dark = reading;
		art.lit = box;
		fill(x, y, w, h, ART);
	}
	const std::string name = plain(s.day.title);
	const auto heavy = [&](int hx, int hy, const std::string &t, int k) { for (int turn = 1; turn >= 0; turn--) large(hx + turn, hy + turn, t, k, turn ? BLACK : W); };
	if (reading) // the text over the darker picture, the cover beside it
	{
		int k = 2;
		std::vector<std::string> l = wrap(name, room / 16);
		if (l.size() > 1) { l = wrap(name, room / 8); k = 1; }
		int ty = y + 8;
		for (auto &i : l) { heavy(left, ty, i, k); ty += 9 * k + 1; }
		ty += 6;
		const int each = 11, most = std::max(1, (y + h - foot - ty + 3) / each);
		l = story_lines(s.day.text, room / 8);
		const bool over = (int)l.size() > most;
		if (over) l = story_lines(s.day.text, (room - 6) / 8);
		const int all = (int)l.size(), more = over ? std::max(0, all - most) : 0, from = std::max(0, std::min(s.day.from, more));
		story_more = more;
		for (int i = 0; i < most && from + i < all; i++) text(left, ty + i * each, l[from + i], W);
		if (more)
		{
			const int lh = most * each - 3, th = std::max(6, lh * most / all);
			fill(x + w - 8, ty, 1, lh, D);
			fill(x + w - 9, ty + (lh - th) * from / more, 3, th, W);
		}
		return;
	}
	story_more = 0;

	// From below: what to press, the facts, the name
	const int gh = std::max(13, h * 18 / 194), gy = y + h - foot - gh;
	const std::string go = T("A: PLAY");
	fill(left, gy, room, gh, INK);
	text(left + (room - (int)go.size() * 8) / 2, gy + (gh - 7) / 2, go, PANEL);
	Told g = told(s.day.title, s.day.folder, nullptr);
	g.name = name;
	g.labels = { plain(s.day.folder), s.day.year, T(s.day.genre) };
	g.stars = s.day.stars;
	const int high = tell(g, left, 0, room, gy - y - 30, false), ty = gy - 5 - high;
	tell(g, left, ty, room, gy - y - 30, true);

	const int above = ty - 6 - y;
	if (late) waiting(x, y, w, above, wait.since, show); // both pictures at once when they are here
	else if (!shown && (c || !side.pending)) // none, as in the lists
	{
		if (c && c->stand && c->stand->img.ok()) picture(*c->stand, x + 6, y + 4, w - 12, above - 19, false);
		art.black = true;
		const std::string none = T("No artwork");
		text(x + (w - (int)none.size() * 8) / 2, y + above - 12, none, D);
	}
}

static int sign_of(const std::string &folder)
{
	static const struct { const char *name; int sign; } signs[] = { { "arcade", SIGN_ARCADE }, { "computer", SIGN_COMPUTER }, { "console", SIGN_CONSOLE }, { "llapi", SIGN_CONSOLE }, { "favorites", SIGN_FAVORITES }, { "utility", SIGN_UTILITY } };
	for (auto &i : signs) if (!strncasecmp(folder.c_str(), i.name, strlen(i.name))) return i.sign;
	return SIGN_FOLDER;
}

// Between the letters of the menu and the small ones: strokes as thick as those of the first
enum { NUMBER_W = 7, NUMBER_H = 6 };
void FeView::counter(int x, int y, const std::string &digits, int v)
{
	static const uint8_t shapes[10][NUMBER_H] =
	{
		{ 0x1E, 0x33, 0x33, 0x33, 0x33, 0x1E }, { 0x0C, 0x1C, 0x0C, 0x0C, 0x0C, 0x1E }, { 0x1E, 0x33, 0x06, 0x0C, 0x18, 0x3F }, { 0x1E, 0x33, 0x06, 0x03, 0x33, 0x1E }, { 0x06, 0x0E, 0x16, 0x36, 0x3F, 0x06 },
		{ 0x3F, 0x30, 0x3E, 0x03, 0x33, 0x1E }, { 0x1E, 0x30, 0x3E, 0x33, 0x33, 0x1E }, { 0x3F, 0x03, 0x06, 0x0C, 0x0C, 0x0C }, { 0x1E, 0x33, 0x1E, 0x33, 0x33, 0x1E }, { 0x1E, 0x33, 0x33, 0x1F, 0x03, 0x1E },
	};
	for (char c : digits)
	{
		for (int j = 0; j < NUMBER_H; j++) for (int i = 0; i < 6; i++) if (shapes[c - '0'][j] >> (5 - i) & 1) fill(x + i, y + j, 1, 1, v);
		x += NUMBER_W;
	}
}

// osd: a window of the stock menu takes the place of the contents
void FeView::main_menu(const FeState &s, const FeSide &side, const FeOsdText *osd)
{
	static const char *extras[FE_EXTRAS] = { "Continue", "Search", "Filter", "Random game", "My lists", "Recent", "New version", "Screenshots", "Manuals and PDF", "Scripts", "Settings", "Restart" };
	static const int signs[FE_EXTRAS] = { SIGN_CONTINUE, SIGN_SEARCH, SIGN_FILTER, SIGN_RANDOM, SIGN_LISTS, SIGN_RECENT, SIGN_BALL, SIGN_SHOTS, SIGN_DOCS, SIGN_SCRIPTS, SIGN_SETTINGS, SIGN_RESTART };
	static const char *about[FE_EXTRAS] = { "", "Find a game by its name", "Games by genre, year, players", "", "Most played, collections", "Cores and games used lately", "", "The pictures you have taken", "Read the files of the docs folder", "Update and other tools", "", "" };
	const int w = 500 - 25 * s.narrow, h = std::max(208, std::min(240, rows - 26)), head = 14, x = (cols - w) / 2, y = (rows - h) / 2;
	int by = y + head + 2, bh = h - head - 2 - FOOT;
	const bool root = !s.path[0];

	fill(x, y, w, h, PANEL);
	header(s, x, y, w, head, true);
	fill(x, y + h - FOOT, w, 1, INK);
	footer(keys(s, side, osd != nullptr), x, y + h - FOOT + 3, w);
	if (s.page && !osd) { page(s, x, by - 1, w, bh + 1, side); return; }
	if (!root && s.games && !osd) { games_menu(s, x, by - 1, w, bh + 1, side); return; }

	const std::string path = s.path;
	std::string open = path.substr(0, path.find('/'));
	if (open[0] == '_') open.erase(0, 1);
	const auto favorites = [&](const char *name) { return !strcasecmp(name, "Favorites"); };
	const bool day = root && s.extra == FE_DAY;
	const int tab = day ? FE_TAB_SYSTEMS : root && s.extra >= 0 ? s.extra < FE_TOP ? FE_TAB_LIBRARY : FE_TAB_MISTER : s.tool ? FE_TAB_MISTER :
		favorites(root ? s.selected >= 0 && s.selected < s.root_count ? s.root[s.selected] : "" : open.c_str()) ? FE_TAB_LIBRARY : FE_TAB_SYSTEMS;
	tabs(x, by, w, tab);
	if (s.news.version[0]) // behind the word on the last tab
	{
		const int each = (w - 48) / FE_TABS;
		sign(x + 24 + each * 2 + (each + 6 * 8) / 2 + 3, by + 2, 6, SIGN_BALL, tab == FE_TAB_MISTER ? ON_INK : ON_PANEL);
	}
	by += 13;
	bh -= 13;

	// Folders on the left, contents on the right
	const int lx = x + 5, lw = 190 - 10 * s.narrow, rx = lx + lw + 6, rw = x + w - rx - 4;
	fill(x, by, lx + lw + 3 - x, bh, SIDE); // a colour of its own tells it from the contents
	struct Item { std::string name; int extra, sign, count; std::vector<std::string> lines; };
	std::vector<Item> items;
	const auto entry = [&](int i) { items.push_back({ tr(extras[i]), i, signs[i], s.extra_num[i], {} }); };
	int current = -1;
	const auto put = [&](int i)
	{
		if (root ? s.extra < 0 && i == s.selected : open == s.root[i]) current = (int)items.size();
		items.push_back({ tr(s.root[i]), -1, sign_of(s.root[i]), s.root_num[i], {} });
	};
	if (tab == FE_TAB_SYSTEMS && s.has_day) items.push_back({ tr("Game of the day"), FE_DAY, SIGN_FAVORITES, 0, {} });
	if (tab == FE_TAB_LIBRARY) { if (s.has_last) entry(FE_CONTINUE); }
	if (tab != FE_TAB_MISTER) for (int i = 0; i < s.root_count; i++) if (favorites(s.root[i]) == (tab == FE_TAB_LIBRARY)) put(i);
	if (tab == FE_TAB_LIBRARY) for (int i = FE_SEARCH; i < FE_TOP; i++) if (i != FE_RECENT) entry(i);
	if (tab == FE_TAB_MISTER) for (int i = s.news.version[0] ? FE_NEWS : FE_NEWS + 1; i < FE_EXTRAS; i++) entry(i);
	const bool in_settings = root && s.extra == FE_SETTINGS && s.set_group != FE_SET_CLOSED && !osd;
	if (in_settings) { groups(s, lx, by + 3, lw, bh - 6); items.clear(); }
	const int n = (int)items.size(), avail = bh - 5, top = by + 3;
	const int chosen = root ? s.extra : s.tool ? s.tool : -1;
	if (chosen >= 0) for (int i = 0; i < n; i++) if (items[i].extra == chosen) current = i;
	int step = 16, more = 0;
	const int ink_x = s.no_icons ? 8 : s.narrow > 2 ? 19 : 22, chars = (lw - ink_x - 2) / 8;
	for (auto &i : items)
	{
		const std::string name = plain(i.name);
		i.lines = wrap(name, chars);
		const int digits = i.count ? (int)std::to_string(i.count).size() : 0, room = (lw - 12 - ink_x - digits * NUMBER_W) / 8;
		if (digits && i.lines.size() == 1 && (int)name.size() > room) // two lines leave room for the number
		{
			const std::vector<std::string> l = wrap(name, room);
			size_t letters = 0;
			for (auto &k : l) letters += k.size();
			if (l.size() == 2 && letters + 1 == name.size()) i.lines = l; // between two words
		}
		more += (int)i.lines.size() - 1;
	}
	while (step > 9 && n * step + more * 9 > avail) step--;

	// Without room for all, the first ones go until the cursor and the one after it can be seen
	int skip = 0;
	const auto high = [&](int i) { return step + ((int)items[i].lines.size() - 1) * 9; };
	const auto down_to = [&](int last) { int r = 0; for (int i = skip; i <= last; i++) r += high(i); return r; };
	while (skip < current && down_to(std::min(current + 1, n - 1)) > avail) skip++;
	int yy = top;
	for (int i = skip; i < n; i++)
	{
		const Item &e = items[i];
		const int tall = high(i);
		if (yy + tall > top + avail) break;
		const bool lit = i == current; // also while the cursor is on the right
		const int size = std::min({ 10, step, (int)(13 * pixel) }), c = lit ? PANEL : INK;
		if (lit) fill(lx, yy, lw, tall, INK);
		if (e.extra == FE_NEWS && !s.no_icons) // an arrow down
		{
			const int ax = lx + (s.narrow > 2 ? 4 : 6), ay = yy + (tall - 10) / 2;
			fill(ax + 3, ay, 3, 5, c);
			for (int k = 0; k < 4; k++) fill(ax + 1 + k, ay + 4 + k, 7 - 2 * k, 1, c);
			fill(ax, ay + 9, 9, 1, c);
		}
		else if (!s.no_icons) sign(lx + (s.narrow > 2 ? 3 : 5), yy + (tall - size) / 2, size, e.sign, lit ? ON_INK : ON_SIDE);
		const std::string count = e.count ? std::to_string(e.count) : "";
		size_t widest = 0;
		for (size_t k = 0; k < e.lines.size(); k++) { text(lx + ink_x, yy + (step - 8) / 2 + (int)k * 9, e.lines[k], c); widest = std::max(widest, e.lines[k].size()); }
		if ((int)widest * 8 + (int)count.size() * NUMBER_W <= lw - 12 - ink_x) counter(lx + lw - 5 - (int)count.size() * NUMBER_W, yy + (tall - 8) / 2 + 1, count, lit ? NUMBER_INK : NUMBER);
		yy += tall;
	}
	if (osd)
	{
		// without its title, which stands on its side there
		const int from = 22, ox = rx + (rw - (256 - from)) / 2, oy = top + 14;
		heading(rx, top, rw, tr(s.title));
		for (int l = 0; l < std::min(s.size, 16); l++) for (int i = from; i < 256; i++) for (int b = 0; b < 8; b++)
			if ((*osd)[l][i] >> b & 1) now[(size_t)(oy + l * 8 + b) * cols + ox + i - from] = INK;
		return;
	}
	if (root && s.extra == FE_SETTINGS) { settings(s, rx, top, rw, bh - 6); return; }

	if (day) { game_of_the_day(s, rx - 2, by, rw + 6, bh - 1, side); return; }

	int ly = by + 6, lh = bh - 10;
	if (!root)
	{
		// deeper than the entry on the left: which folder this is
		const size_t slash = path.find_last_of('/');
		if (slash != std::string::npos) { heading(rx, top, rw, path.substr(slash + 1)); ly += 9; lh -= 9; }
		list(s, rx, ly, rw, lh, 10);
		return;
	}
	if (s.extra == FE_NEWS)
	{
		const int end = top + bh - 8, n = (rw - 6) / 8;
		const std::vector<std::string> how = wrap(T("Press A to update. The MiSTer restarts at the end."), n);
		heading(rx, top, rw, std::string("MiSTer Hi ") + s.news.version);
		ly = top + 16;
		text(rx + 6, ly, T("You have") + " " + s.news.have, COLOURS + DIM);
		ly += 18;
		const int last = end - (int)how.size() * 10 - 8;
		if (s.news.text[0]) { text(rx + 6, ly, T("What has changed:")); ly += 14; }
		const std::string all = s.news.text;
		for (size_t p = 0, e; p < all.size(); p = e + 1)
		{
			e = std::min(all.find('\n', p), all.size());
			const std::vector<std::string> part = wrap(plain(all.substr(p, e - p)), n - 2);
			if (ly + (int)part.size() * 10 > last) break; // no room: whole ones only
			text(rx + 6, ly, "-");
			for (auto &k : part) { text(rx + 22, ly, k); ly += 10; }
			ly += 3;
		}
		ly += 10;
		for (auto &k : how) { text(rx + 6, ly, k); ly += 10; }
		return;
	}
	if (s.extra == FE_RESTART) // what it does, how to change that, what to press
	{
		text(rx + 6, ly, "< " + plain(s.row[0].value) + " >");
		ly += 16;
		for (auto *t : { s.note, s.message })
		{
			for (auto &l : wrap(plain(t), (rw - 6) / 8)) { text(rx + 6, ly, l, t == s.message ? INK : COLOURS + DIM); ly += 10; }
			ly += 6;
		}
		return;
	}
	if (s.extra >= 0)
	{
		if (s.card.game)
		{
			go_on(s, rx - 2, by, rw + 6, bh - 1, side);
			if (s.card.fav) star(rx + 4, by + 4, COLOURS + YELLOW);
			return;
		}
		for (auto &t : { T(about[s.extra]), s.extra == FE_DOCS ? T("L, R: page. Start, Select: zoom") : plain(s.message) })
		{
			if (t.empty()) continue;
			for (auto &l : wrap(t, (rw - 6) / 8)) { text(rx + 6, ly, l); ly += 10; }
			ly += 4;
		}
		return;
	}
	folder_drawn = true;
	if (!side.pending) folder = side.data ? side.data->info : std::vector<std::string>();
	for (size_t i = 0; i < folder.size() && (int)i < lh / 10; i++)
	{
		const std::string &f = folder[i]; // name, tab, date
		size_t t = f.find('\t');
		std::string name = plain(f.substr(0, t)), tag = t == std::string::npos ? "" : f.substr(t + 1);
		bool more = (int)i == lh / 10 - 1 && i + 1 < folder.size();
		if (more) { name = "..."; tag.clear(); }
		if (s.stripes && !(i & 1)) fill(rx, ly + (int)i * 10 - 1, rw, 10, SHADE);
		text(rx + 6, ly + (int)i * 10, brief(name, rw / 8 - 2 - (int)tag.size()));
		text(rx + rw - 2 - (int)tag.size() * 8, ly + (int)i * 10, tag);
	}
}

// Everything else of the main menu: what the OSD itself would show
void FeView::stock_window(const FeState &s, const FeOsdText &osd)
{
	const int lines = std::min(s.size, 16), h = lines * 8, x = (cols - 256) / 2, y = (rows - h - 16) / 2;
	header(s, x, y, 256, 14, false);
	fill(x, y + 14, 256, h + 2, PANEL);
	for (int n = 0; n < lines; n++) for (int i = 0; i < 256; i++) for (int b = 0; b < 8; b++)
		if (osd[n][i] >> b & 1) now[(size_t)(y + 16 + n * 8 + b) * cols + x + i] = INK;
}

// Filters, gamma curves and masks: the menu on the left, the game with their effect beside it
void FeView::lens(const FeState &s, const FeOsdText &osd)
{
	static const char *titles[] = { "", "Filters", "Scanlines", "Gamma", "Masks", "Presets", "Video", "" };
	const bool plain = s.lens == FE_LENS_PLAIN;
	const int h = s.size * 8, x = plain ? (cols - 256) / 2 : LENS_X, y = (rows - h) / 2;
	const FeLensPlace p = fe_lens_place(s, cols * dot, rows * line);
	fill(x, y, 256, h, PANEL);
	if (!plain) strip(x, y, h, T(titles[s.lens]));
	if (!plain && s.lens != FE_LENS_MENU) list(s, x + 22, y, 256 - 22, h, 8, 9, 10);
	else for (int n = 0; n < std::min(s.size, 16); n++)
	{
		int set = 0;
		for (int i = 22; i < 256; i++) set += __builtin_popcount(osd[n][i]);
		if (plain) // its strip has arrows, too
		{
			fill(x, y + n * 8, 19, 8, bar);
			for (int i = 0; i < 19; i++) for (int b = 0; b < 8; b++) if (!(osd[n][i] >> b & 1)) fill(x + i, y + n * 8 + b, 1, 1, on);
		}
		const bool sel = set > (256 - 22) * 4; // the line of the cursor is inverted
		if (sel) fill(x + 22, y + n * 8, 256 - 22, 8, bar);
		for (int i = 22; i < 256; i++) for (int b = 0; b < 8; b++)
			if ((osd[n][i] >> b & 1) != sel) fill(x + i, y + n * 8 + b, 1, 1, sel ? on : INK);
	}

	if (!s.lens_peek) return;
	const std::string hint = T("Hold Y: game") + (plain ? "" : "  " + T(s.lens_zoom ? "X: normal" : "X: enlarge"));
	fill(x, y + h + 3, 256, 12, PANEL);
	text(x + (256 - (int)hint.size() * 8) / 2, y + h + 5, hint);

	const auto tag = [&](int tx, const std::string &t, int v) { fill(tx, p.bottom - 20, (int)t.size() * 8 + 8, 12, v); text(tx + 4, p.bottom - 18, t, COLOURS + WHITE); };
	if (s.lens_split)
	{
		const std::string was = T("Before");
		fill(p.cut - 1, p.top, 2, p.bottom - p.top, COLOURS + WHITE);
		tag(p.cut - 1 - (int)was.size() * 8 - 8, was, COLOURS + NIGHT);
		tag(p.cut + 1, T("Now"), bar);
	}
	else if (!plain && s.lens != FE_LENS_MENU) { const std::string t = T("In use"); tag(p.cut - (int)t.size() * 4 - 4, t, COLOURS + NIGHT); }
}

void FeView::forget()
{
	img = drop = FeImage();
	std::vector<uint8_t>().swap(now);
	std::vector<uint8_t>().swap(last);
	std::vector<Ink>().swap(inks);
	bg_key.clear(); art_key.clear(); drop_key.clear();
}

void FeView::again() { bg_key.clear(); }

void FeView::changed(FeRect r)
{
	if (last.size() != (size_t)cols * rows || !img_w) return;
	const int x0 = std::max(0, r.x * cols / img_w), x1 = std::min(cols, (r.x + r.w) * cols / img_w + 1);
	for (int y = std::max(0, r.y * rows / img_h); y < std::min(rows, (r.y + r.h) * rows / img_h + 1); y++) if (x0 < x1) memset(&last[(size_t)y * cols + x0], 255, x1 - x0);
}

bool FeView::render(const FeState &s, const FeOsdText &osd, const FeImage &bg, unsigned bg_id, int ow, int oh, const FeSide &side)
{
	const int W = bg.w, H = bg.h;
	dirty.clear();
	img_w = W; img_h = H;

	// Low resolutions are for 4:3 screens
	fe_size(ow, oh, dot, line);
	const int smaller = s.menu_core && !s.lens && fe_has_small(ow, oh) ? s.smaller : 0;
	const int was_mixed = mixed * 64 + broad;
	mixed = broad = 0;
	if (smaller > 1 && dot / page_x > 2) { dot -= page_x; line -= page_y; }
	else if (smaller && W * page_x == ow)
	{
		const int d = dot / page_x, l = line / page_y;
		if (smaller > 1) { broad = 6; mixed = l * 3; } // of 2 pixels only 1.5 are three quarters
		else { broad = d > 2 ? d * 4 - 2 : 7; mixed = d > 2 ? l * 4 - 2 : l * 7 / 2; } // half way
	}
	cols = mixed ? W * 4 / broad : ow / dot; rows = mixed ? H * 4 / mixed : oh / line;
	if (mixed * 64 + broad != was_mixed) inks.clear();
	pixel = (oh <= 576 ? 4.f / 3 * oh / ow : (float)page_wide) * dot / line;

	const char *console = s.place[0] && !s.lens ? s.place : s.core;
	const auto &theme = themes[s.theme];
	tint = s.menu_core ? 0 : theme.tint ? 0xFF000000 | theme.tint : tint_of(console);
	soft = 0xFF000000 | theme.soft;
	bar = INK;
	on = PANEL;
	std::string key = std::to_string(tint) + "," + std::to_string(bg_id) + "," + std::to_string(W) + "," + std::to_string(H) + "," + std::to_string(ow) + "," + std::to_string(oh) + "," + std::to_string(s.menu_core ? s.clear : 0) + "," + std::to_string(s.theme) + "s" + std::to_string(smaller);
	const bool all = key != bg_key;
	if (all) { bg_key = key; if (line_out) img = FeImage(); else img = bg; last.assign((size_t)cols * rows, line_out ? 255 : BACK); art_key.clear(); }

	now.assign((size_t)cols * rows, BACK);
	signs.clear();
	art.c = nullptr;
	art.black = false;
	art.show = 16;
	art.dark = false;
	const bool moves = clock && beat && slide.seen && slide.now != slide.to;
	if (moves || (tab_ready && beat)) beat();
	if (tab_ready) { if (show_held) show_held(); tab_held = tab_ready = false; } // first thing in a picture of the TV
	at_ms = clock ? clock() : 0;
	again_in = 0;
	slide.drawn = wait.drawn = false;
	if (!folder_drawn) folder.clear();
	folder_drawn = false;
	art.r = { 0, 0, 0, 0 };
	if (all) // dividing is slow on this processor
	{
		at_x.resize(cols + 1); at_y.resize(rows + 1);
		for (int i = 0; i <= cols; i++) at_x[i] = (int)((int64_t)i * W / cols);
		for (int i = 0; i <= rows; i++) at_y[i] = (int)((int64_t)i * H / rows);
		if (mixed)
		{
			end_x.resize(cols + 1);
			for (int i = 0; i <= cols; i++) { at_x[i] = i * broad / 4; end_x[i] = std::min(W, (i * broad + 3) / 4); }
			for (int i = 0; i <= rows; i++) at_y[i] = i * mixed / 4;
			at_x[cols] = end_x[cols] = W;
			at_y[rows] = H;
			for (auto &m : more) m.resize(W);
		}
	}
	const int *const xs = at_x.data(), *const ys = at_y.data();
	const auto X = [xs](int x) { return xs[x]; };
	const auto Y = [ys](int y) { return ys[y]; };
	int drop_x = 0, drop_y = 0;
	split = cols;
	if (s.lens) lens(s, osd);
	else if (!s.menu_core)
	{
		// The list has the size of the stock OSD, and the box the height of the list
		const int h = s.size * 8;
		int x, y;
		fe_window(ow, oh, h, x, y);
		fill(x, y, 256, h, PANEL);
		strip(x, y, h, plain(console));
		const int top = s.search ? above(s, x + 20, y, 256 - 20) : 0;
		list(s, x + 22, y + top, 256 - 22, h - top, 8, 9, 10);
		if (s.page == 2) { const int below = y + s.total * 8 + 12; about(s, x + 20, below, 256 - 20, y + h - below); }
		const int bx = x + 256 + GAP;
		drop_x = split = bx; drop_y = y;
		backdrop(bx, y, WIDE, h, side);
		play_box(s, bx, y, WIDE, h, side);
		if (y + h + 2 + FOOT <= rows)
		{
			fill(x, y + h + 2, bx + WIDE - x, FOOT, PANEL);
			footer(keys(s, side, false), x, y + h + 4, bx + WIDE - x);
		}
	}
	else if (s.idle >= 3) fill(0, 0, cols, rows, BLACK);
	else if (s.visible)
	{
		if (s.is_list && s.home && s.full) whole(s, side);
		else if (s.is_list && s.home) main_menu(s, side);
		else if (s.root_count) main_menu(s, side, &osd);
		else stock_window(s, osd); // before the main menu was open for the first time
	}

	if (s.notice[0] && s.visible)
	{
		const std::vector<std::string> l = wrap(plain(s.notice), 30);
		size_t most = 0;
		for (auto &i : l) most = std::max(most, i.size());
		const int nw = (int)most * 8 + 20, nh = (int)l.size() * 10 + 14, nx = (cols - nw) / 2, ny = (rows - nh) / 2;
		fill(nx - 1, ny - 1, nw + 2, nh + 2, on);
		fill(nx, ny, nw, nh, bar);
		for (size_t i = 0; i < l.size(); i++) text(nx + (nw - (int)l[i].size() * 8) / 2, ny + 8 + (int)i * 10, l[i], on);
	}

	slide.seen = slide.drawn;
	if (!wait.drawn) wait.on = wait.going = false;

	// Same mix as sys/osd.v: the picture at 1/8 with a tint, letters nearly white. Behind the main
	// menu, where lists are long and wallpapers may be white, the picture is at 1/16
	// or as much more as the player wants
	static const uint32_t clears[FE_CLEARS] = { 16, 38, 64, 90, 128 }; // of 256
	const uint32_t show = s.menu_core ? clears[s.clear] : 32, dim_tint = s.menu_core ? theme.home : theme.game, ink_tint = 0xFF000000 | theme.ink;
	// The more of the wallpaper shows, the more a line has to differ from the next one
	static const int differs[FE_CLEARS] = { 16, 27, 34, 36, 32 }; // of 16
	uint32_t shade_tint = 0;
	for (int c = 0; c < 24; c += 8)
	{
		const int from = theme.home >> c & 255, more = (int)(theme.shade >> c & 255) - from;
		shade_tint |= (uint32_t)std::min(255, from + more * (s.menu_core ? differs[s.clear] : 16) / 16) << c;
	}
	// The numbers in the pure colour of the theme: light on the column, dark enough on the cursor
	uint32_t numbers[2] = {};
	{
		const auto part = [](uint32_t c, int i) { return (int)(c >> i & 255); };
		int most = 1;
		for (int i = 0; i < 24; i += 8) most = std::max(most, part(theme.home, i));
		const int bright = !theme.home ? 255 : (part(theme.home, 16) * 77 + part(theme.home, 8) * 150 + part(theme.home, 0) * 29) * 255 / most >> 8;
		const int dark = std::min(166, 90 * 256 / std::max(1, bright)); // of 256
		for (int i = 0; i < 24; i += 8)
		{
			const int pure = theme.home ? part(theme.home, i) * 255 / most : 255;
			numbers[0] |= (uint32_t)((pure + 255) / 2) << i;
			numbers[1] |= (uint32_t)(pure * dark >> 8) << i;
		}
	}
	const uint32_t side_tint = theme.home ? theme.home * 3 : 0x282828; // no colour of the themes goes over the byte
	const auto behind = [&](uint32_t f, uint32_t t) { return ((((f & 0xFF00FF) * show >> 8) & 0xFF00FF) | (((f & 0xFF00) * show >> 8) & 0xFF00)) + t; };
	std::string art_now = art.c ? (art.c == side.data ? side.key + (side.data->front ? "2" : side.data->img.ok() ? "1" : "0") : std::to_string((size_t)art.c)) + "," + std::to_string(art.r.x) + "," + std::to_string(art.r.y) + "," + std::to_string(art.r.w) + "," + std::to_string(art.r.h) + "," + std::to_string(art.show) + (art.dark ? "d" : "") : "";
	for (size_t i = 0; i < signs.size(); i++) // the same value may stand for another part of the drawing
	{
		const Sign &g = signs[i];
		if (i >= last_signs.size() || !(g == last_signs[i])) for (int y = g.r.y; y < g.r.y + g.r.h; y++) memset(&last[(size_t)y * cols + g.r.x], 255, g.r.w);
	}
	last_signs = signs;
	if (art_now != art_key) for (auto &c : last) if (c == ART) c = 255;
	art_key = art_now;
	const int ax0 = X(art.r.x), ay0 = Y(art.r.y), aw = X(art.r.x + art.r.w) - ax0, ah = Y(art.r.y + art.r.h) - ay0;

	const bool sliding = !all && clock && slide.drawn && slide.now != slide.to;
	row.resize(W);
	for (auto &m : mix) m.resize(W);
	// The cells a to b of the row y on the line j of the page. at: at_x, or end_x
	// again: the same line once more, edges only: what is behind is there already, and pictures have none
	unsigned made = 0;
	int mix_a = 0, mix_b = 0;
	const auto paint = [&](int y, int j, int a, int b, const int *at, uint32_t *d, bool again)
	{
		const auto X = [at](int x) { return at[x]; };
		const uint8_t *n = &now[(size_t)y * cols];
		const int ma = mixed ? mix_a : xs[a], mb = mixed ? mix_b : xs[b];
		if (!mixed) made = 0;
		bool has[4] = {};
			for (int x = a; x < b; x++) { if (n[x] == PANEL) has[0] = true; else if (n[x] == SHADE) has[1] = true; else if (n[x] == INK) has[2] = true; else if (n[x] == SIDE) has[3] = true; }
				const uint32_t *f = &bg.px[(size_t)j * W];
								if (has[0] && !(made & 1)) { fe_behind(f + ma, &mix[0][ma], mb - ma, show, 0xFF000000 | dim_tint); made |= 1; }
				if (has[1] && !(made & 2)) { fe_behind(f + ma, &mix[1][ma], mb - ma, show, 0xFF000000 | shade_tint); made |= 2; }
				if (has[2] && !(made & 4)) { fe_behind(f + ma, &mix[2][ma], mb - ma, 32, ink_tint); made |= 4; }
				if (has[3] && !(made & 8)) { fe_behind(f + ma, &mix[3][ma], mb - ma, show, 0xFF000000 | side_tint); made |= 8; }
				for (int x = a, e; x < b; x = e)
				{
					for (e = x + 1; e < b && n[e] == n[x]; e++) {}
					if (again && n[x] == ART) continue;
					const int x0 = X(x), x1 = X(e);
					const uint32_t *from = nullptr;
					if (n[x] >= SIGNS)
					{
						const Sign &g = signs[n[x] - SIGNS];
						const int gx = xs[g.r.x], gy = Y(g.r.y), gw = xs[g.r.x + g.r.w] - gx, gh = Y(g.r.y + g.r.h) - gy;
						const uint8_t *ink = ink_of(g.id, gw, gh);
						for (int i = x0; i < x1; i++)
						{
							const uint32_t dark = behind(f[i], g.look == ON_SIDE ? side_tint : dim_tint), light = ((f[i] >> 3) & 0x1F1F1F) + theme.ink;
							const uint32_t v = g.look >= ON_BLACK ? 0x0F0F0F * (g.look - ON_BLACK) : g.look == ON_PANEL || g.look == ON_SIDE ? light : g.look == ON_YELLOW ? colours[NIGHT] : dark, u = g.look >= ON_BLACK ? 0 : g.look == ON_PANEL || g.look == ON_SIDE ? dark : g.look == ON_YELLOW ? colours[YELLOW] : light, k = ink[(size_t)std::min(j - gy, gh - 1) * gw + std::min(i - gx, gw - 1)];
							uint32_t p = 0xFF000000;
							if (g.id == SIGN_BALL)
							{
								const uint32_t green = 0x23A455, lo = k < 100 ? u : green, hi = k < 100 ? green : 0xFFFFFF, q = k < 100 ? k : k - 100;
								for (int c = 0; c < 24; c += 8) p |= ((hi >> c & 255) * q + (lo >> c & 255) * (100 - q)) / 100 << c;
								d[i] = p;
								continue;
							}
							for (int c = 0; c < 24; c += 8) p |= ((v >> c & 255) * k + (u >> c & 255) * (255 - k)) / 255 << c;
							d[i] = p;
						}
						continue;
					}
					switch (n[x])
					{
					case BACK:  from = f; break;
					case PANEL: from = mix[0].data(); break;
					case SHADE: from = mix[1].data(); break;
					case INK:   from = mix[2].data(); break;
					case SIDE:  from = mix[3].data(); break;
					case NUMBER: case NUMBER_INK: std::fill(d + x0, d + x1, 0xFF000000 | numbers[n[x] - NUMBER]); break;
					case BLACK: std::fill(d + x0, d + x1, 0xFF000000); break;
					case DROP:
						if (j == Y(y)) for (int c = x; c < e; c++) std::fill(d + X(c), d + X(c + 1), drop.px[(size_t)(y - drop_y) * drop.w + c - drop_x]);
						break; // the same on all lines of the row, and still there
					case TINT:  std::fill(d + x0, d + x1, tint); break;
					case ART:
						if (art.c)
						{
							const bool boxed = !s.menu_core;
							FeImage &sc = art.c->scaled;
							if (mixed ? abs(sc.w - aw) > 2 || abs(sc.h - ah) > 2 : sc.w != aw || sc.h != ah) fe_scale(art.c->img, sc, aw, ah);
							if (!sc.ok()) { from = f; break; }
							const uint32_t *t = &sc.px[(size_t)std::min(j - ay0, sc.h - 1) * sc.w];
							for (int c = x; c < e; c++)
							{
								const uint32_t under = boxed ? drop.px[(size_t)std::min(drop.h - 1, y - drop_y) * drop.w + std::min(drop.w - 1, c - drop_x)] & 0xFFFFFF : 0;
								for (int i = X(c), end = X(c + 1); i < end; i++)
								{
									const uint32_t q = t[std::min(i - ax0, sc.w - 1)], k = 255 - (q >> 24);
									if (!k) { d[i] = q; continue; }
									const uint32_t p = art.black ? 0 : boxed ? under : behind(f[i], dim_tint); // what is behind shows through
									d[i] = (0xFF000000 | (q & 0xFFFFFF)) + ((((p >> 16 & 255) * k / 255) << 16) | (((p >> 8 & 255) * k / 255) << 8) | ((p & 255) * k / 255));
								}
							}
							if (art.dark)
							{
								const int ly = j - ay0 - art.lit.y, l0 = ax0 + art.lit.x, l1 = ly >= 0 && ly < art.lit.h ? l0 + art.lit.w : l0;
								for (int i = x0; i < x1; i++) if (i < l0 || i >= l1) d[i] = 0xFF000000 | (d[i] >> 2 & 0x3F3F3F);
							}
							if (art.show < 16) for (int i = x0; i < x1; i++) d[i] = 0xFF000000 | (((d[i] & 0xFF00FF) * art.show >> 4) & 0xFF00FF) | (((d[i] & 0xFF00) * art.show >> 4) & 0xFF00);
						}
						break;
					default:    std::fill(d + x0, d + x1, n[x] == COLOURS + DIM ? soft : colours[n[x] - COLOURS]); break;
					}
					if (from) for (int i = x0; i < x1; i++) d[i] = from[i];
				}
	};
	bool whole = true, more_to_come = false;
	for (int part = 0; part < 2 && whole; part++) // the list first: it answers to the cursor
	{
		const int c0 = part ? split : 0, c1 = part ? cols : split;
		if (c0 < c1) for (int y = 0; y < rows; y++)
		{
			const uint8_t *n = &now[(size_t)y * cols];
			uint8_t *o = &last[(size_t)y * cols];
			if (!memcmp(n + c0, o + c0, c1 - c0)) continue;
			if (part && stop && stop()) { whole = false; break; }
			// While the light piece slides, a bit in each step: it is not to stand still until all is there
			if (sliding && y > slide.row && clock() - at_ms >= 12) { again_in = 1; more_to_come = true; break; }
			if (sliding && y > slide.row) tab_held = true;
			if (hold) hold((!sliding && !tab_held) || y > slide.row); // the light piece never waits
			int a = c0, b = c1;
			while (n[a] == o[a]) a++;
			while (n[b - 1] == o[b - 1]) b--;
			// All of the line from the first change to the last: skipping what is equal costs more
			const int y0 = Y(y), y1 = Y(y + 1), xa = X(a), xb = X(b);
			const int j1 = mixed ? std::min(H, ((y + 1) * mixed + 3) / 4) : y1, p1 = mixed ? end_x[b] : xb;
			for (int j = y0; j < j1; j++)
			{
				uint32_t *d = row.data();
				if (!mixed) paint(y, j, a, b, xs, d, false);
				else
				{
					// Pixels at an edge belong half to each side, lines by quarters
					const int ca = std::max(0, a - 1), cb = std::min(cols, b + 1), first = std::min(rows - 1, j * 4 / mixed), over = std::min(4, j * 4 + 4 - (first + 1) * mixed);
					const auto smooth = [&](int y, int ca, int cb, uint32_t *to)
					{
						paint(y, j, ca, cb, xs, to, false);
						const uint8_t *n = &now[(size_t)y * cols];
						for (int x = ca + 1; x < cb; x++) if (n[x] != n[x - 1] && (x * broad & 3)) // a pixel of two cells, so far of the right one
						{
							const int p = xs[x], was = n[x - 1];
							if (was == ART) continue;
							uint32_t v;
							switch (was)
							{
							case BACK:  v = bg.px[(size_t)j * W + p]; break;
							case PANEL: v = mix[0][p]; break;
							case SHADE: v = mix[1][p]; break;
							case INK:   v = mix[2][p]; break;
							case SIDE:  v = mix[3][p]; break;
							default:    paint(y, j, x - 1, x, end_x.data(), more[2].data(), true); v = more[2][p]; break;
							}
							const uint32_t l = x * broad & 3, r = 4 - l;
							to[p] = 0xFF000000 | ((((to[p] & 0xFF00FF) * r + (v & 0xFF00FF) * l) >> 2) & 0xFF00FF) | ((((to[p] & 0xFF00) * r + (v & 0xFF00) * l) >> 2) & 0xFF00);
						}
					};
					made = 0; mix_a = xs[ca]; mix_b = end_x[cb];
					smooth(first, ca, cb, d);
					if (over > 0 && first + 1 < rows)
					{
						// only where the next row differs from this one
						const uint8_t *u = &now[(size_t)first * cols], *v = u + cols;
						int da = ca, db = cb;
						while (da < db && u[da] == v[da]) da++;
						while (db > da && u[db - 1] == v[db - 1]) db--;
						if (da < db)
						{
							uint32_t *m = more[0].data();
							smooth(first + 1, std::max(ca, da - 1), std::min(cb, db + 1), m);
							for (int i = std::max(xa, xs[da]), end = std::min(p1, end_x[db]); i < end; i++) d[i] = 0xFF000000 | ((((d[i] & 0xFF00FF) * (4 - over) + (m[i] & 0xFF00FF) * over) >> 2) & 0xFF00FF) | ((((d[i] & 0xFF00) * (4 - over) + (m[i] & 0xFF00) * over) >> 2) & 0xFF00);
						}
					}
				}
				if (line_out) line_out(j, xa, p1 - xa, d + xa);
				else memcpy(&img.px[(size_t)j * W + xa], d + xa, (p1 - xa) * 4);
			}
			dirty.push_back({ xa, y0, p1 - xa, j1 - y0 });
			memcpy(o + a, n + a, b - a);
		}
		if (!part && show_held && whole && !more_to_come && !tab_held) show_held(); // the list answers to the cursor, the picture follows
	}
	if (hold) hold(false);
	if (show_held && whole && !more_to_come)
	{
		if (tab_held && sliding) { tab_ready = true; again_in = 1; } // the light piece goes on evenly
		else
		{
			if (beat && clock && !sliding && !dirty.empty()) beat(); // ahead of the lines of the TV: never half of it
			show_held();
			tab_held = false;
		}
	}
	if (all) dirty.assign(1, FeRect{ 0, 0, W, H });
	return whole;
}
