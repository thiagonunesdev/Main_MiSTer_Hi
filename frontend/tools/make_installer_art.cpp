// The letters and the logo of the installer's screen, for the text screen of Linux: make_installer_art <logo.png> <folder>
// For each size of a cell a file: ten lines with the logo, then the font (PSF2). make_installer_art.js puts them into the installer
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"
#include "fe_osd_tr.h"
#include <algorithm>
#include <functional>
#include <map>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
extern unsigned char charfont[256][8];
typedef std::vector<uint8_t> Tile; // a byte for each dot

static const struct { int w, h, lx, ly, tx, ty; } SIZE[] = { { 16, 32, 2, 3, 3, 3 }, { 16, 24, 2, 2, 2, 2 }, { 12, 24, 1, 2, 2, 2 }, { 16, 16, 2, 1, 2, 1 }, { 8, 16, 1, 2, 2, 2 }, { 8, 8, 1, 1, 2, 1 } }; // the cell, a dot of the letters, one of the signs
static const char LATIN[] = "\xE1\xE0\xE2\xE3\xE9\xEA\xED\xF3\xF4\xF5\xFA\xE7\xC1\xC2\xC3\xC9\xCA\xCD\xD3\xD4\xD5\xDA\xC7";
static const char *const TICK[] = { "........", ".......#", "......##", "#....##.", "##..##..", ".####...", "..##....", "........" }, *const ARROW[] = { "##......", "####....", "######..", "########", "########", "######..", "####....", "##......" };
static bool letter(unsigned char c, int x, int y) { return fe_glyph(charfont, c)[x] >> y & 1; }

int main(int, char **v)
{
	int lw, lh, n; unsigned char *logo = stbi_load(v[1], &lw, &lh, &n, 4); if (!logo) return 1;
	int x0 = lw, y0 = lh, x1 = 0, y1 = 0; for (int y = 0; y < lh; y++) for (int x = 0; x < lw; x++) if (logo[(y * lw + x) * 4 + 3] > 128) { x0 = std::min(x0, x); x1 = std::max(x1, x + 1); y0 = std::min(y0, y); y1 = std::max(y1, y + 1); }
	for (auto &s : SIZE)
	{
		const int W = s.w, H = s.h; std::vector<Tile> font(512, Tile(W * H)); std::vector<bool> used(512); used[0] = true;
		const auto tile = [&](std::function<bool(int, int)> on) { Tile t(W * H); for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) t[y * W + x] = on(x, y); return t; };
		const int ox = (W - 8 * s.lx) / 2, oy = (H - 8 * s.ly) / 2; const auto put = [&](int slot, Tile t) { font[slot] = t; used[slot] = true; };
		for (int c = 32; c < 127; c++) put(c, tile([&](int x, int y) { x -= ox; y -= oy; return x >= 0 && y >= 0 && x < 8 * s.lx && y < 8 * s.ly && letter(c, x / s.lx, y / s.ly); }));
		for (const char *p = LATIN; *p; p++) put((unsigned char)*p, tile([&](int x, int y) { x -= ox; y -= oy; return x >= 0 && y >= 0 && x < 8 * s.lx && y < 8 * s.ly && letter(*p, x / s.lx, y / s.ly); }));
		// the pieces of the box, in the same places in every size: the installer knows them by their numbers
		int next = 1; const auto piece = [&](std::function<bool(int, int)> on) { while (used[next]) next++; put(next, tile(on)); if (&s == SIZE) printf("%03x ", next); }; const int bx = W * 3 / 8, by = std::max(1, H * 3 / 16), in = H / 8;
		piece([&](int x, int) { return x >= W - bx; }); piece([&](int x, int) { return x < bx; }); // left, right
		piece([&](int, int y) { return y < by; }); piece([&](int x, int y) { return y < by && x >= W - bx; }); piece([&](int x, int y) { return y < by && x < bx; }); // below, its corners
		piece([&](int, int y) { return y >= H / 2; }); piece([&](int x, int y) { return y >= H / 2 && x >= W - bx; }); piece([&](int x, int y) { return y >= H / 2 && x < bx; }); piece([&](int, int y) { return y < H / 2; }); // the title: above, its corners, below
		piece([&](int, int y) { return y >= in; }); piece([&](int, int y) { return y < H - in; }); piece([&](int, int y) { return y >= in && y < H - in; }); // a bar of two rows, of one
		const int sy = (H - 8 * s.ty) / 2; for (auto pic : { TICK, ARROW }) for (int k = 0; k < 2; k++) piece([&, pic, k](int x, int y) { x += k * W; y -= sy; return y >= 0 && y < 8 * s.ty && x < 8 * s.tx && pic[y / s.ty][x / s.tx] == '#'; });
		piece([&](int x, int y) { return x >= W / 2 && y >= H / 2 - W * H / 64 / s.lx && y < H / 2 + W * H / 64 / s.lx; }); // still to come
		if (&s == SIZE) printf("\n");
		next = 0x80; for (const char *c = "PRONTDE!UMIACLS"; *c; c++) { if (&s == SIZE) printf("%c ", *c); for (int k = 0; k < 4; k++) piece([&, c, k](int x, int y) { x += (k & 1) * W - 2 * ox; y += (k >> 1) * H - 2 * oy; return x >= 0 && y >= 0 && x < 16 * s.lx && y < 16 * s.ly && letter(*c, x / 2 / s.lx, y / 2 / s.ly); }); if (&s == SIZE) printf("\n"); }
		// the logo: ten rows high in every size. The corner that needs the fewest pieces
		const double ky = H / 32., kx = H == W && W == 8 ? .5 : H == 16 && W == 16 ? 1 : ky, z = 1; const int PW = (int)((x1 - x0) * kx * z), PH = (int)((y1 - y0) * ky * z), C = PW / W + 2, R = 10; std::vector<uint8_t> px(PW * PH);
		for (int y = 0; y < PH; y++) for (int x = 0; x < PW; x++) { const double a = x0 + x / kx, b = x0 + (x + 1) / kx, c = y0 + y / ky, d = y0 + (y + 1) / ky; double sum = 0, all = 0; for (int j = (int)c; j < d && j < lh; j++) for (int i = (int)a; i < b && i < lw; i++) { const double q = (std::min(b, i + 1.) - std::max(a, (double)i)) * (std::min(d, j + 1.) - std::max(c, (double)j)); all += q; sum += q * logo[(j * lw + i) * 4 + 3] / 255; } px[y * PW + x] = sum * 2 >= all; }
		const auto cut = [&](int dx, int dy, std::vector<Tile> &t, std::vector<int> &at) { std::map<Tile, int> have; t.clear(); at.assign(C * R, -1); for (int r = 0; r < R; r++) for (int c = 0; c < C; c++) { Tile q = tile([&](int x, int y) { x += c * W - dx; y += r * H - dy; return x >= 0 && y >= 0 && x < PW && y < PH && px[y * PW + x]; }); if (std::count(q.begin(), q.end(), 0) == W * H) continue; auto f = have.find(q); if (f == have.end()) { f = have.emplace(q, (int)t.size()).first; t.push_back(q); } at[r * C + c] = f->second; } };
		std::vector<Tile> t, best; std::vector<int> at, mine; for (int dy = 0; dy <= R * H - PH; dy++) for (int dx = 0; dx < W; dx++) { cut(dx, dy, t, at); if (mine.empty() || t.size() < best.size()) { best = t; mine = at; } }
		int room = (int)std::count(used.begin(), used.end(), false); fprintf(stderr, "%dx%d: logo %dx%d, %d pieces, room for %d\n", W, H, PW, PH, (int)best.size(), room); if ((int)best.size() > room) return 2;
		std::vector<int> slot; next = 1; for (auto &q : best) { while (used[next]) next++; put(next, q); slot.push_back(next); }
		char name[200]; snprintf(name, sizeof name, "%s/%dx%d", v[2], W, H); FILE *f = fopen(name, "wb");
		for (int r = 0; r < R; r++) { for (int c = 0; c < C; c++) { const int k = mine[r * C + c]; if (k < 0) { fputc(' ', f); continue; } const int u = 0xF000 + slot[k]; fputc(0xE0 | u >> 12, f); fputc(0x80 | (u >> 6 & 63), f); fputc(0x80 | (u & 63), f); } fputc('\n', f); }
		const uint32_t head[8] = { 0x864ab572, 0, 32, 1, 512, (uint32_t)((W + 7) / 8 * H), (uint32_t)H, (uint32_t)W }; fwrite(head, 4, 8, f);
		for (auto &q : font) for (int y = 0; y < H; y++) for (int b = 0; b < (W + 7) / 8; b++) { int o = 0; for (int i = 0; i < 8; i++) if (b * 8 + i < W && q[y * W + b * 8 + i]) o |= 128 >> i; fputc(o, f); }
		for (int i = 0; i < 512; i++) { if (i >= 32 && i < 127) fputc(i, f); else if (strchr(LATIN, i) && i > 127 && i < 256) { fputc(0xC0 | i >> 6, f); fputc(0x80 | (i & 63), f); } fputc(0xFF, f); } fclose(f);
	}
}
