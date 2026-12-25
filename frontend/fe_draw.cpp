#include "fe_draw.h"
#include "fe_lines.h"
#include <math.h>
#include <string.h>
#include <algorithm>
#include <vector>

static const float PEN = .07f; // how thick a line is, as part of the sign
static const float FULL = 2 / 24.f; // and what it comes to at 1080 lines, where it has two pixels

// Always whole pixels: a line of one and a half is what looks blurred. Of the two whole numbers the one that changes it less
static float thick(int size)
{
	const float t = PEN * size, less = std::max(1.f, floorf(t));
	return t * t > less * (less + 1) ? less + 1 : less;
}
enum { FINE = 4 }; // looked at in 4 x 4 points of each pixel

// Moves the straight lines of a drawing to whole pixels, and what is between them in proportion
struct Rule
{
	std::vector<std::pair<float, float>> at; // from, to
	float scale;
	int n;

	bool thin; // lines of one pixel: half a one beside them is seen at once, so that everything has to begin and end with a whole one

	Rule(int size, bool thin) : scale((float)size / FE_FIELD), n(size), thin(thin) {}
	void line(float c, float pen) // the middle of a line, or an edge if pen is 0
	{
		const float x = c * scale;
		if (thin) for (auto &a : at) if (fabsf(a.first - c) * scale < .6f) return; // what is there has its place already
		const bool far = x > n / 2.f; // both halves alike
		const float m = far ? n - x : x, to = floorf(m - pen / 2.f + .5f) + pen / 2.f;
		at.push_back({ c, far ? n - to : to });
	}
	void ready()
	{
		std::sort(at.begin(), at.end());
		size_t k = 0;
		for (auto &a : at) if (!k || (a.first - at[k - 1].first) * scale > .6f) at[k++] = a; // too close to the one before
		at.resize(k);
		for (size_t i = 1; i < k; i++) at[i].second = std::max(at[i].second, at[i - 1].second);
	}
	float operator()(float c) const
	{
		if (at.empty()) return c * scale;
		if (c <= at[0].first) return at[0].second + (c - at[0].first) * scale;
		for (size_t i = 1; i < at.size(); i++) if (c <= at[i].first)
			return at[i - 1].second + (c - at[i - 1].first) * (at[i].second - at[i - 1].second) / (at[i].first - at[i - 1].first);
		return at.back().second + (c - at.back().first) * scale;
	}
};

float fe_draw_sign(int id, int w, int h, uint8_t *out)
{
	const float px = thick(w), py = thick(h);
	const bool thin = px == 1;
	const float wide = thin ? std::max(1.f, FULL * w) : 1; // what slants or bends is as thick as it should be, or it gets gaps
	Rule x(w, thin), y(h, thin);
	const auto area = [](int kind) { return kind == FE_AREA || kind == FE_CUT_AREA; };
	const auto pen = [](int kind, float p) { return kind == FE_THICK ? p + 1 : p; }; // still whole pixels
	const auto each = [&](bool areas, auto what) { for (int s = fe_shape_of[id]; s < fe_shape_of[id + 1]; s++) { const auto &f = fe_shapes[s]; if (area(f.kind) == areas) what(f, fe_points + f.from, areas ? 0.f : pen(f.kind, px), areas ? 0.f : pen(f.kind, py)); } };
	const auto straight = [&](const auto &f, const auto *p, float pen_x, float pen_y) // and where a curve turns
	{
		for (int i = 0; i < f.count - !f.closed; i++)
		{
			const auto &a = p[i], &b = p[(i + 1) % f.count];
			if (a[0] == b[0] && abs(a[1] - b[1]) > 150) x.line(a[0], pen_x);
			if (a[1] == b[1] && abs(a[0] - b[0]) > 150) y.line(a[1], pen_y);
		}
	};
	const auto ends = [&](const auto &f, const auto *p, float pen_x, float pen_y)
	{
		if (thin ? f.count < (area(f.kind) ? 7 : 3) : area(f.kind) || !f.closed) return;
		for (int k = 0; k < 2; k++)
		{
			int lo = p[0][k], hi = lo;
			for (int i = 1; i < f.count; i++) lo = std::min<int>(lo, p[i][k]), hi = std::max<int>(hi, p[i][k]);
			(k ? y : x).line(lo, k ? pen_y : pen_x); (k ? y : x).line(hi, k ? pen_y : pen_x);
		}
	};
	// The first one gets its place: straight lines before curves, and what is filled goes with the outline it touches
	each(false, straight); each(false, ends); each(true, straight); each(true, ends);
	x.ready(); y.ready();

	std::vector<uint16_t> in((size_t)w * h); // a bit for each of the points
	bool away = false;
	const auto set = [&](int i, int j) { uint16_t &to = in[(size_t)(j / FINE) * w + i / FINE]; const int bit = 1 << (j % FINE * FINE + i % FINE); if (away) to &= ~bit; else to |= bit; };
	std::vector<std::pair<float, float>> q;
	std::vector<float> cut;
	for (int s = fe_shape_of[id]; s < fe_shape_of[id + 1]; s++)
	{
		const auto &f = fe_shapes[s];
		away = f.kind == FE_CUT_LINE || f.kind == FE_CUT_AREA;
		q.clear();
		for (int i = 0; i < f.count; i++) q.push_back({ x(fe_points[f.from + i][0]) * FINE, y(fe_points[f.from + i][1]) * FINE });
		if (f.closed) q.push_back(q[0]);
		if (area(f.kind) || f.kind == FE_SOLID) for (int j = 0; j < h * FINE; j++)
		{
			const float v = j + .5f;
			cut.clear();
			for (size_t i = 1; i < q.size(); i++) if ((q[i - 1].second <= v) != (q[i].second <= v)) cut.push_back(q[i - 1].first + (v - q[i - 1].second) * (q[i].first - q[i - 1].first) / (q[i].second - q[i - 1].second));
			std::sort(cut.begin(), cut.end());
			for (size_t c = 1; c < cut.size(); c += 2) for (int i = std::max(0, (int)ceilf(cut[c - 1] - .5f)); i < w * FINE && i + .5f < cut[c]; i++) set(i, j);
		}
		if (!area(f.kind)) for (size_t i = 1; i < q.size(); i++)
		{
			// everything as near as half a line, measured in lines: they are not the same number of pixels across and down
			const float more = f.kind == FE_LINE || f.kind == FE_CUT_LINE ? wide : 1, rx = pen(f.kind, px) * more * FINE / 2.f, ry = pen(f.kind, py) * more * FINE / 2.f, ax = q[i - 1].first, ay = q[i - 1].second, dx = (q[i].first - ax) / rx, dy = (q[i].second - ay) / ry, d2 = dx * dx + dy * dy;
			const int i0 = std::max(0, (int)(std::min(ax, q[i].first) - rx)), i1 = std::min(w * FINE - 1, (int)(std::max(ax, q[i].first) + rx));
			const int j0 = std::max(0, (int)(std::min(ay, q[i].second) - ry)), j1 = std::min(h * FINE - 1, (int)(std::max(ay, q[i].second) + ry));
			for (int j = j0; j <= j1; j++) for (int k = i0; k <= i1; k++)
			{
				const float u = (k + .5f - ax) / rx, v = (j + .5f - ay) / ry, t = d2 > 0 ? std::max(0.f, std::min(1.f, (u * dx + v * dy) / d2)) : 0, a = u - t * dx, b = v - t * dy;
				if (a * a + b * b <= 1.f) set(k, j);
			}
		}
	}
	// Edges are steep: a pixel that is mostly covered is full and one that hardly is stays empty, or slanting lines get grey spots
	for (int i = 0; i < w * h; i++) out[i] = std::max(0, std::min(255, (__builtin_popcount(in[i]) * 255 / (FINE * FINE) - 64) * 2));
	return px;
}
