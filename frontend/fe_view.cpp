#include "fe_view.h"
#include "fe_signs.h"
#include "fe_text.h"

#include <string.h>
#include <strings.h>
#include <algorithm>

void fe_game_background(FeImage &bg, int w, int h, const FeImage *game, int gw, int gh)
{
	bg.resize(w, h);
	std::fill(bg.px.begin(), bg.px.end(), 0xFF000000);
	if (!game || !game->ok() || gw <= 0 || gh <= 0) return;
	const int x0 = (w - gw) / 2, y0 = (h - gh) / 2;
	std::vector<int> sx(w, -1);
	for (int x = std::max(0, x0); x < std::min(w, x0 + gw); x++) sx[x] = (int)((int64_t)(x - x0) * game->w / gw);
	for (int y = std::max(0, y0); y < std::min(h, y0 + gh); y++)
	{
		const uint32_t *s = &game->px[(size_t)((int64_t)(y - y0) * game->h / gh) * game->w];
		uint32_t *d = &bg.px[(size_t)y * w];
		for (int x = 0; x < w; x++) if (sx[x] >= 0) // dimmed, so that the menu stands out
		{
			const uint32_t p = s[sx[x]];
			d[x] = 0xFF000000 | (((p & 0xFF00FF) * 115 >> 8) & 0xFF00FF) | (((p & 0xFF00) * 115 >> 8) & 0xFF00);
		}
	}
}

static const int BOX = 186;            // game box in the main menu
static const int WIDE = 240, GAP = 2;  // during a game, and the space between it and the list

enum { WHITE, DIM, RED, NAVY, BLUE, YELLOW, GREEN, NIGHT };
static const uint32_t colours[] = { 0xFFFFFFFF, 0xFFCC9C9C, 0xFFC8283A, 0xFF3C3B6E, 0xFF1C4AA8, 0xFFFFD020, 0xFF159048, 0xFF101010 };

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
static int dot_of(int ow) { return std::max(1, ow >> 9); }
static int line_of(int oh) { return oh < 320 ? 1 : oh < 640 ? 2 : oh < 960 ? 3 : oh < 1280 ? 4 : 5; }

void fe_window(int ow, int oh, int h, int &x, int &y)
{
	x = (ow / dot_of(ow) - 256 - GAP - WIDE) / 2;
	y = (oh / line_of(oh) - h) / 2;
}

// One byte for each letter: Latin-1, the rest is drawn as a question mark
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

// Lines of at most n letters, broken at spaces where possible
static std::vector<std::string> wrap(std::string s, int n)
{
	std::vector<std::string> o;
	n = std::max(1, n);
	while ((int)s.size() > n)
	{
		size_t cut = s.rfind(' ', n);
		if (cut == std::string::npos || (int)cut < n / 3) cut = n;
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

// The eight columns of a letter, bit 1 is its top row. The font has no accents: they are put on
// its letters. Capitals leave no room for them and lose a row
void FeView::columns(unsigned char ch, uint16_t *c)
{
	static const char *base = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
	//                         `'^~":  ,`'^"`'^" ~`'^~" /`'^"'  the same for small letters
	static const char *marks = "`'^~\"o ,`'^\"`'^\" ~`'^~\" /`'^\"' ";
	if (ch < 0xC0) { for (int i = 0; i < 8; i++) c[i] = font[ch][i] << 1; return; }
	const char b = base[ch - 0xC0], m = marks[(ch - 0xC0) & 31];
	const bool capital = b >= 'A' && b <= 'Z';
	int from = 8, to = 0;
	for (int i = 0; i < 8; i++)
	{
		unsigned v = font[(unsigned char)b][i];
		if (b == 'i' && m != ' ') v &= ~3u; // no dot below another mark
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
	case ',': c[mid] |= 1 << 8; c[mid + 1] |= 1 << 8; break;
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
	fill(x, y, w, 11, s.menu_core ? INK : TINT);
	const std::string what = std::string(s.query) + "_", name = naming ? T("Name: ") : s.hint[0] ? plain(s.path) + ": " : T("Search: "); // in one console, or in all
	const bool titled = (s.menu_core || naming) && (int)(name.size() + what.size() + count.size() + 1) * 8 + 12 <= w;
	const std::string line = (titled ? name : "") + what, hint = naming ? "" : plain(s.hint);
	text(x + 6, y + 2, line, on);
	const int hint_x = x + w - 6 - (int)(hint.size() + (count.empty() ? 0 : count.size() + 2)) * 8;
	if (hint_x >= x + 6 + (int)(line.size() + 2) * 8) text(hint_x, y + 2, hint, on);
	text(x + w - 6 - (int)count.size() * 8, y + 2, count, on);
	for (int k = 0; k <= FE_KB_DEL; k++)
	{
		const int kx = left + k % FE_KB_COLS * step, ky = y + 14 + k / FE_KB_COLS * 10, kw = k == FE_KB_DEL ? step * 3 : step;
		const std::string t = k == FE_KB_DEL ? T("DEL") : std::string(1, (char)(k < 26 ? 'A' + k : '0' + k - 26));
		if (k == s.kb) fill(kx, ky - 1, kw, 10, bar);
		text(kx + (kw - (int)t.size() * 8) / 2, ky, t, k == s.kb ? on : INK);
	}
	const int more = naming ? 11 : 0;
	for (int k = FE_KB_SPACE; naming && k <= FE_KB_OK; k++)
	{
		const std::string t = T(k == FE_KB_OK ? "OK" : "SPACE");
		const int kx = left + (k - FE_KB_SPACE) * 7 * step, kw = 6 * step;
		if (k == s.kb) fill(kx, y + 43, kw, 10, bar);
		text(kx + (kw - (int)t.size() * 8) / 2, y + 44, t, k == s.kb ? on : INK);
	}
	fill(x, y + 45 + more, w, 1, s.menu_core ? INK : TINT);
	return 47 + more;
}

// The rows of the filter. Left and right change the selected one
int FeView::fields(const FeState &s, int x, int y, int w)
{
	const std::string count = s.message[0] ? "" : std::to_string(s.total), name = plain(s.path);
	fill(x, y, w, 11, INK);
	text(x + 6, y + 2, name, on);
	text(x + w - 6 - (int)count.size() * 8, y + 2, count, on);
	std::string hint = plain(s.hint);
	const int room = (w - 90 - 14) / 8 - (int)count.size();
	if ((int)hint.size() > room) hint = hint.substr(0, hint.find("  ")); // the first of the two
	text(x + 90, y + 2, fit(hint, room), on);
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

void FeView::list(const FeState &s, int x, int y, int w, int h, int step, int left, int right)
{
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
		if (e.fav) star(x + left - 8, ly, sel && s.menu_core ? on : COLOURS + YELLOW);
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
	if (s.letter) // jumping from letter to letter
	{
		const int size = 64, lx = x + (w - size) / 2, ty = y + (h - size) / 2;
		fill(lx - 1, ty - 1, size + 2, size + 2, on);
		fill(lx, ty, size, size, bar);
		const unsigned char *g = font[(unsigned char)s.letter];
		int a = 7, b = 0; // columns in use
		for (int i = 0; i < 8; i++) if (g[i]) { a = std::min(a, i); b = std::max(b, i); }
		const int gx = lx + (size - (b - a + 1) * 6) / 2;
		for (int i = a; i <= b; i++) for (int j = 0; j < 8; j++) if (g[i] >> j & 1) fill(gx + (i - a) * 6, ty + 11 + j * 6, 6, 6, on);
	}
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

void FeView::prepare(const FeCover &c)
{
	if (!c.img.ok()) return;
	int w, h, cw, ch, box_h;
	float shape, px, py;
	{ std::lock_guard<std::mutex> l(room_lock); w = room.w; h = room.h; box_h = room.box_h; shape = room.pixel; px = room.px; py = room.py; }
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
	if (usual) { std::lock_guard<std::mutex> l(room_lock); room.w = w; room.h = h; room.pixel = pixel; room.px = (float)img.w / cols; room.py = (float)img.h / rows; }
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
	if (t.size() > 3) t.resize(3);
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
	const int k = s.selected - s.first, chars = (w - 12) / 8, label = 8;
	if (!card && (k < 0 || k >= s.count)) { note(s, nullptr, x, y, w, h); return; }
	const FeEntry &e = card ? *card : s.entry[k];
	const FeCover *c = side.data;
	const bool art_ok = c && c->img.ok(), system = side.key[0] == '!';
	if (!card && (system || (!e.game && !art_ok))) { note(s, &e, x, y, w, h, system && art_ok ? c : nullptr, system && side.pending); return; }

	std::vector<std::string> name = wrap(plain(no_zip(e.name)), chars);
	if (name.size() > 3) name.resize(3);
	const int ah = std::max(16, h - 8 - 26 - 62), bar_h = (int)name.size() * 10 + 5, manual_h = 15;
	const int left = h - ah - bar_h - 14;
	struct Line { std::string label, value; };
	std::vector<Line> facts;
	bool manual = false;
	if (c) for (auto &i : c->info) manual |= !i.compare(0, 6, "Manual");
	if (s.page || s.search == FE_NAMING) manual = false; // X does something else there
	const int top = manual ? manual_h : 0; // the notice takes its room from the picture, never from the facts
	for (int pass = 0; c && pass < 2 && (!pass || (int)facts.size() * 9 > left + 1); pass++)
	{
		facts.clear();
		for (auto &i : c->info)
		{
			if (!i.compare(0, 6, "Manual")) continue;
			if (pass && !i.compare(0, 6, "Studio")) continue; // the first to go when there is no room
			if ((int)i.size() <= label) { facts.push_back({ "", plain(i) }); continue; }
			std::string word = i.substr(0, label), l, value = i.substr(label);
			while (word.back() == ' ') word.pop_back();
			l = T(word.c_str());
			if (word == "Region" || word == "Version") value = tr_list(value);
			if (word == "Genre") value = tr_list(value, " / ");
			for (auto &v : wrap(plain(value), chars - label)) { facts.push_back({ l, v }); l.clear(); }
		}
	}

	if (art_ok) picture(*c, x + 6, y + 4 + top, w - 12, ah - top);
	else if (c && c->stand && c->stand->img.ok()) picture(*c->stand, x + 6, y + 4 + top, w - 12, ah - 11 - top, false);
	if (!art_ok && (!side.pending || (c && c->stand))) { const std::string t = T(s.getting ? "Downloading..." : "No artwork"); text(x + (w - (int)t.size() * 8) / 2, y + ah - 5, t, COLOURS + DIM); }

	int ly = y + ah + 8;
	fill(x, ly, w, bar_h, bar);
	for (size_t i = 0; i < name.size(); i++) text(x + (w - (int)name[i].size() * 8) / 2, ly + 3 + (int)i * 10, name[i], on);
	ly += bar_h + 5;
	const int step = (int)facts.size() * 10 <= left ? 10 : 9;
	for (auto &i : facts)
	{
		if (ly + 8 > y + h) break;
		text(x + 6, ly, i.label, COLOURS + DIM);
		text(x + 6 + (i.label.empty() && facts.size() == 1 ? 0 : label * 8), ly, i.value);
		ly += step;
	}
	if (manual)
	{
		const std::string t = "X: " + T("Read the manual");
		const int size = 11, all = (int)(size / pixel + .5f) + 6 + (int)t.size() * 8, sx = x + (w - all) / 2;
		fill(x, y, w, manual_h, COLOURS + YELLOW);
		text(sx + sign(sx, y + 2, size, SIGN_DOCS, ON_YELLOW) + 6, y + 4, t, COLOURS + NIGHT);
	}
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
	const int k = s.selected - s.first, chars = (w - 10) / 8;
	fill(x, y, w, h, TINT);
	fill(x + 1, y + 1, w - 2, h - 2, DROP);
	if (s.search != FE_NAMING && (k < 0 || k >= s.count)) { note(s, nullptr, x, y, w, h); return; }
	const FeEntry &e = s.page || s.search == FE_NAMING ? s.card : s.entry[k];
	const FeCover *c = side.data;
	const bool picture = c && c->img.ok(), system = side.key[0] == '!';
	if (system || (!e.game && !picture)) { note(s, &e, x, y, w, h, system && picture ? c : nullptr, system && side.pending); return; }

	const auto fact = [&](const char *label) -> std::string
	{
		if (c) for (auto &i : c->info) if (i.size() > 8 && !i.compare(0, strlen(label), label)) return plain(i.substr(8));
		return "";
	};
	std::string genre, players = fact("Players"), maker = fact("Maker"), region = fact("Region");
	const std::string studio = fact("Studio");
	if (c) for (auto &i : c->info) if (!i.compare(0, 5, "Genre")) genre = plain(tr_list(i.substr(8), " / "));
	for (auto *cut : { " (", " /", " and ", " with " }) genre = genre.substr(0, genre.find(cut));
	players = players.substr(0, players.find_first_not_of("0123456789-"));
	if (!players.empty()) players += "P";
	if (!studio.empty() && (int)(maker.size() + studio.size()) + 3 <= chars) maker += " / " + studio;

	// Bottom to top; the artwork gets what is left. Lines without contents keep their place, so
	// nothing moves when the facts arrive
	int ly = y + h - 4, left = x + 5, right = x + w - 5;
	std::vector<std::string> facts = { fact("Year"), genre, players };
	while (!region.empty())
	{
		const size_t n = region.find(',');
		const std::string one = region.substr(0, n);
		region = n == std::string::npos ? "" : region.substr(region.find_first_not_of(", ", n));
		if (right - 24 > x + w - 5 - 3 * 27 && flag(right - 24, ly - 12, one)) right -= 27;
		else facts.push_back(T(one.c_str()));
	}
	facts.push_back(plain(tr_list(fact("Version"))));
	facts.push_back(fact("Played"));
	for (auto &t : facts)
	{
		const int tw = (int)t.size() * 8 + 6;
		if (t.empty() || left + tw > right) continue;
		fill(left, ly - 12, tw, 12, TINT);
		text(left + 3, ly - 10, t, COLOURS + WHITE);
		left += tw + 3;
	}
	ly -= 14 + 9;
	text(x + 5, ly, fit(maker, chars), COLOURS + DIM);
	// region and version are shown below already
	std::string title = plain(no_zip(e.name));
	for (auto *cut : { " (", " [" }) { const size_t n = title.find(cut); if (n && n != std::string::npos) title.resize(n); }
	std::vector<std::string> t = wrap(title, chars);
	if (t.size() > 3) t.resize(3);
	ly -= (int)t.size() * 9;
	for (size_t i = 0; i < t.size(); i++) text(x + 5, ly + (int)i * 9, t[i], COLOURS + WHITE);

	if (picture) this->picture(*c, x + 4, y + 3, w - 8, ly - y - 6);
	else if (!side.pending) { const std::string t = T(s.getting ? "Downloading..." : "No artwork"); text(x + (w - (int)t.size() * 8) / 2, (y + ly) / 2 - 4, t); }
	if (!fact("Manual").empty() && !s.page && s.search != FE_NAMING)
	{
		const std::string t = "X: " + T("Manual");
		const int tw = 13 + (int)t.size() * 8 + 6;
		fill(x + 1, y + 1, tw, 13, COLOURS + YELLOW);
		text(x + 4 + sign(x + 4, y + 2, 10, SIGN_DOCS, ON_YELLOW) + 3, y + 4, t, COLOURS + NIGHT);
	}
}

int FeView::sign(int x, int y, int h, int id, int look)
{
	const int w = std::max(1, (int)(h / pixel + .5f));
	if (x < 0 || y < 0 || x + w > cols || y + h > rows || signs.size() >= 256 - SIGNS) return w;
	signs.push_back({ { x, y, w, h }, id, look });
	fill(x, y, w, h, SIGNS + (int)signs.size() - 1);
	return w;
}

void FeView::ink_of(int id, int w, int h)
{
	if (id == ink_id && w == ink_w && h == ink_h) return;
	ink_id = id; ink_w = w; ink_h = h;
	ink.assign((size_t)w * h, 0);
	const int n = id == SIGN_CAT ? FE_CAT : FE_SIGN;
	const unsigned char *m = id == SIGN_CAT ? fe_cat[0] : fe_signs[id];
	// the share of every pixel that is covered
	for (int j = 0; j < h; j++) for (int i = 0; i < w; i++)
	{
		const float x0 = (float)i * n / w, x1 = (float)(i + 1) * n / w, y0 = (float)j * n / h, y1 = (float)(j + 1) * n / h;
		float sum = 0;
		for (int y = (int)y0; y < n && y < y1; y++) for (int x = (int)x0; x < n && x < x1; x++)
		{
			const float a = (std::min(x + 1.f, x1) - std::max((float)x, x0)) * (std::min(y + 1.f, y1) - std::max((float)y, y0));
			sum += a * (m[(y * n + x) / 2] >> (x & 1 ? 0 : 4) & 15);
		}
		ink[(size_t)j * w + i] = (uint8_t)std::min(255.f, sum * 17 / ((x1 - x0) * (y1 - y0)) + .5f);
	}
}

// The bar on top: name, network, other icons, date and time, each in its own cell
void FeView::header(const FeState &s, int x, int y, int w, int h, bool wide)
{
	fill(x, y, w, h, INK);
	const int ty = y + (h - 8) / 2;
	int left = x + 6;
	if (wide)
	{
		left += sign(left, ty - 1, 9, SIGN_CAT, ON_INK) + 5; // as high as the name
	}
	const std::string who = wide ? "MiSTer Hi" : "MiSTer";
	text(left, ty, who, PANEL);
	left += (int)who.size() * 8 + 6;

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

	struct Cell { std::string t; int chars; };
	std::vector<Cell> cells;
	if (wide)
	{
		const std::string ip = (net.empty() ? "" : net + " ") + (s.ip[0] ? std::string("IP ") + s.ip : T("No network"));
		if (s.no_ip) icons = net + icons;
		else cells.push_back({ ip, std::max(18, (int)ip.size()) }); // the others stay in place when it changes
	}
	else icons = net + icons;
	for (auto *t : { &icons, &date, &clock }) if (!t->empty()) cells.push_back({ *t, (int)t->size() });
	const auto left_over = [&] { int r = x + w - left; for (auto &c : cells) r -= c.chars * 8 + 1; return r; };
	if (left_over() < 0 && clock.size() == 8) { cells.back().t.resize(5); cells.back().chars = 5; } // a narrow menu: no seconds
	int room = left_over();
	for (size_t i = 0; i < cells.size(); i++)
	{
		const int pad = std::max(0, room) / (int)(cells.size() - i), cw = cells[i].chars * 8 + pad;
		room -= pad;
		fill(left, y, 1, h, PANEL);
		text(left + 1 + (cw - (int)cells[i].t.size() * 8) / 2, ty, cells[i].t, PANEL);
		left += cw + 1;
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
		std::string hint = s.asking ? "" : plain(s.hint);
		if (!s.shots && (int)(plain(title).size() + hint.size() + count.size()) + 4 > (lw - 24) / 8) hint.clear(); // the name comes first
		title = brief(title, (lw - 24) / 8 - (int)count.size() - (hint.empty() ? 0 : (int)hint.size() + 2));
		text(x + 8, y + 3, title, on);
		text(x + 8 + ((int)title.size() + 2) * 8, y + 3, hint, on);
		text(x + lw - 8 - (int)count.size() * 8, y + 3, count, on);
	}
	top += 3;
	const int lines = (h - top) / step;
	for (int i = 0; i < lines && s.search != FE_NAMING; i += 2) fill(x, y + top + i * step - 1, lw, step, SHADE);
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
	const int bx = x + w - box;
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
	fill(x, y - 2, 24, 14, BLACK); // all the room beside the tabs, up to the bar on top
	fill(to, y - 2, right, 14, BLACK);
	text(x + 8, y + 2, "L", INK);
	text(to + (right - 8) / 2, y + 2, "R", INK);
	for (int i = 0; i < FE_TABS; i++)
	{
		const std::string n = upper(T(names[i]));
		if (i == at) fill(from + i * each, y, each, 12, INK);
		text(from + i * each + (each - (int)n.size() * 8) / 2, y + 2, n, i == at ? PANEL : INK);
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

void FeView::settings(const FeState &s, int x, int y, int w, int h)
{
	int heads = 0;
	for (int i = 1; i < s.rows; i++) heads += s.row[i].head[0] != 0; // the first group needs no title
	int title = 11, step = 11, gap = 2;
	const int lines = s.narrow > 2 ? 3 : 2; // of the explanation
	const auto all = [&] { return s.rows * step + heads * (title + gap) + 5 + lines * 9; };
	while (all() > h && (gap > 1 || step > 9 || title > 9)) { if (step > 9) step--; else if (title > 9) title--; else gap--; }

	// groups move out at the top when there is no room for all
	int from = 0, over = all() - h;
	for (int i = 0; i < s.row_at && over > 0; i++) if (i - from > 0 && s.row[i].head[0] && s.row_at - i > 2) { over -= (i - from) * step + title + gap; from = i; }
	const int end = y + h - 4 - lines * 9;
	int ly = y;
	for (int i = from; i < s.rows; i++)
	{
		const auto &r = s.row[i];
		if (r.head[0])
		{
			if (i > from) ly += gap;
			if (ly + title + step > end) break;
			heading(x, ly, w, r.head);
			ly += title;
		}
		if (ly + step > end) break;
		const bool sel = i == s.row_at;
		const int c = sel ? PANEL : INK, ty = ly + (step - 8) / 2, right = x + w - 8;
		if (sel) fill(x, ly, w, step, INK);
		text(x + 8, ty, plain(r.name), c);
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
		else { const std::string v = plain(r.value); text(right - (int)v.size() * 8, ty, v, c); }
		ly += step;
	}
	fill(x + 2, end, w - 6, 1, COLOURS + DIM);
	const std::vector<std::string> note = wrap(plain(s.note), (w - 6) / 8);
	for (int i = 0; i < lines && i < (int)note.size(); i++) text(x + 2, end + 4 + i * 9, note[i], COLOURS + DIM);
}

// The folders have the names the player gave them
static int sign_of(const std::string &folder)
{
	static const struct { const char *name; int sign; } signs[] = { { "arcade", SIGN_ARCADE }, { "computer", SIGN_COMPUTER }, { "console", SIGN_CONSOLE }, { "llapi", SIGN_CONSOLE }, { "favorites", SIGN_FAVORITES }, { "utility", SIGN_UTILITY } };
	for (auto &i : signs) if (!strncasecmp(folder.c_str(), i.name, strlen(i.name))) return i.sign;
	return SIGN_FOLDER;
}

// osd: a window of the stock menu takes the place of the contents
void FeView::main_menu(const FeState &s, const FeSide &side, const FeOsdText *osd)
{
	static const char *extras[FE_EXTRAS] = { "Continue", "Search", "Filter", "Random game", "My lists", "Recent", "Screenshots", "Manuals and PDF", "Scripts", "Settings", "Restart" };
	static const int signs[FE_EXTRAS] = { SIGN_CONTINUE, SIGN_SEARCH, SIGN_FILTER, SIGN_RANDOM, SIGN_LISTS, SIGN_RECENT, SIGN_SHOTS, SIGN_DOCS, SIGN_SCRIPTS, SIGN_SETTINGS, SIGN_RESTART };
	static const char *about[FE_EXTRAS] = { "", "Find a game by its name", "Games by genre, year, players", "", "Most played, collections", "Cores and games used lately", "The pictures you have taken", "Read the files of the docs folder", "Update and other tools", "", "" };
	const int w = 500 - 25 * s.narrow, h = std::max(208, std::min(240, rows - 26)), head = 14, x = (cols - w) / 2, y = (rows - h) / 2;
	int by = y + head + 2, bh = h - head - 2;
	const bool root = !s.path[0];

	fill(x, y, w, h, PANEL);
	header(s, x, y, w, head, true);
	if (s.page && !osd) { page(s, x, by - 1, w, bh + 1, side); return; }
	if (!root && s.games && !osd) { games_menu(s, x, by - 1, w, bh + 1, side); return; }

	const std::string path = s.path;
	std::string open = path.substr(0, path.find('/'));
	if (open[0] == '_') open.erase(0, 1);
	const auto favorites = [&](const char *name) { return !strcasecmp(name, "Favorites"); };
	const int tab = root && s.extra >= 0 ? s.extra < FE_TOP ? FE_TAB_LIBRARY : FE_TAB_MISTER : s.tool ? FE_TAB_MISTER :
		favorites(root ? s.selected >= 0 && s.selected < s.root_count ? s.root[s.selected] : "" : open.c_str()) ? FE_TAB_LIBRARY : FE_TAB_SYSTEMS;
	tabs(x, by, w, tab);
	by += 13;
	bh -= 13;

	// Folders on the left, contents on the right
	const int lx = x + 5, lw = 190 - 10 * s.narrow, rx = lx + lw + 6, rw = x + w - rx - 4;
	struct Item { std::string name; int extra, sign, count; };
	std::vector<Item> items;
	const auto entry = [&](int i) { items.push_back({ tr(extras[i]), i, signs[i], s.extra_num[i] }); };
	int current = -1;
	const auto put = [&](int i)
	{
		if (root ? s.extra < 0 && i == s.selected : open == s.root[i]) current = (int)items.size();
		items.push_back({ tr(s.root[i]), -1, sign_of(s.root[i]), s.root_num[i] });
	};
	if (tab == FE_TAB_LIBRARY) for (int i = s.has_last ? FE_CONTINUE : FE_CONTINUE + 1; i < FE_TOP; i++) entry(i);
	if (tab != FE_TAB_MISTER) for (int i = 0; i < s.root_count; i++) if (favorites(s.root[i]) == (tab == FE_TAB_LIBRARY)) put(i);
	if (tab == FE_TAB_MISTER) for (int i = FE_TOP; i < FE_EXTRAS; i++) entry(i);
	const int n = (int)items.size(), avail = bh - 5, top = by + 3;
	const int chosen = root ? s.extra : s.tool ? s.tool : -1;
	if (chosen >= 0) for (int i = 0; i < n; i++) if (items[i].extra == chosen) current = i;
	int step = 16;
	while (step > 9 && n * step > avail) step--;

	// Without room for all, the first ones go until the cursor and the one after it can be seen
	int skip = 0;
	const auto down_to = [&](int last) { return (last - skip + 1) * step; };
	while (skip < current && down_to(std::min(current + 1, n - 1)) > avail) skip++;
	int yy = top;
	for (int i = skip; i < n; i++)
	{
		const Item &e = items[i];
		if (yy + step > top + avail) break;
		const bool lit = i == current; // also while the cursor is on the right
		const int size = std::min({ 10, step, (int)(13 * pixel) }), c = lit ? PANEL : INK;
		if (lit) fill(lx, yy, lw, step, INK);
		if (!s.no_icons) sign(lx + (s.narrow > 2 ? 3 : 5), yy + (step - size) / 2, size, e.sign, lit ? ON_INK : ON_PANEL);
		const int ink_x = s.no_icons ? 8 : s.narrow > 2 ? 19 : 22, chars = (lw - ink_x - 2) / 8;
		const std::string name = fit(plain(e.name), std::min(20, chars)), count = e.count ? std::to_string(e.count) : "";
		text(lx + ink_x, yy + (step - 8) / 2, name, c);
		if ((int)(name.size() + count.size()) < std::min(20, chars)) text(lx + lw - 6 - (int)count.size() * 8, yy + (step - 8) / 2, count, lit ? PANEL : COLOURS + DIM);
		yy += step;
	}
	fill(lx + lw + 2, by + 3, 1, bh - 6, INK);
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

	int ly = by + 6, lh = bh - 10;
	if (!root)
	{
		// deeper than the entry on the left: which folder this is
		const size_t slash = path.find_last_of('/');
		if (slash != std::string::npos) { heading(rx, top, rw, path.substr(slash + 1)); ly += 9; lh -= 9; }
		list(s, rx, ly, rw, lh, 10);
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
			const bool dice = s.extra == FE_RANDOM;
			game_box(s, rx - 2, by - 1, rw + 6, bh + 1 - (dice ? 13 : 0), side, &s.card);
			if (s.card.fav) star(rx + 4, by + 4, COLOURS + YELLOW);
			const std::string t = T("Left or right for another one");
			if (dice) text(rx + (rw - (int)t.size() * 8) / 2, by + bh - 11, t);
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
	if (!side.pending) folder = side.data ? side.data->info : std::vector<std::string>();
	for (size_t i = 0; i < folder.size() && (int)i < lh / 10; i++)
	{
		const std::string &f = folder[i]; // name, tab, date
		size_t t = f.find('\t');
		std::string name = plain(f.substr(0, t)), tag = t == std::string::npos ? "" : f.substr(t + 1);
		bool more = (int)i == lh / 10 - 1 && i + 1 < folder.size();
		if (more) { name = "..."; tag.clear(); }
		text(rx + 6, ly + (int)i * 10, fit(name, rw / 8 - 2 - (int)tag.size()));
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

void FeView::render(const FeState &s, const FeOsdText &osd, const FeImage &bg, unsigned bg_id, int ow, int oh, const FeSide &side)
{
	const int W = bg.w, H = bg.h;
	dirty.clear();

	// Low resolutions are for 4:3 screens
	const int dot = dot_of(ow), line = line_of(oh);
	cols = ow / dot; rows = oh / line;
	pixel = (oh <= 576 ? 4.f / 3 * oh / ow : 1.f) * dot / line;

	const char *console = s.place[0] ? s.place : s.core;
	tint = s.menu_core ? 0 : tint_of(console);
	bar = s.menu_core ? INK : TINT;
	on = s.menu_core ? PANEL : COLOURS + WHITE;
	std::string key = std::to_string(tint) + "," + std::to_string(bg_id) + "," + std::to_string(W) + "," + std::to_string(H) + "," + std::to_string(ow) + "," + std::to_string(oh) + "," + std::to_string(s.menu_core ? s.clear : 0);
	const bool all = key != bg_key;
	if (all) { bg_key = key; img = bg; last.assign((size_t)cols * rows, BACK); art_key.clear(); }

	now.assign((size_t)cols * rows, BACK);
	signs.clear();
	art.c = nullptr;
	const auto X = [&](int x) { return (int)((int64_t)x * W / cols); };
	const auto Y = [&](int y) { return (int)((int64_t)y * H / rows); };
	int drop_x = 0, drop_y = 0;
	if (!s.menu_core)
	{
		// The list has the size of the stock OSD, and the box the height of the list
		const int h = s.size * 8;
		int x, y;
		fe_window(ow, oh, h, x, y);
		fill(x, y, 256, h, PANEL);
		strip(x, y, h, plain(console));
		const int top = s.search ? above(s, x + 20, y, 256 - 20) : 0;
		list(s, x + 22, y + top, 256 - 22, h - top, 8, 9, 10);
		const int bx = x + 256 + GAP;
		drop_x = bx; drop_y = y;
		backdrop(bx, y, WIDE, h, side);
		play_box(s, bx, y, WIDE, h, side);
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

	// Same mix as sys/osd.v: the picture at 1/8 with a tint, letters nearly white. Behind the main
	// menu, where lists are long and wallpapers may be white, the picture is at 1/16
	// or as much more as the player wants
	static const uint32_t clears[FE_CLEARS] = { 16, 38, 64, 90, 128 }; // of 256
	const uint32_t show = s.menu_core ? clears[s.clear] : 32, dim_tint = s.menu_core ? 0x1A0004 : 0x200000;
	const auto behind = [&](uint32_t f, uint32_t t) { return ((((f & 0xFF00FF) * show >> 8) & 0xFF00FF) | (((f & 0xFF00) * show >> 8) & 0xFF00)) + t; };
	std::string art_now = art.c ? (art.c == side.data ? side.key : std::to_string((size_t)art.c)) + "," + std::to_string(art.r.x) + "," + std::to_string(art.r.y) + "," + std::to_string(art.r.w) : "";
	bool paint = art_now != art_key;
	if (!(signs == last_signs)) // the same value may stand for another part of the drawing
		for (auto &g : signs) for (int y = g.r.y; y < g.r.y + g.r.h; y++) memset(&last[(size_t)y * cols + g.r.x], BACK, g.r.w);
	last_signs = signs;
	for (int y = 0; y < rows; y++)
	{
		const uint8_t *n = &now[(size_t)y * cols], *o = &last[(size_t)y * cols];
		if (!memcmp(n, o, cols)) continue;
		int a = cols, b = 0;
		const int y0 = Y(y), y1 = Y(y + 1);
		for (int x = 0; x < cols;)
		{
			if (n[x] == o[x]) { x++; continue; }
			int e = x + 1;
			while (e < cols && n[e] == n[x] && n[e] != o[e]) e++;
			const int x0 = X(x), x1 = X(e);
			if (n[x] >= SIGNS)
			{
				const Sign &g = signs[n[x] - SIGNS];
				const int gx = X(g.r.x), gy = Y(g.r.y), gw = X(g.r.x + g.r.w) - gx, gh = Y(g.r.y + g.r.h) - gy;
				ink_of(g.id, gw, gh);
				for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++)
				{
					const uint32_t f = bg.px[(size_t)j * W + i], dark = behind(f, dim_tint), light = ((f >> 3) & 0x1F1F1F) + 0xE0C0C0;
					const uint32_t v = g.look == ON_PANEL ? light : g.look == ON_YELLOW ? colours[NIGHT] : dark, u = g.look == ON_PANEL ? dark : g.look == ON_YELLOW ? colours[YELLOW] : light, k = ink[(size_t)(j - gy) * gw + i - gx];
					uint32_t p = 0xFF000000;
					for (int c = 0; c < 24; c += 8) p |= ((v >> c & 255) * k + (u >> c & 255) * (255 - k)) / 255 << c;
					img.px[(size_t)j * W + i] = p;
				}
				a = std::min(a, x); b = std::max(b, e);
				x = e;
				continue;
			}
			for (int j = y0; j < y1; j++)
			{
				const uint32_t *f = &bg.px[(size_t)j * W];
				uint32_t *d = &img.px[(size_t)j * W];
				switch (n[x])
				{
				case BACK:  memcpy(d + x0, f + x0, (x1 - x0) * 4); break;
				case PANEL: for (int i = x0; i < x1; i++) d[i] = behind(f[i], 0xFF000000 | dim_tint); break;
				case SHADE: for (int i = x0; i < x1; i++) d[i] = behind(f[i], 0xFF38141A); break;
				case INK:   for (int i = x0; i < x1; i++) d[i] = ((f[i] >> 3) & 0x1F1F1F) + 0xFFE0C0C0; break;
				case BLACK: std::fill(d + x0, d + x1, 0xFF000000); break;
				case DROP:
					if (j > y0) { memcpy(d + x0, d + x0 - W, (x1 - x0) * 4); break; }
					for (int c = x; c < e; c++) std::fill(d + X(c), d + X(c + 1), drop.px[(size_t)(y - drop_y) * drop.w + c - drop_x]);
					break;
				case TINT:  std::fill(d + x0, d + x1, tint); break;
				case ART:   break;
				default:    std::fill(d + x0, d + x1, colours[n[x] - COLOURS]); break;
				}
			}
			if (n[x] == ART) paint = true;
			a = std::min(a, x); b = std::max(b, e);
			x = e;
		}
		if (a < b) dirty.push_back({ X(a), y0, X(b) - X(a), y1 - y0 });
	}
	if (paint && art.c)
	{
		const int x0 = X(art.r.x), y0 = Y(art.r.y), w = X(art.r.x + art.r.w) - x0, h = Y(art.r.y + art.r.h) - y0;
		const bool boxed = !s.menu_core;
		FeImage &sc = art.c->scaled;
		if (sc.w != w || sc.h != h) fe_scale(art.c->img, sc, w, h);
		for (int j = 0, cy = art.r.y; j < h && sc.ok(); j++)
		{
			while (cy + 1 < rows && Y(cy + 1) <= y0 + j) cy++;
			const uint8_t *cell = &now[(size_t)cy * cols];
			const uint32_t *s = &sc.px[(size_t)j * w], *f = &bg.px[(size_t)(y0 + j) * W + x0];
			const uint32_t *g = boxed ? &drop.px[(size_t)std::min(drop.h - 1, (y0 + j) * rows / H - drop_y) * drop.w] : nullptr;
			uint32_t *d = &img.px[(size_t)(y0 + j) * W + x0];
			for (int i = 0, cx = art.r.x; i < w; i++)
			{
				while (cx + 1 < cols && X(cx + 1) <= x0 + i) cx++;
				if (cell[cx] != ART) continue; // something lies over it
				const uint32_t t = 255 - (s[i] >> 24);
				if (!t) { d[i] = s[i]; continue; }
				const uint32_t p = boxed ? g[std::min(drop.w - 1, (x0 + i) * cols / W - drop_x)] & 0xFFFFFF : behind(f[i], dim_tint); // what is behind shows through
				d[i] = (0xFF000000 | (s[i] & 0xFFFFFF)) + ((((p >> 16) * t / 255) << 16) | (((p >> 8 & 255) * t / 255) << 8) | ((p & 255) * t / 255));
			}
		}
		dirty.push_back({ x0, y0, w, h });
	}
	art_key = art_now;
	last.swap(now);
	if (all) dirty.assign(1, FeRect{ 0, 0, W, H });
}
