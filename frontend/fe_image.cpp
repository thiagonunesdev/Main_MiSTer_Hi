#include "fe_image.h"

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

void fe_scale(const FeImage &src, FeImage &dst, int w, int h)
{
	if (!src.ok() || w <= 0 || h <= 0) { dst = FeImage(); return; }
	std::vector<int> fx, fy; std::vector<std::vector<int>> wx, wy;
	scale_axis(src.w, w, fx, wx);
	scale_axis(src.h, h, fy, wy);

	FeImage tmp; tmp.resize(w, src.h);
	for (int y = 0; y < src.h; y++)
	{
		const uint32_t *s = &src.px[(size_t)y * src.w];
		uint32_t *d = &tmp.px[(size_t)y * w];
		for (int x = 0; x < w; x++)
		{
			uint32_t a = 0, r = 0, g = 0, b = 0;
			const uint32_t *p = s + fx[x];
			for (int k : wx[x]) { uint32_t c = *p++; a += (c >> 24) * k; r += ((c >> 16) & 255) * k; g += ((c >> 8) & 255) * k; b += (c & 255) * k; }
			d[x] = ((a >> 8) << 24) | ((r >> 8) << 16) | ((g >> 8) << 8) | (b >> 8);
		}
	}
	FeImage out; out.resize(w, h);
	std::vector<uint32_t> acc((size_t)w * 4);
	for (int y = 0; y < h; y++)
	{
		std::fill(acc.begin(), acc.end(), 0);
		for (size_t k = 0; k < wy[y].size(); k++)
		{
			const uint32_t *s = &tmp.px[(size_t)(fy[y] + k) * w];
			uint32_t m = wy[y][k];
			for (int x = 0; x < w; x++) { uint32_t c = s[x], *o = &acc[x * 4]; o[0] += (c >> 24) * m; o[1] += ((c >> 16) & 255) * m; o[2] += ((c >> 8) & 255) * m; o[3] += (c & 255) * m; }
		}
		uint32_t *d = &out.px[(size_t)y * w];
		for (int x = 0; x < w; x++) d[x] = ((acc[x * 4] >> 8) << 24) | ((acc[x * 4 + 1] >> 8) << 16) | ((acc[x * 4 + 2] >> 8) << 8) | (acc[x * 4 + 3] >> 8);
	}
	dst = std::move(out);
}

bool fe_load_image(const char *path, FeImage &out)
{
	int w, h, n;
	if (!stbi_info(path, &w, &h, &n) || w <= 0 || h <= 0 || (int64_t)w * h > 12000000) return false;
	unsigned char *d = stbi_load(path, &w, &h, &n, 4);
	if (!d) return false;
	out.resize(w, h);
	for (size_t i = 0; i < out.px.size(); i++)
	{
		const unsigned char *p = d + i * 4;
		const uint32_t a = p[3];
		out.px[i] = (a << 24) | ((p[0] * a / 255) << 16) | ((p[1] * a / 255) << 8) | (p[2] * a / 255);
	}
	stbi_image_free(d);
	return true;
}

void fe_trim(FeImage &m)
{
	int x0 = m.w, y0 = m.h, x1 = -1, y1 = -1;
	for (int y = 0; y < m.h; y++) for (int x = 0; x < m.w; x++) if (m.px[(size_t)y * m.w + x] >> 24 > 8)
	{
		x0 = std::min(x0, x); x1 = std::max(x1, x);
		y0 = std::min(y0, y); y1 = std::max(y1, y);
	}
	if (x1 < 0) return;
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
