// Writes ../fe_signs.h: the cat of the MiSTer project as a mask, 16 levels, two pixels per byte.
//   make_signs cat.png > ../fe_signs.h
// cat.png: black on light. The signs of the menu are not here, see make_lines.js
#include <stdio.h>
#include <string>
#include <vector>
#include "fe_image.h"

static void mask(const FeImage &p, double x0, double y0, double size, int n, const char *name)
{
	printf("\t{ // %s\n", name);
	for (int j = 0; j < n; j++)
	{
		printf("\t\t");
		int byte = 0;
		for (int i = 0; i < n; i++)
		{
			double sum = 0; int c = 0;
			for (int v = 0; v < 8; v++) for (int u = 0; u < 8; u++, c++)
			{
				const int x = (int)(x0 + (i + (u + .5) / 8) * size / n), y = (int)(y0 + (j + (v + .5) / 8) * size / n);
				if (x < 0 || y < 0 || x >= p.w || y >= p.h) continue;
				const double l = p.px[(size_t)y * p.w + x] >> 8 & 255;
				sum += l >= 205 ? 0 : (205 - l) / 205;
			}
			const int k = (int)(sum / c * 15 + .5);
			byte = byte << 4 | k;
			if (i & 1) { printf("%d,", byte & 255); byte = 0; }
		}
		printf("\n");
	}
	printf("\t},\n");
}

int main(int, char **v)
{
	FeImage cat;
	if (!fe_load_image(v[1], cat)) return 1;
	printf("// Made by tools/make_signs.cpp. The cat is the mascot of the MiSTer project.\n#ifndef FE_SIGNS_H\n#define FE_SIGNS_H\n\nenum { FE_CAT = 128 };\n\nstatic const unsigned char fe_cat[][FE_CAT * FE_CAT / 2] =\n{\n");
	mask(cat, 0, 5, 573, 128, "CAT");
	printf("};\n\n#endif\n");
}
