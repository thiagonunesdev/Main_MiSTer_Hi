#include "fe_image.h"
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif

#include <algorithm>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wunused-function"
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#ifdef __ARM_NEON
#define STBI_NEON
#endif
#include "third_party/stb_image.h"
#pragma GCC diagnostic pop

// Box filter when shrinking, bilinear when enlarging. Separable, so both axes are independent.
static void scale_axis(int src, int dst, std::vector<int> &first, std::vector<std::vector<int>> &wt)
{
	first.resize(dst); wt.assign(dst, {});
	float ratio = (float)src / dst;
	for (int i = 0; i < dst; i++)
	{
		std::vector<float> f;
		int lo;
		if (ratio > 1.f)
		{
			float a = i * ratio, b = std::min((float)src, a + ratio);
			lo = (int)a;
			for (int k = lo; k < src && k < b; k++) f.push_back(std::min(b, k + 1.f) - std::max(a, (float)k));
		}
		else
		{
			float c = std::max(0.f, (i + 0.5f) * ratio - 0.5f);
			lo = std::min((int)c, src - 1);
			float t = c - lo;
			f.push_back(1.f - t);
			if (lo + 1 < src) f.push_back(t);
		}
		float sum = 0; for (float v : f) sum += v;
		int left = 256;
		for (size_t k = 0; k < f.size(); k++)
		{
			int v = (k + 1 == f.size()) ? left : std::min(left, (int)(f[k] / sum * 256 + 0.5f));
			left -= v;
			wt[i].push_back(v);
		}
		first[i] = lo;
	}
}

// The weights of a point add up to 256, so a sum of bytes always fits in 16 bits: two channels
// go into one word, and the compiler can take eight at a time
void fe_scale(const FeImage &src, FeImage &dst, int w, int h)
{
	if (!src.ok() || w <= 0 || h <= 0) { dst = FeImage(); return; }
	std::vector<int> fx, fy; std::vector<std::vector<int>> wx, wy;
	scale_axis(src.w, w, fx, wx);
	scale_axis(src.h, h, fy, wy);
	std::vector<int> flat; // the weights of the row, one after the other
	for (auto &v : wx) flat.insert(flat.end(), v.begin(), v.end());

	FeImage tmp; tmp.resize(w, src.h);
	for (int y = 0; y < src.h; y++)
	{
		const uint32_t *s = &src.px[(size_t)y * src.w];
		uint32_t *d = &tmp.px[(size_t)y * w];
		const int *k = flat.data();
		for (int x = 0; x < w; x++)
		{
			uint32_t ag = 0, rb = 0;
			const uint32_t *p = s + fx[x];
			for (size_t n = wx[x].size(); n; n--) { const uint32_t c = *p++, m = *k++; ag += ((c >> 8) & 0xFF00FF) * m; rb += (c & 0xFF00FF) * m; }
			d[x] = (ag & 0xFF00FF00) | ((rb >> 8) & 0xFF00FF);
		}
	}
	FeImage out; out.resize(w, h);
	const size_t bytes = (size_t)w * 4;
	std::vector<uint16_t> acc(bytes);
	for (int y = 0; y < h; y++)
	{
		std::fill(acc.begin(), acc.end(), 0);
		uint16_t *__restrict o = acc.data();
		for (size_t k = 0; k < wy[y].size(); k++)
		{
			const uint8_t *__restrict s = (const uint8_t*)&tmp.px[(size_t)(fy[y] + k) * w];
			const uint16_t m = wy[y][k];
			for (size_t i = 0; i < bytes; i++) o[i] += s[i] * m;
		}
		uint8_t *__restrict d = (uint8_t*)&out.px[(size_t)y * w];
		for (size_t i = 0; i < bytes; i++) d[i] = o[i] >> 8;
	}
	dst = std::move(out);
}

#if defined(__arm__) && defined(__linux__)
// Pictures by the libraries of the system: about a third faster, the same pixels. The program is linked with libpng
// already, by Imlib2, but its header is not here. Whatever goes wrong: stb_image decides
#include <dlfcn.h>
#include <setjmp.h>
#include <string.h>

extern "C"
{
	typedef void *png_any;
	png_any png_create_read_struct(const char *ver, png_any err, void (*bad)(png_any, const char*), void (*warn)(png_any, const char*));
	png_any png_create_info_struct(png_any);
	png_any png_get_error_ptr(png_any);
	void png_init_io(png_any, FILE*);
	void png_read_info(png_any, png_any);
	void png_set_expand(png_any);
	void png_set_strip_16(png_any);
	void png_set_gray_to_rgb(png_any);
	void png_set_bgr(png_any);
	void png_set_filler(png_any, uint32_t, int);
	int  png_set_interlace_handling(png_any);
	void png_read_update_info(png_any, png_any);
	void png_read_image(png_any, uint8_t**);
	uint32_t png_get_image_width(png_any, png_any);
	uint32_t png_get_image_height(png_any, png_any);
	size_t png_get_rowbytes(png_any, png_any);
	void png_destroy_read_struct(png_any*, png_any*, png_any*);
}

static void png_bad(png_any p, const char*) { longjmp(*(jmp_buf*)png_get_error_ptr(p), 1); }
static void png_quiet(png_any, const char*) {}

static bool load_png(FILE *f, FeImage &out)
{
	jmp_buf jump;
	std::vector<uint8_t*> rows; // nothing with a destructor may be made after setjmp
	png_any p = png_create_read_struct("1.6.37", &jump, png_bad, png_quiet), i = nullptr;
	if (!p) return false;
	volatile png_any info = nullptr;
	if (setjmp(jump)) { i = info; png_destroy_read_struct(&p, i ? &i : nullptr, nullptr); return false; }
	info = png_create_info_struct(p);
	if (!info) png_bad(p, "");
	png_init_io(p, f);
	png_read_info(p, info);
	const uint32_t w = png_get_image_width(p, info), h = png_get_image_height(p, info);
	if (!w || !h || (uint64_t)w * h > 12000000) png_bad(p, "");
	png_set_expand(p); png_set_strip_16(p); png_set_gray_to_rgb(p); png_set_bgr(p); png_set_filler(p, 255, 1);
	png_set_interlace_handling(p);
	png_read_update_info(p, info);
	if (png_get_rowbytes(p, info) != (size_t)w * 4) png_bad(p, "");
	out.resize(w, h);
	rows.resize(h);
	for (uint32_t y = 0; y < h; y++) rows[y] = (uint8_t*)&out.px[(size_t)y * w];
	png_read_image(p, rows.data());
	i = info;
	png_destroy_read_struct(&p, &i, nullptr);
	for (auto &c : out.px)
	{
		const uint32_t a = c >> 24;
		if (a != 255) c = !a ? 0 : a << 24 | ((c >> 16 & 255) * a / 255) << 16 | ((c >> 8 & 255) * a / 255) << 8 | (c & 255) * a / 255;
	}
	return true;
}

static bool load_jpeg(FILE *f, FeImage &out, int want_w, int want_h)
{
	typedef void *(*Start)();
	typedef int (*Head)(void*, const uint8_t*, unsigned long, int*, int*, int*, int*);
	typedef int (*Read)(void*, const uint8_t*, unsigned long, uint8_t*, int, int, int, int, int);
	typedef int (*End)(void*);
	struct Lib
	{
		Start start = 0; Head head = 0; Read read = 0; End end = 0;
		Lib()
		{
			void *l = dlopen("libturbojpeg.so.0", RTLD_NOW);
			if (!l) return;
			start = (Start)dlsym(l, "tjInitDecompress"); head = (Head)dlsym(l, "tjDecompressHeader3"); read = (Read)dlsym(l, "tjDecompress2"); end = (End)dlsym(l, "tjDestroy");
		}
	};
	static const Lib lib;
	if (!lib.start || !lib.head || !lib.read || !lib.end) return false;
	std::vector<uint8_t> d;
	if (fseek(f, 0, SEEK_END)) return false;
	const long n = ftell(f);
	if (n <= 0 || n > 64 << 20 || fseek(f, 0, SEEK_SET)) return false;
	d.resize(n);
	if (fread(d.data(), 1, n, f) != (size_t)n) return false;
	void *t = lib.start();
	if (!t) return false;
	int w, h, sub, space;
	bool ok = !lib.head(t, d.data(), n, &w, &h, &sub, &space) && w > 0 && h > 0 && (int64_t)w * h <= 12000000 && space <= 2; // not those for printing
	if (ok)
	{
		if (want_w > 0 && want_h > 0 && w >= 2 * want_w && h >= 2 * want_h) { w = (w + 1) / 2; h = (h + 1) / 2; }
		out.resize(w, h);
		ok = !lib.read(t, d.data(), n, (uint8_t*)out.px.data(), w, w * 4, h, 8, 0); // blue, green, red, 255
	}
	lib.end(t);
	return ok;
}

static bool load_quick(const char *path, FeImage &out, int w, int h)
{
	FILE *f = fopen(path, "rb");
	if (!f) return false;
	uint8_t m[8] = {};
	const bool head = fread(m, 1, 8, f) == 8;
	rewind(f);
	const bool ok = head && (!memcmp(m, "\x89PNG", 4) ? load_png(f, out) : m[0] == 0xFF && m[1] == 0xD8 ? load_jpeg(f, out, w, h) : false);
	fclose(f);
	if (!ok) out = FeImage();
	return ok;
}
#endif

bool fe_load_image(const char *path, FeImage &out, int want_w, int want_h)
{
#if defined(__arm__) && defined(__linux__)
	if (load_quick(path, out, want_w, want_h)) return true;
#endif
	(void)want_w; (void)want_h;
	int w, h, n;
	if (!stbi_info(path, &w, &h, &n) || w <= 0 || h <= 0 || (int64_t)w * h > 12000000) return false;
	unsigned char *d = stbi_load(path, &w, &h, &n, 4);
	if (!d) return false;
	out.resize(w, h);
	for (size_t i = 0; i < out.px.size(); i++)
	{
		const unsigned char *p = d + i * 4;
		const uint32_t a = p[3];
		if (a == 255) { out.px[i] = 0xFF000000 | (p[0] << 16) | (p[1] << 8) | p[2]; continue; }
		if (!a) { out.px[i] = 0; continue; }
		out.px[i] = (a << 24) | ((p[0] * a / 255) << 16) | ((p[1] * a / 255) << 8) | (p[2] * a / 255);
	}
	stbi_image_free(d);
	return true;
}

void fe_trim(FeImage &m)
{
	// from the edges inwards: most covers have nothing to cut
	const auto line = [&](int y) { return &m.px[(size_t)y * m.w]; };
	const auto solid = [&](int y) { const uint32_t *p = line(y); for (int x = 0; x < m.w; x++) if (p[x] >> 24 > 8) return true; return false; };
	int x0 = m.w, x1 = -1, y0 = 0, y1 = m.h - 1;
	while (y0 < m.h && !solid(y0)) y0++;
	if (y0 >= m.h) return;
	while (!solid(y1)) y1--;
	for (int y = y0; y <= y1; y++)
	{
		const uint32_t *p = line(y);
		for (int x = 0; x < x0; x++) if (p[x] >> 24 > 8) x0 = x;
		for (int x = m.w - 1; x > x1; x--) if (p[x] >> 24 > 8) x1 = x;
	}
	if (!x0 && !y0 && x1 == m.w - 1 && y1 == m.h - 1) return;
	FeImage o;
	o.resize(x1 - x0 + 1, y1 - y0 + 1);
	for (int y = 0; y < o.h; y++) std::copy_n(&m.px[(size_t)(y + y0) * m.w + x0], o.w, &o.px[(size_t)y * o.w]);
	m = std::move(o);
}

void fe_cut_white(FeImage &m)
{
	const int w = m.w, h = m.h;
	const auto low = [&](int i) { const uint32_t p = m.px[i]; return (int)std::min(p >> 24, std::min(p >> 16 & 255, std::min(p >> 8 & 255, p & 255))); };
	if (w < 3 || h < 3 || low(0) < 250 || low(w - 1) < 250 || low(w * (h - 1)) < 250 || low(w * h - 1) < 250) return;
	std::vector<char> out((size_t)w * h, 0);
	std::vector<int> todo, edge;
	const auto visit = [&](int i)
	{
		if (out[i]) return;
		if (low(i) >= 250) { out[i] = 1; todo.push_back(i); }
		else { out[i] = 2; edge.push_back(i); }
	};
	for (int x = 0; x < w; x++) { visit(x); visit(w * (h - 1) + x); }
	for (int y = 0; y < h; y++) { visit(y * w); visit(y * w + w - 1); }
	while (!todo.empty())
	{
		const int i = todo.back(), x = i % w;
		todo.pop_back();
		m.px[i] = 0;
		if (x) visit(i - 1);
		if (x < w - 1) visit(i + 1);
		if (i >= w) visit(i - w);
		if (i < w * (h - 1)) visit(i + w);
	}
	for (int i : edge) // partly white: take the white out
	{
		const int a = std::min(255, (255 - low(i)) * 4), white = 255 - a;
		const uint32_t p = m.px[i];
		uint32_t o = (uint32_t)a << 24;
		for (int s = 0; s < 24; s += 8) o |= (uint32_t)std::max(0, (int)(p >> s & 255) - white) << s;
		m.px[i] = o;
	}
}

// The picture behind a menu: k of 256, and a colour added
void fe_behind(const uint32_t *__restrict s, uint32_t *__restrict d, int n, uint32_t k, uint32_t add)
{
	int i = 0;
#ifdef __ARM_NEON
	if (k < 256)
	{
		const uint8x8_t m = vdup_n_u8(k);
		const uint32x4_t a = vdupq_n_u32(add), rgb = vdupq_n_u32(0xFFFFFF);
		for (; i + 4 <= n; i += 4)
		{
			__builtin_prefetch(s + i + 32);
			const uint8x16_t p = vld1q_u8((const uint8_t*)(s + i));
			const uint8x16_t v = vcombine_u8(vshrn_n_u16(vmull_u8(vget_low_u8(p), m), 8), vshrn_n_u16(vmull_u8(vget_high_u8(p), m), 8));
			vst1q_u32(d + i, vaddq_u32(vandq_u32(vreinterpretq_u32_u8(v), rgb), a));
		}
	}
#endif
	for (; i < n; i++) { const uint32_t f = s[i]; d[i] = ((((f & 0xFF00FF) * k >> 8) & 0xFF00FF) | (((f & 0xFF00) * k >> 8) & 0xFF00)) + add; }
}

// Ordered dithering hides the steps of RGB565 in dark gradients
void fe_to_565(const uint32_t *s, uint16_t *d, int n, int y, int x)
{
	static const uint8_t bayer[4][4] = { {0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5} };
	uint8_t m[4];
	for (int k = 0; k < 4; k++) m[k] = bayer[y & 3][(x + k) & 3];
	int i = 0;
#ifdef __ARM_NEON
	uint8_t two[8], four[8];
	for (int k = 0; k < 8; k++) { two[k] = m[k & 3] / 2; four[k] = m[k & 3] / 4; }
	const uint8x8_t rb = vld1_u8(two), g = vld1_u8(four);
	for (; i + 8 <= n; i += 8)
	{
		const uint8x8x4_t p = vld4_u8((const uint8_t*)(s + i));
		uint16x8_t v = vshll_n_u8(vqadd_u8(p.val[2], rb), 8);
		v = vsriq_n_u16(v, vshll_n_u8(vqadd_u8(p.val[1], g), 8), 5);
		v = vsriq_n_u16(v, vshll_n_u8(vqadd_u8(p.val[0], rb), 8), 11);
		vst1q_u16(d + i, v);
	}
#endif
	for (; i < n; i++)
	{
		const uint32_t p = s[i], k = m[i & 3];
		const uint32_t r = std::min(255u, (p >> 16 & 255) + k / 2), g = std::min(255u, (p >> 8 & 255) + k / 4), b = std::min(255u, (p & 255) + k / 2);
		d[i] = (uint16_t)(r >> 3 << 11 | g >> 2 << 5 | b >> 3);
	}
}
