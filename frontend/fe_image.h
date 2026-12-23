// Images for the frontend: ARGB32, no MiSTer dependencies.
#ifndef FE_IMAGE_H
#define FE_IMAGE_H

#include <stdint.h>
#include <vector>

struct FeImage
{
	int w = 0, h = 0;
	std::vector<uint32_t> px; // 0xAARRGGBB
	bool ok() const { return w > 0 && h > 0; }
	void resize(int nw, int nh) { w = nw; h = nh; px.resize((size_t)nw * nh); }
};

// PNG or JPEG. With a size: a JPEG at least twice as large may come at half of its own, which is quicker
bool fe_load_image(const char *path, FeImage &out, int w = 0, int h = 0);
void fe_trim(FeImage &m); // cuts off transparent borders
void fe_cut_white(FeImage &m); // makes a white background transparent, from the borders inwards
void fe_scale(const FeImage &src, FeImage &dst, int w, int h);
void fe_behind(const uint32_t *s, uint32_t *d, int n, uint32_t k, uint32_t add);
void fe_to_565(const uint32_t *s, uint16_t *d, int n, int y, int x = 0); // the pixels of the screen from x, y on: dithered

#endif
