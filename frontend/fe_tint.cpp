// The colour of the menu that the chip draws: see fe_tint.h
//
// The layout of the file of a core and of the wires of the chip (Cyclone V SE, the only one MiSTer uses) comes
// from Project Mistral, Copyright (c) Olivier Galibert, BSD 3-Clause: https://github.com/Ravenslofty/mistral
// Its data are in the file core_colour.dat, made once: they describe the chip, not the cores.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "miniz.h"
#include "fe_library.h"
#include "fe_tint.h"

typedef std::vector<uint8_t> bytes;

// ---- the file of a core ----

static const int FRAMES = 7605, LINES = 7024, FRAME_BYTES = 916, FRAME_DATA = 220, FRAME_PAD = 48;
static const size_t FRAMES_AT = 229 * 4 + 104 + 229 * 4 * 43; // the settings and the contents of the memories
static const size_t SIZE_AT = 0x84, SIZE_CRC = 0x126;

static uint16_t crc16(const uint8_t *d, size_t n)
{
	static uint16_t t[256];
	if (!t[1]) for (int i = 255; i >= 0; i--) { uint16_t v = i; for (int k = 0; k < 8; k++) v = (v >> 1) ^ ((v & 1) ? 0xa001 : 0); t[i] = v; }
	uint16_t c = 0xffff;
	while (n--) c = (c >> 8) ^ t[(c ^ *d++) & 255];
	return c;
}

static uint32_t frame_crc(const uint8_t *d)
{
	uint32_t c = 1;
	for (int bit = 0; bit < 32; bit++) for (int k = 0; k < FRAME_DATA; k++)
	{
		int p = 224 + (31 - bit) + 32 * k;
		c = (c << 1) ^ ((((d[p >> 3] >> (p & 7)) ^ (c >> 31)) & 1) ? 0xf4acfb13 : 0);
	}
	return c;
}

static inline int frame_pos(int y) { y += FRAME_PAD - 32; return 224 + (31 ^ (y / FRAME_DATA)) + 32 * (y % FRAME_DATA); }

struct nibbles
{
	const uint8_t *d; size_t at, end;
	inline int get() { if (at >= end) { at++; return 0; } int v = (at & 1) ? d[at >> 1] >> 4 : d[at >> 1] & 15; at++; return v; }
	void skip_frame() { for (int i = 0; i < FRAME_BYTES / 2; i++) { int k = get(); at += (0x4332322132212110ull >> (k * 4)) & 15; } }
	void frame(uint8_t *o)
	{
		for (int i = 0; i < FRAME_BYTES; i += 2)
		{
			int k = get(), a = (k & 1) ? get() : 0; if (k & 2) a |= get() << 4;
			int b = (k & 4) ? get() : 0; if (k & 8) b |= get() << 4;
			o[i] = a; o[i + 1] = b;
		}
	}
};

static bool frame_ok(const uint8_t *d) { return crc16(d, FRAME_BYTES - 2) == (d[FRAME_BYTES - 2] | d[FRAME_BYTES - 1] << 8); }

static bool head_ok(const uint8_t *d, size_t size)
{
	return size > FRAMES_AT + 100000 && !memcmp(d + 0x80, "jjjj", 4) && crc16(d + SIZE_AT, SIZE_CRC - SIZE_AT) == (d[SIZE_CRC] | d[SIZE_CRC + 1] << 8);
}

static uint32_t head_size(uint8_t *d, bool set, uint32_t v)
{
	uint32_t r = 0;
	for (int s = 0; s < 32; s++)
	{
		int strip = s > 24 ? 4 : 5, bit = s > 24 ? s - 25 : s + 15;
		uint8_t *p = d + SIZE_AT + (bit << 2), m = 0x80 >> strip;
		if (set) *p = (v >> s & 1) ? *p | m : *p & ~m;
		if (*p & m) r |= 1u << s;
	}
	return r;
}

// Writes a frame again in a room that is larger by whole groups of four bytes, so that what follows keeps its place
static size_t put_frame(const uint8_t *f, size_t room, size_t first, std::vector<uint8_t> &o)
{
	size_t need = 0;
	std::vector<uint8_t> key(FRAME_BYTES / 2);
	for (int i = 0; i < FRAME_BYTES / 2; i++)
	{
		int a = f[i * 2], b = f[i * 2 + 1];
		key[i] = ((a & 15) ? 1 : 0) | ((a >> 4) ? 2 : 0) | ((b & 15) ? 4 : 0) | ((b >> 4) ? 8 : 0);
		need += 1 + __builtin_popcount(key[i]);
	}
	size_t out = room;
	while (out < need) out += 8;
	size_t extra = out - need;
	for (int i = 0; extra && i < FRAME_BYTES / 2; i++) for (int b = 1; extra && b < 16; b <<= 1) if (!(key[i] & b)) { key[i] |= b; extra--; }
	if (extra) return 0;

	size_t at = first;
	auto w = [&](int v) { if (at & 1) o[at >> 1] = (o[at >> 1] & 15) | v << 4; else o[at >> 1] = (o[at >> 1] & 0xf0) | v; at++; };
	for (int i = 0; i < FRAME_BYTES / 2; i++)
	{
		w(key[i]);
		if (key[i] & 1) w(f[i * 2] & 15);
		if (key[i] & 2) w(f[i * 2] >> 4);
		if (key[i] & 4) w(f[i * 2 + 1] & 15);
		if (key[i] & 8) w(f[i * 2 + 1] >> 4);
	}
	return out;
}

void *fe_tint_paint(const void *core, size_t *size, const fe_tint_found *f, int bits)
{
	const uint8_t *d = (const uint8_t *)core;
	if (f->count <= 0 || bits < 0 || !head_ok(d, *size)) return 0;

	std::map<int, std::vector<const fe_tint_spot *> > by;
	for (int i = 0; i < f->count; i++) by[f->spot[i].x].push_back(&f->spot[i]);
	if (by.size() > sizeof(f->crc) / sizeof(f->crc[0])) return 0;

	std::vector<uint8_t> out(d, d + FRAMES_AT);
	out.reserve(*size + 4096);
	nibbles n = { d + FRAMES_AT, 0, (*size - FRAMES_AT) * 2 };
	size_t done = 0; // in half bytes, of the original
	int x = 0, k = 0;
	uint8_t fr[FRAME_BYTES];

	for (auto &c : by)
	{
		for (; x < c.first; x++) n.skip_frame();
		size_t from = n.at;
		n.frame(fr); x++;
		if (n.at > n.end || !frame_ok(fr) || (fr[FRAME_BYTES - 2] | fr[FRAME_BYTES - 1] << 8) != f->crc[k++]) return 0;
		uint32_t was = fr[908] | fr[909] << 8 | fr[910] << 16 | (uint32_t)fr[911] << 24;
		const uint32_t sum = was ? frame_crc(fr) : 0;

		for (auto s : c.second)
		{
			int p = frame_pos(s->y), v = ((bits >> s->bit) & 1) ^ s->inv;
			fr[p >> 3] = (fr[p >> 3] & ~(1 << (p & 7))) | v << (p & 7);
		}
		if (was) { was ^= sum ^ frame_crc(fr); // some builds have another value here: the difference is kept
			fr[908] = was; fr[909] = was >> 8; fr[910] = was >> 16; fr[911] = was >> 24; }
		uint16_t e = crc16(fr, FRAME_BYTES - 2);
		fr[FRAME_BYTES - 2] = e; fr[FRAME_BYTES - 1] = e >> 8;

		// up to here as it was. The half byte before the frame is taken along
		size_t base;
		if (done > from) base = out.size() - 1; // the frame before ended in the middle of this byte
		else
		{
			out.insert(out.end(), n.d + (done >> 1), n.d + (from >> 1));
			base = out.size();
			out.push_back(n.d[from >> 1]);
		}
		out.resize(base + (n.at - from) / 2 + 600);
		size_t len = put_frame(fr, n.at - from, base * 2 + (from & 1), out);
		if (!len) return 0;
		size_t end = (from & 1) + len;
		if (end & 1) out[base + (end >> 1)] = (out[base + (end >> 1)] & 15) | (n.d[n.at >> 1] & 0xf0);
		out.resize(base + (end >> 1) + (end & 1));
		done = n.at + (end & 1);
	}
	out.insert(out.end(), n.d + (done >> 1), d + *size);

	size_t more = out.size() - *size;
	if (more)
	{
		head_size(&out[0], true, head_size(&out[0], false, 0) + more * 8);
		uint16_t e = crc16(&out[SIZE_AT], SIZE_CRC - SIZE_AT);
		out[SIZE_CRC] = e; out[SIZE_CRC + 1] = e >> 8;
	}
	void *r = malloc(out.size());
	if (!r) return 0;
	memcpy(r, &out[0], out.size());
	*size = out.size();
	return r;
}

// ---- the search ----

enum { ID_WIRE = 0, ID_CELL = 1, ID_MEM = 2 };
typedef uint64_t sig; // 0 is nothing
static const sig BACK = 1ull << 60; // the register behind the output, whatever the output gives

struct finder
{
	struct list { const uint32_t *p; uint32_t n; uint32_t operator[](uint32_t i) const { return i < n ? p[i] : ~0u; } };
	struct cell
	{
		bool known, reg, sload, back; sig pass, sdata; int nv; sig v[12]; std::vector<uint8_t> tab; std::vector<uint16_t> at; uint32_t uses; uint8_t loose[2];
	};
	struct look { sig s; int depth, k, z, con; const cell *c; sig load, by; }; // load: the constant is in this other cell. by: input k

	list zones, column, kinds, bits[2], pins, in, outp, min, mout, pat, pd, no, nd, idx, to, td, ctrl, din, steps, reach;
	uint32_t sx, sy;
	std::vector<uint8_t> fr;
	std::unordered_map<sig, cell> memo;
	char *why;

	bool open(const void *t, size_t size)
	{
		const uint32_t *p = (const uint32_t *)t, *e = p + size / 4;
		if (size < 100 || p[0] != 0x314E5446 || p[1] != (uint32_t)FRAMES || p[2] != (uint32_t)LINES || p[6] != FRAMES_AT) return false;
		sx = p[4]; sy = p[5]; p += 7;
		list *l[] = { &zones, &column, &kinds, &bits[0], &bits[1], &pins, &in, &outp, &min, &mout, &pat, &pd, &no, &nd, &idx, &to, &td, &ctrl, &din, &steps, &reach };
		for (list *q : l) { if (p >= e || *p > (uint32_t)(e - p - 1)) return false; q->n = *p++; q->p = p; p += q->n; }
		return p == e && pins.n == 24;
	}

	inline int bit(int x, int y) const
	{
		if (x < 0 || x >= FRAMES || y < 32 || y >= LINES) return 0;
		int p = frame_pos(y); return fr[(size_t)x * FRAME_BYTES + (p >> 3)] >> (p & 7) & 1;
	}

	static uint32_t wire(int t, int x, int y, int z) { return (uint32_t)t << 26 | x << 17 | y << 10 | z; }
	uint32_t near(uint32_t r, int x, int y) const
	{
		uint32_t s = steps[(r >> 10) & 0xffff];
		return wire(r >> 26, x + (int)(s >> 8) - 128, y + (int)(s & 255) - 128, r & 1023);
	}

	// The wire that feeds this one, 0 if none
	uint32_t before(uint32_t w) const
	{
		int t = w >> 26, x = (w >> 17) & 511, y = (w >> 10) & 127, z = w & 1023;
		if ((uint32_t)x >= sx || (uint32_t)y >= sy) return 0;
		uint32_t f = idx[t * sx * sy + y * sx + x];
		if (f == ~0u) return 0;
		uint32_t a = to[f], b = to[f + 1], end = b;
		while (a < b) { uint32_t m = (a + b) / 2; if ((td[m] >> 22) < (uint32_t)z) a = m + 1; else b = m; }
		if (a >= end || (td[a] >> 22) != (uint32_t)z) return 0;
		uint32_t o = no[td[a] & 0x3fffff], p = nd[o];
		if (p == 0xfe) return near(nd[o + 2], x, y);
		uint32_t q = pat[p], n = pd[q], slots = pd[q + 1], v = 0;
		int64_t base = (int64_t)(2 + 86 * y) * FRAMES + column[x] + (int32_t)nd[o + 1];
		for (uint32_t i = 0; i < n; i++)
		{
			uint32_t c = pd[q + 2 + i];
			int64_t at = base + (c & 0xffff) + (int64_t)(c >> 16) * FRAMES;
			if (bit(at % FRAMES, at / FRAMES)) v |= 1u << i;
		}
		for (uint32_t i = 0; i < slots; i++) if (pd[q + 2 + n + i] == v) { uint32_t s = nd[o + 2 + i]; return s == ~0u ? 0 : near(s, x, y); }
		return 0;
	}

	int kind(int x, int y) const { return x >= 0 && y >= 0 && x < (int)sx && y < (int)sy ? (int)kinds[y * sx + x] : 0; }

	// What drives a wire: the output of a cell, of a memory, or something else
	sig source(uint32_t w) const
	{
		int h = 0; uint32_t n;
		while (h < 80 && (n = before(w))) { w = n; h++; }
		if (!h) return 0;
		int x = (w >> 17) & 511, y = (w >> 10) & 127;
		for (int m = 0; m < 2; m++)
		{
			const list &l = m ? mout : outp;
			for (uint32_t k = 0; k < l.n; k++)
			{
				if ((l.p[k] >> 26) != (w >> 26) || (l.p[k] & 1023) != (w & 1023)) continue;
				uint32_t s = steps[(l.p[k] >> 10) & 0xffff];
				int tx = x - ((int)(s >> 8) - 128), ty = y - ((int)(s & 255) - 128), q = kind(tx, ty);
				if (m ? q == 3 : q == 1 || q == 2) return (sig)(m ? ID_MEM : ID_CELL) << 56 | (sig)tx << 24 | (sig)ty << 16 | k;
			}
		}
		return (sig)3 << 56 | w;
	}

	// The order of the table in the cells that can also be memory
	static int order(bool ml, int n)
	{
		static const uint8_t pm[32] = { 0,1,4,5,8,9,12,13,29,28,25,24,21,20,17,16,2,3,6,7,10,11,14,15,31,30,27,26,23,22,19,18 };
		return ml ? (n & 32) | pm[n & 31] : n;
	}

	const cell &node(sig s)
	{
		auto it = memo.find(s);
		if (it != memo.end()) return it->second;
		cell &o = memo[s];
		o.known = o.reg = o.sload = o.back = false; o.pass = o.sdata = 0; o.nv = 0; o.uses = 0; o.loose[0] = o.loose[1] = 0;
		int type = s >> 56 & 15, x = s >> 24 & 255, y = s >> 16 & 255, k = s & 0xffff;
		if (type == ID_MEM) { o.known = true; o.pass = source(near(min[k], x, y)); return o; }
		if (type != ID_CELL) return o;

		const bool ml = kind(x, y) == 2;
		const int i = k / 6, h = (k % 6) / 3, r = (k % 3) ? 1 : 0;
		const int by = 2 + 86 * y, bx = column[x];
		auto raw = [&](int b) { uint32_t p = bits[ml][i * 88 + b]; return bit(bx + (p & 0xffff), by + (p >> 16)); };
		auto four = [&](int b) { return raw(b) | raw(b + 1) << 1 | raw(b + 2) << 2 | raw(b + 3) << 3; };
		auto pin = [&](int p) { return source(near(in[i * 8 + p], x, y)); };
		enum { A, B, C, D, E0, E1, F0, F1 };
		const int tm = four(64), bm = four(68), mode = h ? bm : tm;
		o.known = true;
		o.reg = !raw(72 + (k % 6));
		const bool back = s & BACK; // the register itself, also where the output shows the function
		if (back && o.reg) { const cell c = node(s & ~BACK); return memo[s] = c; }
		if (back) o.reg = true;
		const bool f = raw(82 + h);
		if (o.reg && raw(78 + h * 2 + (1 - r))) { o.pass = pin(!f ? (h ? E1 : E0) : (h ? F0 : F1)); return o; }
		if (ml && mode == 8) { o.pass = pin(h ? E1 : E0); return o; }

		auto fb = [&](int q) { return ((sig)ID_CELL << 56 | (sig)x << 24 | (sig)y << 16 | (i * 6 + q * 3 + raw(84 + q))) | BACK; };
		sig ta, ba, sel = 0; int fixed = -1;
		if (tm == 0) ta = pin(E0); else if (tm == 4) ta = fb(0); else ta = pin(D);
		if (bm == 0) ba = pin(E1); else if (bm == 4) ba = fb(1); else ba = pin(C);
		if (!h) { if (tm == 0 || tm == 4) fixed = 0; else sel = tm == 0xd ? fb(0) : pin(E0); if (tm == 9) sel = fb(0); }
		else { if (bm == 0 || bm == 4) fixed = 1; else sel = bm == 0xd ? fb(1) : pin(E1); }
		const sig xf = pin(h ? F1 : F0), a = pin(A), b = pin(B);
		const sig half[2][5] = { { a, b, pin(C), ta, xf }, { a, b, pin(D), ba, xf } };
		auto add = [&](sig v) { if (!v) return -1; for (int q = 0; q < o.nv; q++) if (o.v[q] == v) return q; o.v[o.nv] = v; return o.nv++; };
		int pos[2][5], ps;
		for (int q = 0; q < 2; q++) for (int j = 0; j < 5; j++) if ((pos[q][j] = add(half[q][j])) < 0) o.loose[q] |= 1 << j;
		ps = add(sel);

		o.tab.resize(1u << o.nv); o.at.resize(1u << o.nv);
		for (int v = 0; v < 1 << o.nv; v++)
		{
			int q = fixed >= 0 ? fixed : ps >= 0 ? v >> ps & 1 : 0, n = 0;
			for (int j = 0; j < 5; j++) if (pos[q][j] >= 0 && (v >> pos[q][j] & 1)) n |= 1 << j;
			o.at[v] = q * 32 + n;
			o.tab[v] = raw(order(ml, o.at[v]));
		}
		int last = -1, count = 0;
		for (int j = 0; j < o.nv; j++) for (int v = 0; v < 1 << o.nv; v++) if (!(v >> j & 1) && o.tab[v] != o.tab[v | 1 << j]) { o.uses |= 1u << j; last = j; count++; break; }
		if (count == 1) o.pass = o.v[last];
		if (o.reg && raw(86 + h)) { o.sload = true; o.sdata = pin(!f ? (h ? E1 : E0) : (h ? F0 : F1)); }
		return o;
	}

	// One name for a signal that has several
	sig clean(sig s) const
	{
		if ((s >> 56 & 15) != ID_CELL) return s;
		const int x = s >> 24 & 255, y = s >> 16 & 255, k = s & 0xffff, o = k % 6;
		const bool ml = kind(x, y) == 2;
		const auto shows = [&](int q) { const uint32_t p = bits[ml][(k / 6) * 88 + 72 + q]; return bit(column[x] + (p & 0xffff), 2 + 86 * y + (p >> 16)); };
		if (s & BACK) { if (shows(o)) return s; s &= ~BACK; }
		if (o % 3 == 2 && shows(o) == shows(o - 1)) s--;
		return s;
	}

	// 0 or 1 if it never changes, or else -1
	int fixed(sig s)
	{
		const cell &o = node(canon(s));
		return !o.tab.empty() && !o.uses && !o.sload ? o.tab[0] : -1;
	}

	// The signal that makes the registers of a block load directly, and the value with which it does
	sig loader(sig s, int &value) const
	{
		if ((s >> 56 & 15) != ID_CELL) return 0;
		const int x = s >> 24 & 255, y = s >> 16 & 255;
		const auto raw = [&](int i) { const uint32_t p = ctrl[(kind(x, y) == 2) * 3 + i]; return bit(column[x] + (p & 0xffff), 2 + 86 * y + (p >> 16)); };
		value = raw(1);
		return raw(2) ? source(near(din[raw(0) ? 0 : 1], x, y)) : 0;
	}
	sig canon(sig s)
	{
		s = clean(s);
		for (int k = 0; k < 13; k++) { const cell &o = node(s); if (!o.pass || (o.reg && o.sload)) break; s = clean(o.pass); }
		return s;
	}

	std::map<std::pair<sig, int>, look> way(int b)
	{
		std::map<std::pair<sig, int>, look> r; std::set<sig> seen;
		std::vector<sig> now(1, source(pins[b])), next; int found = 0;
		for (int d = 0; d < 9 && found < 60; d++)
		{
			next.clear();
			for (sig s : now)
			{
				s = clean(s);
				if (!s || !seen.insert(s).second) continue;
				const cell &o = node(s);
				if (!o.known) continue;
				if (o.sdata)
				{
					int z = 0;
					if (sig v = loader(s, z))
					{
						look l = { s, d, -1, z, fixed(o.sdata), &o, canon(o.sdata), 0 };
						r.insert(std::make_pair(std::make_pair(canon(v), z), l));
					}
				}
				if (__builtin_popcount(o.uses) > 1 || o.sdata) found++;
				if (__builtin_popcount(o.uses) > 1)
				{
					int fix[12];
					for (int j = 0; j < o.nv; j++) fix[j] = o.uses >> j & 1 ? fixed(o.v[j]) : -1;
					for (int k = 0; k < o.nv; k++) if (o.uses >> k & 1) for (int z = 0; z < 2; z++)
					{
						int c = -2;
						for (size_t v = 0; v < o.tab.size(); v++)
						{
							bool can = (int)(v >> k & 1) == z;
							for (int j = 0; j < o.nv; j++) if (j != k && fix[j] >= 0 && (int)(v >> j & 1) != fix[j]) can = false;
							if (can) c = c == -2 || c == o.tab[v] ? o.tab[v] : -1;
						}
						look l = { s, d, k, z, c, &o, 0, o.v[k] };
						r.insert(std::make_pair(std::make_pair(canon(o.v[k]), z), l));
					}
				}
				if (o.sdata) next.push_back(o.sdata);
				if (o.pass) next.push_back(o.pass);
				else for (int k = 0; k < o.nv; k++) if (o.uses >> k & 1) next.push_back(o.v[k]);
			}
			now = next;
		}
		return r;
	}

	// After a wire was changed the inputs may have another order
	void again(look &l)
	{
		l.c = &node(l.s);
		for (int j = 0; l.by && j < l.c->nv; j++) if (l.c->v[j] == l.by) l.k = j;
	}

	// The entries of the table that count when the menu covers the pixel. Refused if anything else reads them
	bool entries(const look &from, int color, std::map<uint32_t, fe_tint_spot> &out)
	{
		look l = from;
		again(l);
		if (l.load) // the constant that is loaded has a cell of its own
		{
			l.s = l.load; l.c = &node(l.s);
			if (l.c->tab.empty() || alone(l.s) != 1) { strcpy(why, "a constant for more than the menu"); return false; }
		}
		std::set<int> mine, others;
		for (size_t v = 0; v < l.c->tab.size(); v++) (l.load || (int)(v >> l.k & 1) == l.z ? mine : others).insert(l.c->at[v]);
		for (int m : mine) if (others.count(m)) { strcpy(why, "shared inside"); return false; }

		int x = l.s >> 24 & 255, y = l.s >> 16 & 255, k = l.s & 0xffff, i = k / 6, h = (k % 6) / 3;
		// the other half of the cell
		for (int q = 0; q < 3; q++)
		{
			sig o = (l.s & ~(sig)0xffff) | (i * 6 + (1 - h) * 3 + q);
			const cell &c = node(o);
			if (c.tab.empty()) continue;
			bool hit = false;
			for (int e : c.at) if (mine.count(e)) hit = true;
			if (!hit) continue;
			if (c.nv == l.c->nv && c.at == l.c->at && std::equal(c.v, c.v + c.nv, l.c->v)) continue; // the same function twice
			if (used(o)) { snprintf(why, 100, "shared with the other half: %d.%d.%d", x, y, i); return false; }
		}
		const bool ml = kind(x, y) == 2;
		// also what an input that is not connected would choose
		std::set<int> all;
		for (int m : mine) for (int v = 0; v < 32; v++) if (!(v & ~l.c->loose[m >> 5])) all.insert(m | v);
		for (int m : all)
		{
			uint32_t p = bits[ml][i * 88 + order(ml, m)];
			fe_tint_spot s; s.x = column[x] + (p & 0xffff); s.y = 2 + 86 * y + (p >> 16); s.bit = color; s.inv = 1;
			out[(uint32_t)s.x << 16 | s.y] = s; // the pixel goes through this circuit inverted, in all cores
		}
		return true;
	}

	// How many inputs a wire ends in. Only asked when a cell may do more than one thing. 0: nobody takes it
	int ends(uint32_t w, int deep = 0, std::map<uint32_t, int> *net = 0)
	{
		if (net) net->insert(std::make_pair(w, deep));
		if (deep > 60) return 1;
		int n = 0;
		const int st = w >> 26, sxx = (w >> 17) & 511, syy = (w >> 10) & 127;
		for (int t = 0; t < 64 && n < 100; t++)
		{
			const uint32_t r = reach[st * 64 + t];
			if (r == 0x00ff00ffu) continue;
			for (int y = std::max(0, syy + (int)(r >> 8 & 255) - 128); y <= std::min((int)sy - 1, syy + (int)(r & 255) - 128); y++)
			for (int x = std::max(0, sxx + (int)(r >> 24) - 128); x <= std::min((int)sx - 1, sxx + (int)(r >> 16 & 255) - 128); x++)
			{
				const uint32_t f = idx[t * sx * sy + y * sx + x];
				if (f == ~0u) continue;
				for (uint32_t a = to[f]; a < to[f + 1]; a++)
				{
					const uint32_t *c = &nd.p[no[td[a] & 0x3fffff]], count = c[0] == 0xfe ? 1 : pd[pat[c[0]] + 1];
					for (uint32_t q = 0; q < count; q++) if (c[2 + q] != ~0u && c[2 + q] >> 26 == (uint32_t)st && (c[2 + q] & 1023) == (w & 1023) && near(c[2 + q], x, y) == w)
					{
						const uint32_t me = wire(t, x, y, td[a] >> 22);
						if (before(me) == w) n += ends(me, deep + 1, net);
						break;
					}
				}
			}
		}
		return n ? n : deep ? 1 : 0;
	}
	bool used(sig o) { return ends(near(outp[o & 0xffff], o >> 24 & 255, o >> 16 & 255)); }
	// How many inputs the function of this half of a cell drives. An output may also show a register that
	// takes something else
	int alone(sig o)
	{
		int n = 0, k = (o & 0xffff) / 3 * 3;
		for (int q = 0; q < 3; q++) if (!node((o & ~(sig)0xffff) | (k + q)).tab.empty()) n += ends(near(outp[k + q], o >> 24 & 255, o >> 16 & 255));
		return n;
	}

	// ---- the letters ----
	// In most cores two bits of a colour follow the letters. In some the second one is part of the colour of the
	// background instead. There it is connected to the letters, which pass close by, so that all menus look the same

	typedef std::map<uint32_t, fe_tint_spot> spotmap;

	// Changes the copy in memory, too, so that the next question sees it
	std::vector<std::pair<uint32_t, uint8_t> > undo;
	void back_to(size_t n)
	{
		if (undo.size() > n) memo.clear();
		while (undo.size() > n) { fr[undo.back().first] = undo.back().second; undo.pop_back(); }
	}
	void put(int x, int y, int v, spotmap &out)
	{
		const int p = frame_pos(y); uint8_t &b = fr[(size_t)x * FRAME_BYTES + (p >> 3)];
		undo.push_back(std::make_pair((uint32_t)(&b - &fr[0]), b));
		b = (b & ~(1 << (p & 7))) | v << (p & 7);
		fe_tint_spot s; s.x = x; s.y = y; s.bit = 3; s.inv = v; // always this value
		out[(uint32_t)x << 16 | y] = s;
	}

	// The ways a wire can be fed: what goes before each of them, and where in the file it is chosen
	struct mux { const uint32_t *from, *value, *place; uint32_t n, slots; int64_t base; };
	bool choices(uint32_t &w, mux &m) const
	{
		for (int k = 0; k < 8; k++)
		{
			const int t = w >> 26, x = (w >> 17) & 511, y = (w >> 10) & 127;
			if ((uint32_t)x >= sx || (uint32_t)y >= sy) return false;
			const uint32_t f = idx[t * sx * sy + y * sx + x];
			if (f == ~0u) return false;
			uint32_t a = to[f];
			while (a < to[f + 1] && (td[a] >> 22) != (w & 1023)) a++;
			if (a >= to[f + 1]) return false;
			const uint32_t o = no[td[a] & 0x3fffff], p = nd[o];
			if (p == 0xfe) { w = near(nd[o + 2], x, y); continue; }
			const uint32_t q = pat[p];
			m.n = pd[q]; m.slots = pd[q + 1]; m.place = &pd.p[q + 2]; m.value = m.place + m.n; m.from = &nd.p[o + 2];
			m.base = (int64_t)(2 + 86 * y) * FRAMES + column[x] + (int32_t)nd[o + 1];
			return true;
		}
		return false;
	}

	// Connects a wire to one of these, the shortest way over at most so many free wires, and not over more wires
	// in all than allowed: a signal needs its time. False if there is no way
	bool connect(uint32_t w, const std::map<uint32_t, int> &net, int free_wires, int longest, spotmap &out)
	{
		struct stop { uint32_t w; int up, slot, deep; mux m; };
		std::vector<stop> way(1);
		std::set<uint32_t> seen;
		way[0].w = w; way[0].up = way[0].slot = -1; way[0].deep = 0;
		if (!choices(way[0].w, way[0].m)) return false;
		for (size_t n = 0; n < way.size(); n++)
		{
			const stop at = way[n];
			const int x = (at.w >> 17) & 511, y = (at.w >> 10) & 127;
			for (uint32_t i = 0; i < at.m.slots; i++)
			{
				if (at.m.from[i] == ~0u) continue;
				const uint32_t f = near(at.m.from[i], x, y);
				auto hit = net.find(f);
				if (hit != net.end() && hit->second + at.deep + 1 <= longest)
				{
					bool free = true;
					for (int k = n; k > 0 && free; k = way[k].up) free = !ends(way[k].w); // somebody may listen to it
					if (!free) break;
					for (int k = n, slot = i; k >= 0; slot = way[k].slot, k = way[k].up)
					{
						const mux &m = way[k].m;
						for (uint32_t b = 0; b < m.n; b++)
						{
							const int64_t p = m.base + (m.place[b] & 0xffff) + (int64_t)(m.place[b] >> 16) * FRAMES;
							put(p % FRAMES, p / FRAMES, m.value[slot] >> b & 1, out);
						}
					}
					return true;
				}
				if (at.deep >= free_wires || hit != net.end() || !seen.insert(f).second || before(f)) continue;
				stop next = { f, (int)n, (int)i, at.deep + 1, mux() };
				if (choices(next.w, next.m)) way.push_back(next);
			}
		}
		return false;
	}

	// A signal, and where it comes from as long as nothing else has a say in it. stage: registers in between
	struct step { sig s; int stage; bool inv; };
	std::vector<step> trail(sig s)
	{
		std::vector<step> r;
		step n = { clean(s), 0, false };
		while (n.s && r.size() < 12)
		{
			r.push_back(n);
			const cell &o = node(n.s);
			if (!o.pass || o.sload || (n.s >> 56 & 15) != ID_CELL) break;
			if (o.reg) n.stage++;
			if (!o.tab.empty()) n.inv ^= o.tab[0] != 0;
			n.s = clean(o.pass);
		}
		return r;
	}

	// The one signal that settles this bit while the menu covers the pixel, 0 if it is not one alone
	sig settled(const look &l, bool &inv)
	{
		if (l.load || l.k < 0) return 0;
		const cell &o = node(l.s);
		int fix[12], one = -1;
		for (int j = 0; j < o.nv; j++) fix[j] = j == l.k ? l.z : o.uses >> j & 1 ? fixed(o.v[j]) : 0;
		for (int j = 0; j < o.nv; j++) for (size_t v = 0; v < o.tab.size(); v++)
		{
			bool can = !(v >> j & 1);
			for (int i = 0; i < o.nv; i++) if (fix[i] >= 0 && (int)(v >> i & 1) != fix[i]) can = false;
			if (!can || fix[j] >= 0 || o.tab[v] == o.tab[v | 1 << j]) continue;
			if (one >= 0 && one != j) return 0;
			one = j; inv = o.tab[v];
		}
		return one < 0 ? 0 : clean(o.v[one]);
	}

	// How many inputs take this signal, whatever output it leaves by
	int taken(sig s)
	{
		if (!node(s).tab.empty()) return alone(s);
		int n = 0; const int k = (s & 0xffff) / 3 * 3;
		for (int q = 0; q < 3; q++) { const sig o = (s & ~(sig)0xffff) | (k + q); if (clean(o) == s) n += ends(near(outp[k + q], o >> 24 & 255, o >> 16 & 255)); }
		return n;
	}

	// The same function of the same signals? They may have others that change nothing
	static bool equal(const cell &a, const cell &b)
	{
		if (a.tab.empty() || b.tab.empty()) return a.tab.empty() == b.tab.empty();
		int to[12];
		for (int j = 0; j < a.nv; j++)
		{
			to[j] = -1;
			for (int k = 0; k < b.nv; k++) if (a.v[j] == b.v[k]) to[j] = k;
			if (to[j] < 0 && (a.uses >> j & 1)) return false;
		}
		for (int k = 0; k < b.nv; k++) if (b.uses >> k & 1) { bool has = false; for (int j = 0; j < a.nv; j++) if (to[j] == k) has = true; if (!has) return false; }
		for (size_t v = 0; v < a.tab.size(); v++)
		{
			size_t u = 0;
			for (int j = 0; j < a.nv; j++) if (to[j] >= 0 && (v >> j & 1)) u |= 1u << to[j];
			if (a.tab[v] != b.tab[u]) return false;
		}
		return true;
	}

	// Makes a cell give the letters: always, or only where the signal key has the value z. All else that comes
	// out of the cell and of its neighbour stays exactly the same, or nothing is changed
	bool follow(sig s, sig key, int z, const step &text, const std::map<uint32_t, int> &net, bool inv, int free_wires, int longest, spotmap &out)
	{
		const int x = s >> 24 & 255, y = s >> 16 & 255, i = (s & 0xffff) / 6, h = (s & 0xffff) % 6 / 3;
		const bool ml = kind(x, y) == 2;
		const cell old = node(s);
		const bool direct = old.tab.empty();
		if (old.sload || (direct && (!old.reg || inv || key))) return false;
		cell was[6]; bool matters[6];
		for (int q = 0; q < 6; q++)
		{
			const sig o = (s & ~(sig)0xffff) | (i * 6 + q);
			was[q] = node(o); matters[q] = used(o);
			for (int j = 0; j < was[q].nv; j++) if (matters[q] && !key && was[q].uses >> j & 1 && clean(was[q].v[j]) == clean(s)) return false;
		}

		for (int p = direct ? 0 : -1; p < 8; p++) // -1: it may be there already
		{
			const size_t keep = undo.size();
			spotmap mine;
			if (p < 0 && free_wires) continue;
			if (p >= 0 && !connect(near(in[i * 8 + p], x, y), net, free_wires, longest, mine)) continue;
			memo.clear();
			const cell now = node(s);
			bool ok = now.tab.empty() == direct && now.reg == old.reg && !now.sload;
			if (direct) ok = ok && clean(now.pass) == text.s;
			std::map<int, int> want;
			if (!direct)
			{
				int from[12], at_key = -1, at_let = -1;
				for (int j = 0; ok && j < now.nv; j++) { if (key && clean(now.v[j]) == clean(key)) at_key = j; if (clean(now.v[j]) == text.s) at_let = j; }
				if (at_let < 0 || (key && at_key < 0)) ok = false;
				for (int j = 0; ok && j < old.nv; j++)
				{
					from[j] = -1;
					for (int q = 0; q < now.nv; q++) if (now.v[q] == old.v[j]) from[j] = q;
				}
				for (size_t v = 0; ok && v < now.tab.size(); v++)
				{
					int r = -1;
					if (!key || (int)(v >> at_key & 1) == z) r = (v >> at_let & 1) ^ inv;
					else for (size_t u = 0; ok && u < old.tab.size(); u++)
					{
						bool same = true;
						for (int j = 0; j < old.nv; j++) if (from[j] >= 0 && (u >> j & 1) != (v >> from[j] & 1)) same = false;
						if (!same) continue;
						if (r >= 0 && r != old.tab[u]) ok = false; // what is lost would matter
						r = old.tab[u];
					}
					if (r < 0) ok = false;
					const int e = now.at[v];
					for (int m = 0; ok && m < 32; m++) if (!(m & ~now.loose[e >> 5]))
					{
						auto w = want.insert(std::make_pair(e | m, r));
						if (!w.second && w.first->second != r) ok = false;
					}
				}
			}
			if (ok)
			{
				for (auto &e : want) { const uint32_t c = bits[ml][i * 88 + order(ml, e.first)]; put(column[x] + (c & 0xffff), 2 + 86 * y + (c >> 16), e.second, mine); }
				memo.clear();
				for (int q = 0; q < 6 && ok; q++)
				{
					if (!matters[q] || (q / 3 == h && (direct ? clean((s & ~(sig)0xffff) | (i * 6 + q)) == s : !was[q].tab.empty()))) continue;
					const cell &c = node((s & ~(sig)0xffff) | (i * 6 + q));
					ok = c.reg == was[q].reg && c.pass == was[q].pass && c.sload == was[q].sload && c.sdata == was[q].sdata && equal(c, was[q]);
				}
			}
			if (ok) { for (auto &e : mine) out[e.first] = e.second; return true; }
			back_to(keep);
		}
		return false;
	}

	// Do these two bits show the same?
	bool same(const look &a, const look &b)
	{
		if (a.s == b.s) return true;
		bool ai = false, bi = false;
		const sig x = settled(a, ai), y = settled(b, bi);
		if (!x || !y) return false;
		for (auto &p : trail(x)) for (auto &q : trail(y)) if (p.s == q.s && p.stage == q.stage) return (p.inv ^ ai) == (q.inv ^ bi);
		return false;
	}

	// Is this signal there for the second bits only, and only for the menu? Number k in the trail of one of them
	bool ours(sig s, const std::vector<look> &six, std::vector<step> *trails, const look *fives)
	{
		std::set<sig> takers; std::set<uint32_t> inputs;
		const auto menu_only = [&](const look &l)
		{
			const cell &o = node(l.s);
			for (int j = 0; j < o.nv; j++) if (clean(o.v[j]) == s) for (size_t v = 0; v < o.tab.size(); v++)
				if (!(v >> j & 1) && (int)(v >> l.k & 1) != l.z && o.tab[v] != o.tab[v | 1 << j]) return false;
			return true;
		};
		for (int q = 0; q < 3; q++) if (!fives[q].load && fives[q].k >= 0)
		{
			const cell &o = node(fives[q].s);
			for (int j = 0; j < o.nv; j++) if (o.uses >> j & 1 && clean(o.v[j]) == s) { if (!menu_only(fives[q])) return false; takers.insert(clean(fives[q].s)); }
		}
		for (size_t q = 0; q < six.size(); q++)
		{
			for (size_t k = 0; k < trails[q].size(); k++) if (trails[q][k].s == s)
			{
				if (k && !ours(trails[q][k - 1].s, six, trails, fives)) return false;
				takers.insert(k ? trails[q][k - 1].s : clean(six[q].s));
				if (k) continue;
				if (!menu_only(six[q])) return false;
			}
		}
		for (sig t : takers)
		{
			const int x = t >> 24 & 255, y = t >> 16 & 255, i = (t & 0xffff) / 6;
			for (int p = 0; p < 8; p++) { const uint32_t w = near(in[i * 8 + p], x, y); if (clean(source(w)) == s) inputs.insert(w); }
			for (int q = 0; q < 6; q++)
			{
				const sig o = (t & ~(sig)0xffff) | (i * 6 + q);
				if (takers.count(clean(o)) || !used(o)) continue;
				const cell &c = node(o);
				if (c.sdata && clean(c.sdata) == s) return false;
				if (c.tab.empty() ? c.pass && clean(c.pass) == s : false) return false;
				if (!c.tab.empty() && q / 3 == (int)(t & 0xffff) % 6 / 3 && !node(t).tab.empty()) continue; // the same function
				for (int j = 0; j < c.nv; j++) if (c.uses >> j & 1 && clean(c.v[j]) == s) return false;
			}
		}
		return !inputs.empty() && taken(s) == (int)inputs.size();
	}

	// The second bit of the three colours. Done for all three, or for none
	bool letters(const std::pair<sig, int> &menu, const look *colors, spotmap &out)
	{
		const size_t keep = undo.size();
		spotmap mine;
		for (int n = 0; n < 3; n++)
		{
			look fives[3];
			for (int q = 0; q < 3; q++) { fives[q] = colors[q]; again(fives[q]); }
			std::vector<look> six; std::vector<step> trails[3];
			look seven = look(); bool ok = true;
			for (int q = 0; q < 3; q++)
			{
				auto w = way(q * 8 + 6); auto f = w.find(menu);
				if (f == w.end()) ok = false; else six.push_back(f->second);
			}
			{ auto w = way(n * 8 + 7); auto f = w.find(menu); if (f == w.end()) ok = false; else seven = f->second; }
			if (ok && same(seven, six[n])) continue; // as in most cores
			bool ai = false, bi[3] = { false, false, false };
			const sig text = ok ? settled(seven, ai) : 0;
			if (!text || six[n].load || six[n].k < 0) ok = false;
			if (ok)
			{
				for (int q = 0; q < 3; q++) if (sig v = settled(six[q], bi[q])) trails[q] = trail(v);
				const std::vector<step> from = trail(text);
				std::vector<std::map<uint32_t, int> > nets(from.size());
				for (size_t t = 0; t < from.size(); t++)
				{
					const sig s = from[t].s;
					const int k = (s & 0xffff) / 3 * 3;
					if ((s >> 56 & 15) != ID_CELL) continue;
					for (int q = 0; q < 3; q++)
					{
						const sig o = (s & ~(sig)0xffff) | (k + q);
						if (clean(o) == s) ends(near(outp[k + q], o >> 24 & 255, o >> 16 & 255), 0, &nets[t]);
					}
				}
				const sig cellof = six[n].s, key = node(cellof).v[six[n].k];
				std::vector<step> mend; // the cells where it can be done
				for (auto &e : trails[n]) if ((e.s >> 56 & 15) == ID_CELL && !(e.s & BACK) && ours(e.s, six, trails, fives)) mend.push_back(e);
				int longest = 0;
				for (auto &e : nets) for (auto &w : e) longest = std::max(longest, w.second);
				longest += 2;
				// or as many as another signal passes there already
				for (int q = 0; q < 7; q++)
				{
					const sig s = q < 3 ? six[q].s : q < 6 ? fives[q - 3].s : seven.s;
					for (int p = 0; p < 8; p++) { int h = 0; for (uint32_t w = near(in[(s & 0xffff) / 6 * 8 + p], s >> 24 & 255, s >> 16 & 255); h < 80 && (w = before(w)); h++) ; longest = std::max(longest, h); }
				}
				bool done = false;
				for (int wires = 0; wires < 9 && !done; wires += wires < 2 ? 1 : 2)
				{
					for (size_t m = 0; m < mend.size() && !done; m++)
					{
						const int stage = mend[m].stage + node(mend[m].s).reg;
						for (size_t t = 0; t < from.size() && !done; t++) if (from[t].stage == stage && !nets[t].empty())
							done = follow(mend[m].s, 0, 0, from[t], nets[t], from[t].inv ^ ai ^ bi[n] ^ mend[m].inv, wires, longest, mine);
					}
					for (size_t t = 0; t < from.size() && !done; t++) if (!from[t].stage && !nets[t].empty())
						done = follow(cellof, key, six[n].z, from[t], nets[t], from[t].inv ^ ai, wires, longest, mine);
				}
				ok = done;
			}
			if (!ok) { back_to(keep); return false; }
		}
		for (auto &e : mine) out[e.first] = e.second;
		return true;
	}

	// Is it beyond doubt that the second bit does something else than the letters? Most cores need nothing
	bool other(const std::pair<sig, int> &menu, std::vector<std::map<std::pair<sig, int>, look> > &L)
	{
		bool yes = false;
		for (int n = 0; n < 3; n++)
		{
			auto a = L[n * 8 + 7].find(menu), b = L[n * 8 + 6].find(menu);
			if (a == L[n * 8 + 7].end() || b == L[n * 8 + 6].end()) return false;
			bool ai, bi;
			if (a->second.con >= 0 || !settled(a->second, ai) || (b->second.con < 0 && !settled(b->second, bi))) return false;
			if (!same(a->second, b->second)) yes = true;
		}
		return yes;
	}

	int find(const uint8_t *core, size_t size, fe_tint_found *out)
	{
		why = out->why; why[0] = 0; out->count = out->places = 0;
		if (!head_ok(core, size)) { strcpy(why, "not a core"); return -1; }
		nibbles n = { core + FRAMES_AT, 0, (size - FRAMES_AT) * 2 };
		fr.resize((size_t)FRAMES * FRAME_BYTES);
		for (int x = 0; x < FRAMES; x++) { n.frame(&fr[(size_t)x * FRAME_BYTES]); if (n.at > n.end) break; }
		if (n.at > n.end || fr[0] != 0x84 || fr[1] != 0x3e || !frame_ok(&fr[0]) || !frame_ok(&fr[(size_t)(FRAMES - 1) * FRAME_BYTES])) { strcpy(why, "unknown layout"); return -1; }

		std::vector<std::map<std::pair<sig, int>, look> > L;
		for (int b = 0; b < 24; b++) L.push_back(way(b));

		struct result { int all, exact, depth, gray; look w[3], six[3]; bool has; std::pair<sig, int> menu; };
		std::vector<result> res;
		for (auto &q : L[21])
		{
			if (q.second.con < 0) continue;
			auto a = L[13].find(q.first), c = L[5].find(q.first);
			if (a == L[13].end() || c == L[5].end()) continue;
			if (a->second.s == c->second.s || a->second.s == q.second.s || c->second.s == q.second.s) continue;
			int all = 0, con = 0;
			for (int b = 0; b < 24; b++) { auto w = L[b].find(q.first); if (w != L[b].end()) { all++; if (w->second.con >= 0 && b % 8 != 5) con++; } }
			// Some menus are gray: this bit is off and the next one on, for red, green and blue
			look six[3]; int gray = 0, has = 0;
			for (int n = 0; n < 3; n++) { auto w = L[6 + n * 8].find(q.first); if (w != L[6 + n * 8].end()) { six[n] = w->second; has++; if (w->second.con >= 0) gray += w->second.con ? 4 : 1; } }
			if (gray == 3 || gray == 12) con -= 3;
			gray = gray == 3;
			// red is always on, green and blue always off, or as the letters are. Or none is on. Never a
			// signal that settles the other bits, too
			const bool usual = q.second.con == 0, none = q.second.con == 1 && a->second.con == 1 && c->second.con == 1;
			const bool exact = usual && a->second.con == 1 && c->second.con == 1;
			if (a->second.con == 0 || c->second.con == 0 || con > 2 || (!usual && !none) || (!exact && all < 22)) continue;
			result r;
			r.has = has == 3; r.menu = q.first;
			r.all = all; r.exact = exact || none; r.gray = gray;
			r.depth = std::max(q.second.depth, std::max(a->second.depth, c->second.depth));
			r.w[0] = c->second; r.w[1] = a->second; r.w[2] = q.second;
			for (int n = 0; n < 3; n++) r.six[n] = six[n];
			res.push_back(r);
		}
		std::stable_sort(res.begin(), res.end(), [](const result &a, const result &b) { return a.exact != b.exact ? a.exact > b.exact : a.all != b.all ? a.all > b.all : a.depth < b.depth; });
		std::map<uint32_t, fe_tint_spot> spots;
		std::set<sig> cells;
		for (size_t i = 0; i < res.size(); i++)
		{
			if (i && !res[i].exact) continue;
			std::map<uint32_t, fe_tint_spot> one = spots;
			bool ok = true, again = false, joined = false;
			for (int c = 0; c < 3; c++) if (cells.count(res[i].w[c].s)) again = true;
			if (again) continue;
			const size_t keep = undo.size();
			const size_t l0 = strlen(why);
			const bool odd = !i && res[i].has && (!res[i].exact || res[i].gray) && other(res[i].menu, L);
			if (odd)
			{
				std::map<uint32_t, fe_tint_spot> with = one, add, paint;
				if (letters(res[i].menu, res[i].w, add))
				{
					joined = true;
					for (int c = 0; c < 3 && joined; c++) joined = entries(res[i].w[c], c, paint);
					for (auto &e : add) { if (with.count(e.first) || paint.count(e.first)) joined = false; with[e.first] = e.second; }
					for (auto &e : paint) with[e.first] = e.second;
				}
				if (joined) one = with; else { back_to(keep); why[l0] = 0; }
			}
			// If they can not be joined: this bit off, 3
			for (int c = 0; !joined && c < 3 && ok; c++) ok = entries(res[i].w[c], c, one) && (!(res[i].gray || odd) || entries(res[i].six[c], 3, one));
			if (!ok) { if (!i) return -1; continue; }
			for (int c = 0; c < 3; c++) cells.insert(res[i].w[c].s);
			size_t l = strlen(why);
			auto nm = [&](sig s) { static char t[4][40]; static int u; u = (u + 1) & 3; snprintf(t[u], 40, "%d.%d.%d:%d", (int)(s >> 24 & 255), (int)(s >> 16 & 255), (int)(s & 0xffff) / 6, (int)(s & 0xffff) % 6); return t[u]; };
			snprintf(why + l, sizeof(out->why) - l, "[%s %s %s %d%s] ", nm(res[i].w[0].s), nm(res[i].w[1].s), nm(res[i].w[2].s), res[i].all, joined ? "J" : odd ? "O" : res[i].gray ? "G" : res[i].exact ? "" : "L");
			spots.swap(one); out->places++;
		}
		if (spots.empty()) { strcpy(why, "no menu found"); return -1; }
		int k = 0, last = -1;
		back_to(0);
		for (auto &s : spots)
		{
			if (s.second.bit == 3 && bit(s.second.x, s.second.y) == s.second.inv) continue; // it has this value
			if (s.second.x != last)
			{
				last = s.second.x;
				const uint8_t *f = &fr[(size_t)last * FRAME_BYTES];
				if (k >= (int)(sizeof(out->crc) / sizeof(out->crc[0])) || !frame_ok(f)) { strcpy(why, "frame"); return -1; }
				out->crc[k++] = f[FRAME_BYTES - 2] | f[FRAME_BYTES - 1] << 8;
			}
			if (out->count >= (int)(sizeof(out->spot) / sizeof(out->spot[0]))) { strcpy(why, "too many"); return -1; }
			out->spot[out->count++] = s.second;
		}
		return out->count;
	}
};

int fe_tint_find(const void *table, size_t table_size, const void *core, size_t size, fe_tint_found *out)
{
	finder *f = new finder;
	int r = -1;
	memset(out, 0, sizeof(*out));
	if (f->open(table, table_size)) r = f->find((const uint8_t *)core, size, out); else strcpy(out->why, "table");
	delete f;
	return r;
}

// ---- what was found, kept on the card ----

#define TINT_TABLE FE_DATA "core_colour.dat"
#define TINT_KNOWN FE_DATA "tint.bin" // one entry after the other, the last one of a core counts

struct known_head { char magic[4]; uint32_t name, size, time; uint16_t count, crcs; };
struct known_spot { uint16_t x, y; uint8_t bit, inv; };

static uint32_t name_hash(const char *s) { uint32_t h = 2166136261u; while (*s) h = (h ^ (uint8_t)*s++) * 16777619u; return h; }

static bool load_table(std::string &out)
{
	const std::string z = fe_read_file(TINT_TABLE);
	if (z.size() < 8 || memcmp(z.data(), "FETZ", 4)) return false;
	uint32_t n; memcpy(&n, z.data() + 4, 4);
	if (n > 32 << 20) return false;
	out.resize(n);
	mz_ulong len = n;
	return mz_uncompress((unsigned char *)&out[0], &len, (const unsigned char *)z.data() + 8, z.size() - 8) == MZ_OK && len == n;
}

// -1: not known
static int recall(const std::string &all, const known_head &want, fe_tint_found *f, std::string *rest)
{
	int r = -1;
	for (size_t at = 0; at + sizeof(known_head) <= all.size();)
	{
		known_head h; memcpy(&h, &all[at], sizeof(h));
		const size_t len = sizeof(h) + h.crcs * 2 + h.count * sizeof(known_spot);
		if (memcmp(h.magic, want.magic, 4) || h.count > sizeof(f->spot) / sizeof(f->spot[0]) || h.crcs > sizeof(f->crc) / sizeof(f->crc[0]) || at + len > all.size()) break;
		if (h.name != want.name) { if (rest) rest->append(all, at, len); }
		else if (h.size == want.size && h.time == want.time)
		{
			r = f->count = h.count;
			memcpy(f->crc, &all[at + sizeof(h)], h.crcs * 2);
			memcpy((void *)f->spot, &all[at + sizeof(h) + h.crcs * 2], h.count * sizeof(known_spot));
		}
		at += len;
	}
	return r;
}

void *fe_tint_core(const char *path, const void *core, size_t *size, int bits)
{
	static_assert(sizeof(known_spot) == sizeof(fe_tint_spot) && sizeof(known_spot) == 6, "size of the entries on the card");
	struct stat st;
	if (bits < 0 || stat(path, &st)) return 0;
	const std::string known = fe_read_file(TINT_KNOWN);
	std::vector<fe_tint_found> room(1);
	fe_tint_found &f = room[0];
	memset((void *)&f, 0, sizeof(f));
	known_head h = { { 'F', 'T', 'K', '3' }, name_hash(path), (uint32_t)*size, (uint32_t)st.st_mtime, 0, 0 };
	int n = recall(known, h, &f, 0);
	if (n == 0) return 0;
	if (n > 0)
	{
		void *r = fe_tint_paint(core, size, &f, bits);
		if (r) return r;
	}
	std::string table;
	if (!load_table(table)) return 0;
	n = fe_tint_find(table.data(), table.size(), core, *size, &f);
	printf("Frontend: colour of the menu of %s: %d %s\n", path, n, f.why);
	if (n < 0 && !strcmp(f.why, "table")) return 0; // of another version: nothing to remember
	void *r = n > 0 ? fe_tint_paint(core, size, &f, bits) : 0;

	std::string all;
	fe_tint_found none;
	recall(known, h, &none, &all); // without the older builds of this core
	int last = -1;
	for (int i = 0; r && i < f.count; i++) if (f.spot[i].x != last) { last = f.spot[i].x; h.crcs++; }
	h.count = r ? f.count : 0;
	all.append((const char *)&h, sizeof(h));
	all.append((const char *)f.crc, h.crcs * 2);
	all.append((const char *)f.spot, h.count * sizeof(known_spot));
	fe_write_file(TINT_KNOWN, all);
	return r;
}
