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

bool fe_load_image(const char *path, FeImage &out); // PNG or JPEG
void fe_trim(FeImage &m); // cuts off transparent borders
void fe_cut_white(FeImage &m); // makes a white background transparent, from the borders inwards
void fe_scale(const FeImage &src, FeImage &dst, int w, int h);

#endif
