// The keyboard on the screen: which keys there are, how the cursor goes from one to the next, and how it looks. Every
// keyboard of the menu and of the tab of the community is one of these: what is changed here changes in all of them
#pragma once
#include <algorithm>
#include <stdlib.h>
#include <string>
#include <vector>

struct FeKey { enum Does { LETTER, SHIFT, SIGNS, ACCENTS, ERASE, SPACE, OK } does; std::string s; int row, at, span; }; // at, span: in halves of a key

class FeKeyboard
{
public:
	enum Kind { SEARCH, NAME, LOGIN, TALK }; // only capitals; the same with OK; letters and signs; accents and a space too
	enum Layer { SMALL, CAPITALS, SIGNS, ACCENTS, BIG_ACCENTS, MORE_SIGNS };
	enum Colour { TRAY, WHITE, BLACK };
	enum { ROWS = 5, WIDE = 20, FIRST = 10 }; // FIRST: where the cursor begins, the Q
	Kind kind; int cur, layer;

	explicit FeKeyboard(Kind k, int cursor = FIRST) : kind(k), cur(cursor), layer(k == SEARCH || k == NAME ? CAPITALS : SMALL) {}
	void reset() { *this = FeKeyboard(kind); }
	bool on_letters() const { return layer == SMALL || layer == CAPITALS; }

	std::vector<FeKey> keys() const // from the left, row after row. As many in every layer: the cursor stays where it is
	{
		static const char *const L[6][4] = {
			{ "1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm" }, { "1234567890", "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM" },
			{ "!@#$%&*()-", "_=+[]{}<>/", "\\|:;,.?'\"", "~^`°ºª¿" }, { "1234567890", "áàâãäéèêëí", "ìîïóòôõöú", "ùûüçñß?" },
			{ "1234567890", "ÁÀÂÃÄÉÈÊËÍ", "ÌÎÏÓÒÔÕÖÚ", "ÙÛÜÇÑß!" }, { "!@#$%&*()-", "_=+[]{}<>/", "\\|:;,.?'\"", "§£¡°ºª¿" } };
		std::vector<FeKey> r; const bool shifts = kind == LOGIN || kind == TALK;
		for (int row = 0; row < 4; row++)
		{
			if (row == 3 && shifts) r.push_back({ FeKey::SHIFT, layer == SIGNS ? kind == LOGIN ? "abc" : "§£¡" : layer == MORE_SIGNS ? "~^`" : layer == CAPITALS ? "abc" : layer == ACCENTS ? "ÁÉÇ" : layer == BIG_ACCENTS ? "áéç" : "ABC", 3, 0, 3 });
			int at = row < 2 ? 0 : row == 2 ? 1 : 3; const char *p = row == 3 && kind == LOGIN && layer == SIGNS ? "~^`.,-_" : L[layer][row];
			while (*p) { std::string s(1, *p++); while (((unsigned char)*p & 0xC0) == 0x80) s += *p++; r.push_back({ FeKey::LETTER, s, row, at, 2 }); at += 2; }
			if (row == 3) r.push_back({ FeKey::ERASE, "DEL", 3, 17, 3 });
		}
		const char *signs = layer == SIGNS || layer == MORE_SIGNS ? "abc" : "#@!";
		switch (kind)
		{
		case SEARCH: r.push_back({ FeKey::SPACE, "", 4, 3, 14 }); break;
		case NAME: r.push_back({ FeKey::SPACE, "", 4, 3, 11 }); r.push_back({ FeKey::OK, "OK", 4, 14, 6 }); break;
		case LOGIN: r.push_back({ FeKey::SIGNS, signs, 4, 0, 6 }); r.push_back({ FeKey::OK, "OK", 4, 14, 6 }); break;
		case TALK: r.push_back({ FeKey::SIGNS, signs, 4, 0, 3 }); r.push_back({ FeKey::ACCENTS, layer == ACCENTS || layer == BIG_ACCENTS ? "abc" : "áéç", 4, 3, 3 }); r.push_back({ FeKey::LETTER, ",", 4, 6, 2 }); r.push_back({ FeKey::SPACE, "", 4, 8, 7 }); r.push_back({ FeKey::LETTER, ".", 4, 15, 2 }); r.push_back({ FeKey::OK, "OK", 4, 17, 3 });
		}
		return r;
	}
	// One key on. Over the side it comes in again at the other; over the top or the bottom it stays, and says so
	bool move(int right, int down)
	{
		const auto k = keys(); clamp(k); const int row = k[cur].row;
		if (right) { int a = cur, b = cur; while (a && k[a - 1].row == row) a--; while (b + 1 < (int)k.size() && k[b + 1].row == row) b++; cur = right > 0 ? cur < b ? cur + 1 : a : cur > a ? cur - 1 : b; return true; }
		if (row + down < 0 || row + down >= ROWS) return false;
		to_row(k, row + down); return true;
	}
	void enter(bool from_below) { const auto k = keys(); clamp(k); to_row(k, from_below ? ROWS - 1 : 0); } // the cursor comes in from outside
	void around(int right, int down) { if (!move(right, down)) enter(down < 0); }
	// What the key under the cursor is. Those that change the letters have done it already
	FeKey press()
	{
		const auto k = keys(); clamp(k); const FeKey is = k[cur];
		if (is.does == FeKey::SHIFT) layer = layer == SIGNS ? kind == LOGIN ? SMALL : MORE_SIGNS : layer == MORE_SIGNS ? SIGNS : layer == CAPITALS ? SMALL : layer == ACCENTS ? BIG_ACCENTS : layer == BIG_ACCENTS ? ACCENTS : CAPITALS;
		if (is.does == FeKey::SIGNS) layer = layer == SIGNS || layer == MORE_SIGNS ? SMALL : SIGNS;
		if (is.does == FeKey::ACCENTS) layer = layer == ACCENTS || layer == BIG_ACCENTS ? SMALL : ACCENTS;
		return is;
	}

	// ---- how it looks: white, as a real one. Every key stands out over its black shadow, the chosen one is pressed down. In cells
	static int tall(int pitch) { return ROWS * pitch + 5; } // pitch: from a row to the next one
	// fill(x, y, w, h, colour) and text(x, y, string, colour) are of whoever draws; in the middle of w
	template <class Fill, class Text> void draw(int left, int top, int w, int pitch, const std::string &space, bool cursor, Fill fill, Text text) const
	{
		const int half = std::min(12, (w - 6) / WIDE), x = left + (w - WIDE * half) / 2 + 1, wide = WIDE * half + 6, high = ROWS * pitch + 3; fill(x - 4, top, wide, high, TRAY); fill(x - 3, top + high, wide, 2, BLACK);
		const auto k = keys();
		for (int i = 0; i < (int)k.size(); i++)
		{
			const bool on = cursor && i == cur; const int a = x + k[i].at * half, b = top + 2 + k[i].row * pitch, kw = k[i].span * half - 3, kh = pitch - 3, d = on; fill(a + 1, b + 1, kw, kh, BLACK); if (!on) fill(a, b, kw, kh, WHITE);
			std::string s = k[i].does == FeKey::SPACE ? space : k[i].s; int n = letters(s); while (n * 8 > kw + 1 && n > 1) { do s.pop_back(); while (letters(s) == n); n--; }
			text(a + d + (kw + 1 - n * 8) / 2, b + d + (kh - 7) / 2, s, on ? WHITE : BLACK);
		}
	}
private:
	static int letters(const std::string &s) { int n = 0; for (unsigned char c : s) n += (c & 0xC0) != 0x80; return n; } // also those with accents
	void clamp(const std::vector<FeKey> &k) { cur = std::max(0, std::min(cur, (int)k.size() - 1)); }
	void to_row(const std::vector<FeKey> &k, int row) // the nearest one there
	{
		const int c = k[cur].at * 2 + k[cur].span; int best = -1, how = 1000;
		for (int i = 0; i < (int)k.size(); i++) if (k[i].row == row) { const int l = k[i].at * 2, r = l + k[i].span * 2, d = c >= l && c <= r ? 0 : std::min(abs(c - l), abs(c - r)); if (d < how) { how = d; best = i; } }
		if (best >= 0) cur = best;
	}
};
