#include "fe_live.h"
#include <pthread.h>
#include <sched.h>
#include <string.h>
#include <unistd.h>
#include <algorithm>
#include "../shmem.h"
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif

// sys/ascal.vhd: up to three buffers, each with a header that is written when its frame is complete
#define RAW_BASE 0x20000000
#define RAW_SIZE 0x800000

static const uint8_t *raw_map()
{
	static const uint8_t *map = nullptr;
	if (!map) map = (const uint8_t*)shmem_map(RAW_BASE, RAW_SIZE * 3);
	return map;
}

static const uint8_t *newest()
{
	const uint8_t *m = raw_map();
	if (!m || m[0] != 1 || m[1] != 1) return nullptr;
	if (!(m[5] & 16)) return m; // low latency: only one is in use
	for (int i = 0; i < 3; i++)
	{
		bool last = true;
		const uint8_t *b = m + i * RAW_SIZE;
		if (b[0] != 1 || b[1] != 1) continue;
		for (int k = 1; k < 3; k++)
		{
			const uint8_t *o = m + (i + k) % 3 * RAW_SIZE;
			const int age = ((b[5] >> 5) - (o[5] >> 5)) & 7;
			if (o[0] == 1 && (age == 0 || age > 4)) last = false;
		}
		if (last) return b;
	}
	return m;
}

static int word(const uint8_t *p) { return p[0] << 8 | p[1]; }

// Interlaced frames lie in two buffers, one half in each
static bool good(const uint8_t *b)
{
	const int w = word(b + 6), h = word(b + 8), pitch = word(b + 10);
	return !(b[5] & 1) && w >= 16 && h >= 16 && w <= 2048 && h <= 2048 && pitch >= w * 3 && word(b + 2) + (int64_t)pitch * h <= RAW_SIZE;
}

static bool swaps(const FeCoreFb &f, int w, int h) { return f.w && abs(f.w - h) + abs(f.h - w) < abs(f.w - w) + abs(f.h - h); }

bool fe_live_ready(const FeCoreFb &f)
{
	const uint8_t *b = newest();
	if (!b || !good(b)) return false;
	// a picture that the core makes in memory: only if it is a turned frame, like in sys/arcade_video.v
	if (f.w && (f.base >> 25 != 0x24000000 >> 25 || (f.format & 7) != 6)) return false;
	const int lines = word(b + (swaps(f, word(b + 6), word(b + 8)) ? 6 : 8));
	return lines >= 136 && lines <= FE_LIVE_LINES; // the menu needs room
}

int fe_live_count()
{
	const uint8_t *b = newest();
	return b ? b[5] >> 5 : -1;
}

bool fe_live_size(int &w, int &h)
{
	const uint8_t *b = newest();
	if (!b || !word(b + 12) || !word(b + 14)) return false;
	w = word(b + 12);
	h = word(b + 14);
	return true;
}

// Several times faster than memcpy() with memory that is not cached. n: a multiple of 64
static void copy(uint8_t *d, const uint8_t *s, int n)
{
#ifdef __ARM_NEON
	asm volatile("1: vldmia %1!,{d0-d7}\n vstmia %0!,{d0-d7}\n subs %2,%2,#64\n bgt 1b" : "+r"(d), "+r"(s), "+r"(n) :: "d0", "d1", "d2", "d3", "d4", "d5", "d6", "d7", "cc", "memory");
#else
	memcpy(d, s, n);
#endif
}

void FeLive::menu(const FeImage &b, const FeImage &w)
{
	black = b; white = w;
	menu_new = true;
}

// The dots keep their size across. Down, one is a line of the game, or two if there are enough
void FeLive::place_menu()
{
	menu_new = false;
	menu_page_w = page_w; menu_lines = lines;
	menu_w = menu_h = 0;
	int x0 = black.w, x1 = 0, y0 = black.h, y1 = 0;
	for (int y = 0; y < black.h; y++) for (int x = 0; x < black.w; x++)
	{
		const size_t i = (size_t)y * black.w + x;
		if ((white.px[i] >> 8 & 255) - (black.px[i] >> 8 & 255) == 255) continue;
		x0 = std::min(x0, x); x1 = std::max(x1, x + 1);
		y0 = std::min(y0, y); y1 = std::max(y1, y + 1);
	}
	if (x0 >= x1) return;
	const int dx = std::max(1, page_w / black.w), dy = lines >= (y1 - y0) * 2 + 8 ? 2 : 1;
	menu_w = std::min(page_w, (x1 - x0) * dx) & ~7;
	menu_x = std::max(0, x0 * page_w / black.w);
	menu_h = std::min(lines, (y1 - y0) * dy);
	menu_y = std::max(0, std::min(lines - menu_h, lines / 2 - (black.h / 2 - y0) * dy));
	layer.resize((size_t)menu_w * menu_h * 4);
	clear.resize((size_t)menu_w * menu_h);
	for (int y = 0; y < menu_h; y++) for (int x = 0; x < menu_w; x++)
	{
		const size_t i = (size_t)(y0 + y / dy) * black.w + x0 + x / dx, o = (size_t)y * menu_w + x;
		const uint32_t b = black.px[i];
		for (int c = 0; c < 4; c++) layer[o * 4 + c] = b >> (c * 8);
		layer[o * 4 + 3] = 0;
		clear[o] = (white.px[i] >> 8 & 255) - (b >> 8 & 255);
	}
}

bool FeLive::read()
{
	const uint8_t *b = newest();
	if (!b || !good(b)) return false;
	const uint8_t *from = b + word(b + 2);
	const int pitch = word(b + 10);
	raw_w = word(b + 6); raw_h = word(b + 8);
	raw.resize((size_t)pitch * raw_h + 128);
	raw_pitch = pitch;
	copy(raw.data(), from, pitch * raw_h);
	return true;
}

void FeLive::upright(int t, std::vector<uint32_t> &to, int &w, int &h) const
{
	w = t & SWAP ? raw_h : raw_w;
	h = t & SWAP ? raw_w : raw_h;
	to.resize((size_t)w * h);
	const int step_x = (t & SWAP ? raw_pitch : 3) * (t & FLIP_X ? -1 : 1), step_y = (t & SWAP ? 3 : raw_pitch) * (t & FLIP_Y ? -1 : 1);
	const uint8_t *first = raw.data() + (t & FLIP_X ? -step_x * (w - 1) : 0) + (t & FLIP_Y ? -step_y * (h - 1) : 0);
	for (int y = 0; y < h; y++)
	{
		const uint8_t *s = first + (ptrdiff_t)step_y * y;
		uint32_t *d = &to[(size_t)y * w];
		int x = 0;
#ifdef __ARM_NEON
		if (step_x == 3) for (; x + 16 <= w; x += 16, s += 48)
		{
			const uint8x16x3_t p = vld3q_u8(s);
			const uint8x16x4_t q = { { p.val[2], p.val[1], p.val[0], vdupq_n_u8(255) } };
			vst4q_u8((uint8_t*)(d + x), q);
		}
#endif
		for (; x < w; x++, s += step_x) d[x] = 0xFF000000 | s[0] << 16 | s[1] << 8 | s[2];
	}
}

void FeLive::turned(const FeImage &core)
{
	if (!core.ok() || !read()) { sure = false; return; }
	const bool swap = swaps({ 0, core.w, core.h, 0, 0 }, raw_w, raw_h);
	enum { N = 24 };
	const auto small = [](const uint32_t *p, int w, int h, int *o)
	{
		for (int y = 0; y < N; y++) for (int x = 0; x < N; x++)
		{
			int sum = 0, n = 0;
			for (int v = y * h / N; v < std::max(y * h / N + 1, (y + 1) * h / N); v++) for (int u = x * w / N; u < std::max(x * w / N + 1, (x + 1) * w / N); u++, n++)
			{
				const uint32_t c = p[(size_t)v * w + u];
				sum += (c >> 16 & 255) + (c >> 8 & 255) * 2 + (c & 255);
			}
			o[y * N + x] = sum / n;
		}
	};
	int want[N * N], is[N * N], w, h;
	small(core.px.data(), core.w, core.h, want);
	int64_t best = INT64_MAX, second = INT64_MAX;
	int at = 0;
	std::vector<uint32_t> i;
	for (int t = swap; t < 8; t += 2)
	{
		upright(t, i, w, h);
		small(i.data(), w, h, is);
		int64_t d = 0;
		for (int k = 0; k < N * N; k++) d += (int64_t)(is[k] - want[k]) * (is[k] - want[k]);
		if (d < best) { second = best; best = d; at = t; }
		else second = std::min(second, d);
	}
	sure = second > N * N * 16 && best * 2 < second; // a black picture tells nothing
	if (sure) turn = at;
	else if ((turn & SWAP) != swap) turn = swap ? SWAP | FLIP_Y : 0; // most are turned this way
}

int FeLive::take(const FeLens &lens, unsigned lens_id, int W, int w)
{
	if (!read()) return 0;
	wide = turn & SWAP ? raw_h : raw_w;
	lines = turn & SWAP ? raw_w : raw_h;
	if (lines > FE_LIVE_LINES) return 0;
	page_w = W;
	w = std::max(16, std::min(w, W));
	if (across != w || made_from != wide || made_to != w || made_lens != lens_id)
	{
		across = made_to = w; made_from = wide; made_lens = lens_id;
		lens.columns(wide, w, columns);
		fine = w;
		plan();
		half = !copies && !pair;
		if (half) // a soft picture: every other pixel is enough, the ones between are the mean
		{
			for (int c = 0; c < 3; c++) masks_of_half[c] = masks[c];
			fine = (w + 1) / 2;
			lens.columns(wide, fine, columns);
			for (FeColumn &f : columns) memset(f.mask, 64, sizeof(f.mask));
			plan();
		}
	}
	if (menu_new || menu_page_w != W || menu_lines != lines) place_menu();
	return lines;
}

#ifdef __ARM_NEON
static inline void transpose(uint8x8_t *v)
{
	const uint8x8x2_t a = vtrn_u8(v[0], v[1]), b = vtrn_u8(v[2], v[3]), c = vtrn_u8(v[4], v[5]), d = vtrn_u8(v[6], v[7]);
	const uint16x4x2_t e = vtrn_u16(vreinterpret_u16_u8(a.val[0]), vreinterpret_u16_u8(b.val[0])), f = vtrn_u16(vreinterpret_u16_u8(a.val[1]), vreinterpret_u16_u8(b.val[1]));
	const uint16x4x2_t g = vtrn_u16(vreinterpret_u16_u8(c.val[0]), vreinterpret_u16_u8(d.val[0])), h = vtrn_u16(vreinterpret_u16_u8(c.val[1]), vreinterpret_u16_u8(d.val[1]));
	const uint32x2x2_t p = vtrn_u32(vreinterpret_u32_u16(e.val[0]), vreinterpret_u32_u16(g.val[0])), q = vtrn_u32(vreinterpret_u32_u16(f.val[0]), vreinterpret_u32_u16(h.val[0]));
	const uint32x2x2_t r = vtrn_u32(vreinterpret_u32_u16(e.val[1]), vreinterpret_u32_u16(g.val[1])), s = vtrn_u32(vreinterpret_u32_u16(f.val[1]), vreinterpret_u32_u16(h.val[1]));
	v[0] = vreinterpret_u8_u32(p.val[0]); v[4] = vreinterpret_u8_u32(p.val[1]); v[1] = vreinterpret_u8_u32(q.val[0]); v[5] = vreinterpret_u8_u32(q.val[1]);
	v[2] = vreinterpret_u8_u32(r.val[0]); v[6] = vreinterpret_u8_u32(r.val[1]); v[3] = vreinterpret_u8_u32(s.val[0]); v[7] = vreinterpret_u8_u32(s.val[1]);
}
#endif

// Eight lines of the upright game from y on, with two pixels more at both ends for the filter
void FeLive::gather(Hand &hand, int y)
{
	auto &cols = hand.cols;
	const int pitch = wide + 16;
	cols.resize((size_t)pitch * 8 * 4 + 64);
	const bool swap = turn & SWAP, fx = turn & FLIP_X, fy = turn & FLIP_Y;
	const auto row = [&](int l) { return (uint32_t*)cols.data() + (size_t)l * pitch + 2; };
	const int n = std::min(8, lines - y);
	int x = 0;
#ifdef __ARM_NEON
	const uint8x8_t full = vdup_n_u8(255);
	if (!plain && swap && n == 8) for (; x + 8 <= wide; x += 8)
	{
		uint8x8_t v[3][8];
		for (int k = 0; k < 8; k++)
		{
			const uint8_t *s = &raw[(size_t)(fx ? wide - 1 - x - k : x + k) * raw_pitch + (fy ? lines - 8 - y : y) * 3];
			__builtin_prefetch(s + (fx ? -8 : 8) * raw_pitch);
			const uint8x8x3_t p = vld3_u8(s);
			for (int c = 0; c < 3; c++) v[c][k] = fy ? vrev64_u8(p.val[2 - c]) : p.val[2 - c];
		}
		for (int c = 0; c < 3; c++) transpose(v[c]);
		for (int l = 0; l < 8; l++) { const uint8x8x4_t p = { { v[0][l], v[1][l], v[2][l], full } }; vst4_u8((uint8_t*)(row(l) + x), p); }
	}
	if (!plain && !swap)
	{
		for (int l = 0; l < n; l++)
		{
			const uint8_t *s = &raw[(size_t)(fy ? lines - 1 - y - l : y + l) * raw_pitch];
			for (int k = 0; k + 8 <= wide; k += 8)
			{
				const uint8x8x3_t p = vld3_u8(s + (fx ? wide - 8 - k : k) * 3);
				const uint8x8x4_t o = { { fx ? vrev64_u8(p.val[2]) : p.val[2], fx ? vrev64_u8(p.val[1]) : p.val[1], fx ? vrev64_u8(p.val[0]) : p.val[0], full } };
				vst4_u8((uint8_t*)(row(l) + k), o);
			}
		}
		x = wide & ~7;
	}
#endif
	for (int l = 0; l < n; l++)
	{
		uint32_t *o = row(l);
		for (int u = x; u < wide; u++)
		{
			const int sx = fx ? wide - 1 - u : u, sy = fy ? lines - 1 - y - l : y + l;
			const uint8_t *s = swap ? &raw[(size_t)sx * raw_pitch + sy * 3] : &raw[(size_t)sy * raw_pitch + sx * 3];
			o[u] = 0xFF000000 | s[0] << 16 | s[1] << 8 | s[2];
		}
		o[-2] = o[-1] = o[0];
		o[wide] = o[wide + 1] = o[wide + 2] = o[wide - 1];
	}
}

// For each of the four pixels that a pixel of the page may be made of: its part, and where a run of
// them comes from the same one. Parts are signed: what is added and what is taken away
void FeLive::plan()
{
	for (int c = 0; c < 3; c++) { masks[c].assign(fine + 16, 0); for (int x = 0; x < fine; x++) masks[c][x] = columns[x].mask[c]; }
	copies = true;
	few.clear();
	for (int k = 0; k < 4; k++)
	{
		Tap &t = taps[k];
		t.runs.clear();
		t.add.assign(fine + 16, 0);
		t.take.assign(fine + 16, 0);
		t.adds = t.takes = false;
		for (int x = 0; x < fine; x++)
		{
			const FeColumn &f = columns[x];
			for (int i = 0; i < f.all; i++) if (f.t[i].at == k - 1)
			{
				if (!f.t[i].k) continue;
				(i < f.more ? t.add : t.take)[x] = f.t[i].k;
				(i < f.more ? t.adds : t.takes) = true;
			}
		}
	}
	for (int x = 0; x < fine; x++)
	{
		const FeColumn &f = columns[x];
		if (f.all == 1 && f.t[0].k == 128) continue;
		Mixed m = { (short)x, (short)f.at, (uint8_t)f.more, (uint8_t)f.all, {}, {} };
		for (int i = 0; i < f.all; i++) { m.from[i] = f.t[i].at; m.k[i] = f.t[i].k; }
		few.push_back(m);
	}
	if (few.size() * 3 > (size_t)fine) { copies = false; few.clear(); } // faster in other ways
	pair = !copies && taps[1].adds && taps[2].adds && !taps[1].takes && !taps[2].takes && !taps[0].adds && !taps[0].takes && !taps[3].adds && !taps[3].takes;
	for (int k = 0; k < 4; k++) for (int x = 0; x < fine; x++)
	{
		if (copies && k != 1) break;
		const int from = columns[x].at + (copies ? columns[x].t[0].at : k - 1);
		std::vector<Run> &r = taps[k].runs;
		if (!r.empty() && r.back().from == from) r.back().n++;
		else r.push_back({ (short)x, (short)from, (short)1 });
	}
}

#ifdef __ARM_NEON
static inline uint8x8_t shade(uint8x8_t v, const uint8_t *m) { return vqshrn_n_u16(vmull_u8(v, vld1_u8(m)), 6); }

static void only_mask(const uint8_t *__restrict d, const uint8_t *const m[3], uint8_t *__restrict e, int n)
{
	const uint8_t *m0 = m[0], *m1 = m[1], *m2 = m[2];
	for (int x = 0; x < n; x += 8, d += 32, e += 32)
	{
		__builtin_prefetch(d + 96);
		uint8x8x4_t p = vld4_u8(d);
		p.val[0] = shade(p.val[0], m0 + x); p.val[1] = shade(p.val[1], m1 + x); p.val[2] = shade(p.val[2], m2 + x);
		vst4_u8(e, p);
	}
}

static void two(const uint8_t *const in[2], const uint8_t *const k[2], const uint8_t *const m[3], uint8_t *__restrict e, int n)
{
	const uint8_t *a = in[0], *b = in[1], *ka = k[0], *kb = k[1], *m0 = m[0], *m1 = m[1], *m2 = m[2];
	for (int x = 0; x < n; x += 8, a += 32, b += 32, e += 32)
	{
		__builtin_prefetch(a + 96); __builtin_prefetch(b + 96);
		uint8x8x4_t p = vld4_u8(a);
		const uint8x8x4_t q = vld4_u8(b);
		const uint8x8_t i = vld1_u8(ka + x), j = vld1_u8(kb + x);
		const uint16x8_t u = vmlal_u8(vmull_u8(p.val[0], i), q.val[0], j), v = vmlal_u8(vmull_u8(p.val[1], i), q.val[1], j), w = vmlal_u8(vmull_u8(p.val[2], i), q.val[2], j);
		p.val[0] = shade(vqshrn_n_u16(u, 7), m0 + x); p.val[1] = shade(vqshrn_n_u16(v, 7), m1 + x); p.val[2] = shade(vqshrn_n_u16(w, 7), m2 + x);
		vst4_u8(e, p);
	}
}

// add: what the four count, take: what is taken away
template<bool TAKES> static void four(const uint8_t *const in[4], const uint8_t *const add[4], const uint8_t *const take[4], const uint8_t *const m[3], uint8_t *__restrict e, int n)
{
	const uint8_t *a = in[0], *b = in[1], *c = in[2], *d = in[3], *ka = add[0], *kb = add[1], *kc = add[2], *kd = add[3], *m0 = m[0], *m1 = m[1], *m2 = m[2];
	const uint8_t *ta = take[0], *tb = take[1], *tc = take[2], *td = take[3];
	for (int x = 0; x < n; x += 8, a += 32, b += 32, c += 32, d += 32, e += 32)
	{
		__builtin_prefetch(a + 96); __builtin_prefetch(b + 96); __builtin_prefetch(c + 96); __builtin_prefetch(d + 96);
		uint16x8_t u, v, w, tu, tv, tw;
		const auto one = [&](const uint8_t *s, const uint8_t *k, const uint8_t *t, bool first) __attribute__((always_inline))
		{
			const uint8x8x4_t p = vld4_u8(s);
			const uint8x8_t i = vld1_u8(k + x);
			if (first) { u = vmull_u8(p.val[0], i); v = vmull_u8(p.val[1], i); w = vmull_u8(p.val[2], i); }
			else { u = vmlal_u8(u, p.val[0], i); v = vmlal_u8(v, p.val[1], i); w = vmlal_u8(w, p.val[2], i); }
			if (!TAKES) return;
			const uint8x8_t j = vld1_u8(t + x);
			if (first) { tu = vmull_u8(p.val[0], j); tv = vmull_u8(p.val[1], j); tw = vmull_u8(p.val[2], j); }
			else { tu = vmlal_u8(tu, p.val[0], j); tv = vmlal_u8(tv, p.val[1], j); tw = vmlal_u8(tw, p.val[2], j); }
		};
		one(a, ka, ta, true); one(b, kb, tb, false); one(c, kc, tc, false); one(d, kd, td, false);
		if (TAKES) { u = vqsubq_u16(u, tu); v = vqsubq_u16(v, tv); w = vqsubq_u16(w, tw); }
		const uint8x8x4_t p = { { shade(vqshrn_n_u16(u, 7), m0 + x), shade(vqshrn_n_u16(v, 7), m1 + x), shade(vqshrn_n_u16(w, 7), m2 + x), vdup_n_u8(255) } };
		vst4_u8(e, p);
	}
}
#endif

// One of these lines through the filter fine and the mask, into the strip
void FeLive::filter(Hand &hand, int l, uint8_t *out)
{
	auto &cols = hand.cols;
	auto &wide_line = hand.wide_line;
	const int left = (page_w - across) / 2;
	{
		const uint32_t *s = (const uint32_t*)cols.data() + (size_t)l * (wide + 16) + 2;
		uint32_t *d = half ? (uint32_t*)hand.wide_line[4] : (uint32_t*)hand.strip.data() + left, *e = half ? d : (uint32_t*)out + left;
		int x = 0;
#ifdef __ARM_NEON
		if (!plain)
		{
			const uint32_t *line[4] = {};
			for (int k = 0; k < 4; k++)
			{
				if (copies ? k != 1 : !taps[k].adds && !taps[k].takes) continue;
				uint32_t *o = copies ? d : (uint32_t*)wide_line[k];
				line[k] = o;
				for (const Run &r : taps[k].runs) // in their order: too much is written over
				{
					const uint32x4_t v = vld1q_dup_u32(s + r.from);
					uint32_t *to = o + r.to;
					vst1q_u32(to, v);
					vst1q_u32(to + 4, v);
					for (int i = 8; i < r.n; i += 4) vst1q_u32(to + i, v);
				}
			}
			if (copies) std::fill_n(d + fine, 8, 0); // the last run was too long
			for (const Mixed &m : few)
			{
				const uint32_t *p = s + m.at;
				uint16x8_t v = vmull_u8(vreinterpret_u8_u32(vld1_dup_u32(p + m.from[0])), vdup_n_u8(m.k[0]));
				for (int t = 1; t < m.more; t++) v = vqaddq_u16(v, vmull_u8(vreinterpret_u8_u32(vld1_dup_u32(p + m.from[t])), vdup_n_u8(m.k[t])));
				for (int t = m.more; t < m.all; t++) v = vqsubq_u16(v, vmull_u8(vreinterpret_u8_u32(vld1_dup_u32(p + m.from[t])), vdup_n_u8(m.k[t])));
				vst1_lane_u32(d + m.to, vreinterpret_u32_u8(vqshrn_n_u16(v, 7)), 0);
			}
			const uint8_t *const m[3] = { masks[0].data(), masks[1].data(), masks[2].data() };
			if (copies) only_mask((const uint8_t*)d, m, (uint8_t*)e, fine & ~7);
			else
			{
				const uint8_t *in[4], *add[4], *take[4];
				bool takes = false;
				for (int k = 0; k < 4; k++)
				{
					in[k] = (const uint8_t*)line[k];
					add[k] = taps[k].add.data();
					take[k] = taps[k].take.data();
					if (!line[k]) in[k] = (const uint8_t*)(line[1] ? line[1] : line[2]); // with no part
					takes |= taps[k].takes;
				}
				if (pair) two(in + 1, add + 1, m, (uint8_t*)e, fine & ~7);
				else if (takes) four<true>(in, add, take, m, (uint8_t*)e, fine & ~7);
				else four<false>(in, add, take, m, (uint8_t*)e, fine & ~7);
			}
			x = fine & ~7;
		}
#endif
		for (; x < fine; x++)
		{
			const FeColumn &f = columns[x];
			uint8_t *o = (uint8_t*)(e + x);
			for (int c = 0; c < 3; c++)
			{
				const auto at = [&](int t) { return ((const uint8_t*)(s + f.at + f.t[t].at))[c] * f.t[t].k; };
				int v = at(0);
				for (int t = 1; t < f.more; t++) v = std::min(65535, v + at(t));
				for (int t = f.more; t < f.all; t++) v = std::max(0, v - at(t));
				o[c] = std::min(255, std::min(255, v >> 7) * f.mask[c] >> 6);
			}
			o[3] = 255;
		}
		if (!half) return;
		e[fine] = e[fine - 1];
		uint32_t *o = (uint32_t*)out + left;
		x = 0;
#ifdef __ARM_NEON
		if (!plain) for (; x + 16 <= across; x += 16)
		{
			const uint8_t *at = (const uint8_t*)(e + x / 2);
			__builtin_prefetch(at + 96);
			const uint8x8x4_t a = vld4_u8(at), b = vld4_u8(at + 4);
			uint8x8x4_t p, q;
			for (int c = 0; c < 3; c++)
			{
				const uint8x8x2_t z = vzip_u8(a.val[c], vhadd_u8(a.val[c], b.val[c]));
				p.val[c] = vqshrn_n_u16(vmull_u8(z.val[0], vld1_u8(&masks_of_half[c][x])), 6);
				q.val[c] = vqshrn_n_u16(vmull_u8(z.val[1], vld1_u8(&masks_of_half[c][x + 8])), 6);
			}
			p.val[3] = q.val[3] = vdup_n_u8(255);
			vst4_u8((uint8_t*)(o + x), p);
			vst4_u8((uint8_t*)(o + x + 8), q);
		}
#endif
		for (; x < across; x++) for (int c = 0; c < 4; c++)
		{
			const uint8_t *a = (const uint8_t*)(e + x / 2) + c;
			((uint8_t*)(o + x))[c] = c == 3 ? 255 : std::min(255, (x & 1 ? (a[0] + a[4]) >> 1 : a[0]) * masks_of_half[c][x] >> 6);
		}
	}
}

void FeLive::overlay(Hand &hand, int y)
{
	auto &strip = hand.strip;
	const int m = y - menu_y;
	if (m >= 0 && m < menu_h)
	{
		uint8_t *d = &strip[menu_x * 4];
		const uint8_t *s = &layer[(size_t)m * menu_w * 4], *k = &clear[(size_t)m * menu_w];
		int x = 0;
#ifdef __ARM_NEON
		if (!plain) for (; x + 8 <= menu_w; x += 8)
		{
			uint8x8x4_t p = vld4_u8(d + x * 4);
			const uint8x8x4_t o = vld4_u8(s + x * 4);
			const uint8x8_t q = vld1_u8(k + x);
			for (int c = 0; c < 3; c++) p.val[c] = vqadd_u8(o.val[c], vshrn_n_u16(vaddw_u8(vmull_u8(p.val[c], q), p.val[c]), 8));
			vst4_u8(d + x * 4, p);
		}
#endif
		for (; x < menu_w; x++) for (int c = 0; c < 3; c++) d[x * 4 + c] = std::min(255, s[x * 4 + c] + (d[x * 4 + c] * (k[x] + 1) >> 8));
	}
}

// The lines are shared with the core of the main loop, eight at a time: it takes what it can
void FeLive::work(Hand &hand)
{
	const int left = (page_w - across) / 2;
	hand.strip.assign((size_t)page_w * 4 + 1024, 0); // black at both sides of the game
	hand.wide_line.resize(5);
	for (int y; (y = next.fetch_add(8)) < lines;)
	{
		const int n = std::min(8, lines - y);
		gather(hand, y);
		for (int l = 0; l < n; l++) // one line at a time: it stays in the first cache
		{
			uint8_t *to = goal + (size_t)(y + l) * goal_stride;
			const bool over = y + l >= menu_y && y + l < menu_y + menu_h;
			if (!over && !(across & 7)) { filter(hand, l, to); continue; }
			if (menu_w && (menu_x < left || menu_x + menu_w > left + across)) std::fill(hand.strip.begin(), hand.strip.end(), 0); // of the line before
			filter(hand, l, hand.strip.data());
			if (over) overlay(hand, y + l);
			copy(to + goal_x0, &hand.strip[goal_x0], goal_x1 - goal_x0);
		}
		done += n;
	}
}

void FeLive::help()
{
	std::unique_lock<std::mutex> l(lock);
	while (true)
	{
		call.wait(l, [&] { return called || quit; });
		if (quit) return;
		called = false;
		busy = true;
		l.unlock();
		work(hands[1]);
		l.lock();
		busy = false;
	}
}

FeLive::~FeLive()
{
	{ std::lock_guard<std::mutex> l(lock); quit = true; }
	call.notify_one();
	if (helper.joinable()) helper.join();
}

void FeLive::forget()
{
	for (Hand &h : hands) h = Hand();
	std::vector<uint8_t>().swap(raw);
	std::vector<uint8_t>().swap(layer);
	std::vector<uint8_t>().swap(clear);
	black = white = FeImage();
	made_to = menu_page_w = 0;
	for (Page &p : pages) p = Page();
}

void FeLive::draw(uint8_t *page, int stride)
{
	const int left = (page_w - across) / 2;
	int x0 = left, x1 = left + across;
	if (menu_w) { x0 = std::min(x0, menu_x); x1 = std::max(x1, menu_x + menu_w); }
	x0 = x0 * 4 & ~63;
	x1 = std::min(stride, (x1 * 4 + 63) & ~63);
	Page &was = pages[pages[0].at && pages[0].at != page];
	if (was.at != page || was.w != page_w || was.lines != lines || was.x0 != left || was.x1 != across || was.menu_x != menu_x || was.menu_y != menu_y || was.menu_w != menu_w || was.menu_h != menu_h)
	{
		static const uint8_t none[512] = {};
		for (int y = 0; y < lines; y++) for (int x = 0; x < stride; x += 512) copy(page + (size_t)y * stride + x, none, std::min(512, stride - x));
	}
	was = { page, page_w, lines, left, across, menu_x, menu_y, menu_w, menu_h };
	goal = page; goal_stride = stride; goal_x0 = x0; goal_x1 = x1;
	done = 0;
	next = 0;
	if (!plain && !alone)
	{
		std::lock_guard<std::mutex> l(lock);
		if (!helper.joinable()) helper = std::thread([this]
		{
#ifdef __linux__
			cpu_set_t set; CPU_ZERO(&set); CPU_SET(1, &set);
			pthread_setaffinity_np(pthread_self(), sizeof(set), &set);
#endif
			help();
		});
		called = true;
		call.notify_one();
	}
	work(hands[0]);
	for (int i = 0; done < lines && i < 1000; i++) usleep(100);
	std::unique_lock<std::mutex> l(lock);
	called = false; // it had no time to begin
	while (busy) { l.unlock(); usleep(50); l.lock(); }
}
