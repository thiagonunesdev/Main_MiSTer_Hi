#include "fe_lens.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <algorithm>
#include <array>
#include <string>
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif

// Lines without comments and empty ones, like FileReadLine()
static std::vector<std::string> lines_of(const char *file)
{
	std::vector<std::string> o;
	std::string t;
	FILE *f = fopen(file, "rb");
	if (!f) return o;
	char b[4096];
	while (size_t n = fread(b, 1, sizeof(b), f)) t.append(b, n);
	fclose(f);
	for (size_t i = 0, e; i < t.size(); i = e + 1)
	{
		e = std::min(t.size(), t.find('\n', i));
		std::string l = t.substr(i, e - i);
		while (!l.empty() && (unsigned char)l.back() <= ' ') l.pop_back();
		const size_t s = l.find_first_not_of(" \t");
		if (s != std::string::npos && l[s] != '#' && l[s] != ';') o.push_back(l.substr(s));
	}
	return o;
}

void FeLens::read_filter(const char *file, int version, Filter &f)
{
	memset(&f, 0, sizeof(f));
	std::vector<std::array<int, 4>> p;
	int scale = 2;
	if (file) for (auto &l : lines_of(file))
	{
		if (p.empty() && !strcasecmp(l.c_str(), "adaptive")) { f.adaptive = true; continue; }
		if (p.empty() && !strcasecmp(l.c_str(), "10bit")) { scale = 1; continue; }
		std::array<int, 4> v;
		if (sscanf(l.c_str(), "%d,%d,%d,%d", &v[0], &v[1], &v[2], &v[3]) != 4) continue;
		for (int &i : v) i *= scale;
		p.push_back(v);
	}
	int n = (int)p.size();
	if (f.adaptive) n /= 2;
	else if (n == 32) n = 16;
	const bool ok = n && n <= 256 && !(256 % n);
	if (!ok) f.adaptive = false;
	if ((version & 3) < 3) f.adaptive = false;
	const int step = version & 4 ? 1 : (version & 3) == 1 ? 16 : 4, bits = version & 4 ? ~0 : ~1;
	for (int i = 0; i < 256; i++) for (int k = 0; k < 4; k++)
	{
		const int at = i / step * step;
		if (!ok) f.a[i][k] = k == (i < 128 ? 1 : 2) ? 256 : 0; // the nearest pixel
		else
		{
			f.a[i][k] = p[at * n / 256][k] & bits;
			if (f.adaptive) f.b[i][k] = p[n + at * n / 256][k] & bits;
		}
	}
}

void FeLens::read_mask(const char *file, int out_h, int mode)
{
	memset(&mask, 0, sizeof(mask));
	if (mode <= 0) return;
	const std::vector<std::string> l = lines_of(file);
	size_t i = 0;
	for (size_t k = 0; k < l.size(); k++) // the last one that is not for a larger screen
	{
		int r;
		if (!strncasecmp(l[k].c_str(), "resolution=", 11) && sscanf(l[k].c_str() + 11, "%d", &r) == 1 && out_h >= r) i = k + 1;
	}
	bool v2 = false;
	int y = 0;
	for (; i < l.size(); i++)
	{
		const char *s = l[i].c_str();
		if (!mask.w)
		{
			if (!strcasecmp(s, "v2")) { v2 = true; continue; }
			if (!strncasecmp(s, "resolution=", 11)) continue;
			if (sscanf(s, "%d,%d", &mask.w, &mask.h) != 2 || mask.w < 1 || mask.h < 1 || mask.w > 16 || mask.h > 16) return;
			continue;
		}
		unsigned p[16] = {};
		int n = 0;
		for (int used = 0; n < 16 && sscanf(s, n ? ",%x%n" : "%x%n", &p[n], &used) == 1; n++) s += used;
		if (n != mask.w) return;
		for (int x = 0; x < 16; x++) mask.lut[y * 16 + x] = v2 ? p[x] & 0x7FF : ((p[x] & 7) << 8) | 0x2A;
		if (++y < mask.h) continue;
		mask.twice = mode == 2 || mode == 4;
		mask.turned = mode >= 3;
		mask.on = true;
		return;
	}
}

void FeLens::load(const FeLensSetup &s, int out_h)
{
	read_filter(s.filter ? s.horz : nullptr, s.version, horz);
	read_filter(s.filter ? s.vert : nullptr, s.version, vert);
	if (horz.adaptive) vert.adaptive = false; // the scaler has room for one
	read_mask(s.mask, out_h, s.mask_mode);

	gamma.resize(256 * 3);
	for (int i = 0; i < 256 * 3; i++) gamma[i] = i / 3;
	if (!s.gamma_on) return;
	int at = 0;
	for (auto &l : lines_of(s.gamma))
	{
		int c[3];
		const int n = sscanf(l.c_str(), "%d,%d,%d", &c[0], &c[1], &c[2]);
		if (n != 1 && n != 3) continue;
		for (int k = 0; k < 3; k++) gamma[at * 3 + k] = c[n == 1 ? 0 : k];
		if (++at == 256) break;
	}
}

static inline int clamp(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

// The pixel before a point of the screen, and how far it is from there, in 256 steps
static void place(int at, int from, int to, int &pixel, int &phase)
{
	const int n = (2 * at + 1) * from + to;
	pixel = n / (2 * to) - 1;
	phase = (int)((int64_t)(n % (2 * to)) * 256 / (2 * to));
}

// One line of the screen from T of the picture, bytes a multiple of 4
template<int T> static void mix(uint8_t *__restrict o, const uint8_t *const *s, const short *k, int bytes)
{
	int i = 0;
#ifdef __ARM_NEON
	int16x4_t w[T];
	for (int t = 0; t < T; t++) w[t] = vdup_n_s16(k[t]);
	for (; i + 16 <= bytes; i += 16)
	{
		int32x4_t v[4];
		for (int t = 0; t < T; t++)
		{
			const uint8x16_t p = vld1q_u8(s[t] + i);
			const int16x8_t lo = vreinterpretq_s16_u16(vmovl_u8(vget_low_u8(p))), hi = vreinterpretq_s16_u16(vmovl_u8(vget_high_u8(p)));
			const int16x4_t part[4] = { vget_low_s16(lo), vget_high_s16(lo), vget_low_s16(hi), vget_high_s16(hi) };
			for (int n = 0; n < 4; n++) v[n] = t ? vmlal_s16(v[n], part[n], w[t]) : vmull_s16(part[n], w[t]);
		}
		const uint16x8_t a = vcombine_u16(vqshrun_n_s32(v[0], 8), vqshrun_n_s32(v[1], 8)), b = vcombine_u16(vqshrun_n_s32(v[2], 8), vqshrun_n_s32(v[3], 8));
		vst1q_u8(o + i, vcombine_u8(vqmovn_u16(a), vqmovn_u16(b)));
	}
#endif
	for (; i < bytes; i++)
	{
		int v = 0;
		for (int t = 0; t < T; t++) v += k[t] * s[t][i];
		o[i] = clamp(v >> 8);
	}
}

// The same with other weights for bright pixels. n: the line that tells how bright
template<int T> static void mix(uint8_t *__restrict o, const uint8_t *const *s, const uint8_t *n, const short *k, const short *e, int bytes)
{
	int x = 0;
#ifdef __ARM_NEON
	for (; x + 32 <= bytes; x += 32)
	{
		const uint8x8x4_t q = vld4_u8(n + x);
		const int16x8_t l = vreinterpretq_s16_u16(vmovl_u8(vmax_u8(vmax_u8(q.val[0], q.val[1]), q.val[2])));
		int32x4_t lo[3], hi[3];
		for (int t = 0; t < T; t++)
		{
			const int16x4_t by = vdup_n_s16(e[t] - k[t]);
			const int16x8_t f = vaddq_s16(vdupq_n_s16(k[t]), vcombine_s16(vshrn_n_s32(vmull_s16(vget_low_s16(l), by), 8), vshrn_n_s32(vmull_s16(vget_high_s16(l), by), 8)));
			const uint8x8x4_t p = vld4_u8(s[t] + x);
			for (int c = 0; c < 3; c++)
			{
				const int16x8_t v = vreinterpretq_s16_u16(vmovl_u8(p.val[c]));
				lo[c] = t ? vmlal_s16(lo[c], vget_low_s16(v), vget_low_s16(f)) : vmull_s16(vget_low_s16(v), vget_low_s16(f));
				hi[c] = t ? vmlal_s16(hi[c], vget_high_s16(v), vget_high_s16(f)) : vmull_s16(vget_high_s16(v), vget_high_s16(f));
			}
		}
		uint8x8x4_t r;
		for (int c = 0; c < 3; c++) r.val[c] = vqmovn_u16(vcombine_u16(vqshrun_n_s32(lo[c], 8), vqshrun_n_s32(hi[c], 8)));
		r.val[3] = vdup_n_u8(255);
		vst4_u8(o + x, r);
	}
#endif
	for (; x < bytes; x += 4)
	{
		const int l = std::max(n[x], std::max(n[x + 1], n[x + 2]));
		for (int i = x; i < x + 3; i++)
		{
			int v = 0;
			for (int t = 0; t < T; t++) v += (k[t] + ((e[t] - k[t]) * l >> 8)) * s[t][i];
			o[i] = clamp(v >> 8);
		}
	}
}

// e: null, or the weights for bright pixels. Lines that do not count are left out
static void mix_lines(uint8_t *o, const uint8_t *const from[4], const uint8_t *n, const short *k, const short *e, int bytes)
{
	const uint8_t *s[4];
	short a[4], b[4];
	int c = 0;
	for (int t = 0; t < 4; t++) if (k[t] || (e && e[t])) { s[c] = from[t]; a[c] = k[t]; b[c] = e ? e[t] : 0; c++; }
	switch (c)
	{
	case 0: memset(o, 0, bytes); break;
	case 1: e ? mix<1>(o, s, n, a, b, bytes) : mix<1>(o, s, a, bytes); break;
	case 2: e ? mix<2>(o, s, n, a, b, bytes) : mix<2>(o, s, a, bytes); break;
	case 3: e ? mix<3>(o, s, n, a, b, bytes) : mix<3>(o, s, a, bytes); break;
	default: e ? mix<4>(o, s, n, a, b, bytes) : mix<4>(o, s, a, bytes); break;
	}
}

static void mask_line(uint8_t *__restrict o, const uint8_t *__restrict m, int bytes)
{
	int i = 0;
#ifdef __ARM_NEON
	for (; i + 16 <= bytes; i += 16)
	{
		const uint8x16_t a = vld1q_u8(o + i), b = vld1q_u8(m + i);
		vst1q_u8(o + i, vcombine_u8(vqshrn_n_u16(vmull_u8(vget_low_u8(a), vget_low_u8(b)), 4), vqshrn_n_u16(vmull_u8(vget_high_u8(a), vget_high_u8(b)), 4)));
	}
#endif
	for (; i < bytes; i++)
	{
		const uint16_t v = (uint16_t)(o[i] * m[i]) >> 4;
		o[i] = v > 255 ? 255 : v;
	}
}

// One pixel of the line from four beside each other
static inline void mix_pixel(uint8_t *o, const uint8_t *p, const short *c)
{
#ifdef __ARM_NEON
	const uint8x16_t q = vld1q_u8(p);
	const int16x8_t a = vreinterpretq_s16_u16(vmovl_u8(vget_low_u8(q))), b = vreinterpretq_s16_u16(vmovl_u8(vget_high_u8(q)));
	const int16x4_t f = vld1_s16(c);
	int32x4_t v = vmull_lane_s16(vget_low_s16(a), f, 0);
	v = vmlal_lane_s16(v, vget_high_s16(a), f, 1);
	v = vmlal_lane_s16(v, vget_low_s16(b), f, 2);
	v = vmlal_lane_s16(v, vget_high_s16(b), f, 3);
	const uint8x8_t r = vqmovn_u16(vcombine_u16(vqshrun_n_s32(v, 8), vdup_n_u16(0)));
	vst1_lane_u32((uint32_t*)o, vreinterpret_u32_u8(r), 0);
#else
	for (int k = 0; k < 3; k++) o[k] = clamp((c[0] * p[k] + c[1] * p[4 + k] + c[2] * p[8 + k] + c[3] * p[12 + k]) >> 8);
#endif
}

bool FeLens::draw(const FeImage &game, int w, int h, FeRect r, FeImage &dst, int dx, int dy, const std::function<bool()> &stop) const
{
	// inside of the picture and of the screen
	const auto cut = [](int &at, int &size, int &to, int from_end, int to_end)
	{
		const int skip = std::max(0, std::max(-at, -to));
		at += skip; to += skip; size -= skip;
		size = std::min(size, std::min(from_end - at, to_end - to));
	};
	cut(r.x, r.w, dx, w, dst.w);
	cut(r.y, r.h, dy, h, dst.h);
	if (!game.ok() || r.w <= 0 || r.h <= 0) return true;

	// across: one line for each line of the game that is needed
	int first, last, phase;
	place(r.y, game.h, h, first, phase);
	place(r.y + r.h - 1, game.h, h, last, phase);
	first = std::max(0, first - 1);
	last = std::min(game.h - 1, last + 2);
	std::vector<uint8_t> wide((size_t)(last - first + 1) * r.w * 4);
	struct Point { int at; const short *a, *b; bool near; };
	std::vector<Point> points(r.w);
	for (int x = 0; x < r.w; x++)
	{
		int p;
		place(r.x + x, game.w, w, p, phase);
		points[x] = { p + 1, horz.a[phase], horz.b[phase], phase < 128 }; // of the padded line, one before the pixel
	}
	std::vector<uint32_t> line(game.w + 5);
	for (int y = first; y <= last; y++)
	{
		if (stop && !(y & 31) && stop()) return false;
		const uint32_t *s = &game.px[(size_t)y * game.w];
		memcpy(&line[2], s, game.w * 4);
		line[0] = line[1] = s[0];
		line[game.w + 2] = line[game.w + 3] = line[game.w + 4] = s[game.w - 1];
		uint8_t *o = &wide[(size_t)(y - first) * r.w * 4];
		for (int x = 0; x < r.w; x++, o += 4)
		{
			const uint8_t *p = (const uint8_t*)&line[points[x].at];
			const short *c = points[x].a;
			short mix[4];
			if (horz.adaptive)
			{
				const uint8_t *n = p + (points[x].near ? 4 : 8);
				const int l = std::max(n[0], std::max(n[1], n[2]));
				for (int k = 0; k < 4; k++) mix[k] = (c[k] * (256 - l) + points[x].b[k] * l) >> 8;
				c = mix;
			}
			mix_pixel(o, p, c);
		}
	}

	// the mask begins at the corner of the picture: all of its lines, made as long as the part
	const int mw = mask.on ? (mask.turned ? mask.h : mask.w) << mask.twice : 0, mh = mask.on ? (mask.turned ? mask.w : mask.h) << mask.twice : 0;
	std::vector<uint8_t> share((size_t)mh * r.w * 4);
	for (int y = 0; y < mh; y++) for (int x = 0; x < r.w; x++)
	{
		const int u = (r.x + x) % mw >> mask.twice, v = y >> mask.twice;
		const unsigned l = mask.lut[mask.turned ? u * 16 + v : v * 16 + u];
		for (int k = 0; k < 3; k++) share[((size_t)y * r.w + x) * 4 + k] = l >> (8 + k) & 1 ? 16 | (l >> 4 & 15) : l & 15; // 16 parts, blue first
	}

	// down, in strips: the lines of a strip stay in the first cache
	const int bytes = r.w * 4, STRIP = 384;
	for (int x = 0; x < r.w; x += STRIP)
	{
		const int n = std::min(STRIP, r.w - x), left = x * 4;
		for (int y = 0; y < r.h; y++)
		{
			if (stop && !(y & 127) && stop()) return false;
			int p;
			place(r.y + y, game.h, h, p, phase);
			const auto row = [&](int i) { return &wide[(size_t)(std::max(0, std::min(game.h - 1, i)) - first) * bytes + left]; };
			const uint8_t *const from[4] = { row(p - 1), row(p), row(p + 1), row(p + 2) };
			uint32_t *px = &dst.px[(size_t)(dy + y) * dst.w + dx + x];
			mix_lines((uint8_t*)px, from, from[phase < 128 ? 1 : 2], vert.a[phase], vert.adaptive ? vert.b[phase] : nullptr, n * 4);
			if (mh) mask_line((uint8_t*)px, &share[(size_t)((r.y + y) % mh) * bytes + left], n * 4);
			for (int i = 0; i < n; i++) px[i] |= 0xFF000000;
		}
	}
	return true;
}

void FeLens::columns(int game_w, int w, std::vector<FeColumn> &o) const
{
	o.resize(w);
	const int mw = mask.on ? (mask.turned ? mask.h : mask.w) << mask.twice : 1, mh = mask.on ? mask.turned ? mask.w : mask.h : 1;
	for (int x = 0; x < w; x++)
	{
		FeColumn &c = o[x];
		int p, phase;
		place(x, game_w, w, p, phase);
		memset(&c, 0, sizeof(c));
		c.at = std::max(-1, std::min(game_w - 1, p));
		int part[4], most = 0;
		for (int k = 0; k < 4; k++)
		{
			part[k] = (horz.adaptive ? (horz.a[phase][k] + horz.b[phase][k]) / 2 : horz.a[phase][k]) / 2; // the bright ones count as much
			if (part[k] > part[most]) most = k;
		}
		for (int k = 0; k < 4; k++) if (k != most && abs(part[k]) <= (k == 0 || k == 3 ? 5 : 2)) { part[most] += part[k]; part[k] = 0; } // nobody sees it, and it takes time
		for (int sign = 0; sign < 2; sign++)
		{
			for (int k = 0; k < 4; k++)
			{
				int v = part[k] * (sign ? -1 : 1);
				if (v <= 0 && !(sign == 0 && k == 3 && !c.all)) continue;
				c.t[c.all].at = k - 1;
				c.t[c.all++].k = std::max(0, std::min(255, v));
			}
			if (!sign) c.more = c.all;
		}
		for (int k = 0; k < 3; k++)
		{
			int sum = 0;
			for (int y = 0; y < mh; y++)
			{
				const int u = x % mw >> mask.twice;
				const unsigned l = mask.lut[mask.turned ? u * 16 + y : y * 16 + u];
				sum += !mask.on ? 16 : l >> (8 + k) & 1 ? 16 | (l >> 4 & 15) : l & 15;
			}
			c.mask[k] = sum * 4 / mh;
		}
	}
}

void fe_lens_gamma(const FeImage &game, const std::vector<uint8_t> &was, const std::vector<uint8_t> &is, FeImage &out)
{
	out = game;
	if (was == is || !game.ok()) return;
	uint8_t map[256][3];
	for (int k = 0; k < 3; k++) for (int v = 0; v < 256; v++)
	{
		int best = 0; // what the core had made, before the old curve
		for (int i = 0; i < 256; i++) if (abs(was[i * 3 + k] - v) < abs(was[best * 3 + k] - v)) best = i;
		map[v][k] = is[best * 3 + k];
	}
	for (uint32_t &p : out.px) p = 0xFF000000 | map[p >> 16 & 255][0] << 16 | map[p >> 8 & 255][1] << 8 | map[p & 255][2];
}
