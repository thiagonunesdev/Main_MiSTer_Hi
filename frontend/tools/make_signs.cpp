// Writes ../fe_signs.h: the drawings of the menu as masks, 16 levels, two pixels per byte.
//   make_signs cat.png signs.png > ../fe_signs.h
// cat.png: the cat of the MiSTer project, black on light. signs.png: signs.html in a browser window
// of 2560x220, for example  msedge --headless --window-size=2560,220 --screenshot=signs.png signs.html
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
	static const char *names[] = { "CONTINUE", "SEARCH", "FILTER", "RANDOM", "LISTS", "RECENT", "SHOTS", "SCRIPTS", "SETTINGS", "ARCADE", "COMPUTER", "CONSOLE", "FAVORITES", "FOLDER", "UTILITY", "DOCS", "RESTART", "SOUND", "LOOK", "TOP" };
	const int n = sizeof(names) / sizeof(*names);
	FeImage cat, signs;
	if (!fe_load_image(v[1], cat) || !fe_load_image(v[2], signs)) return 1;
	printf("// Made by tools/make_signs.cpp. The cat is the mascot of the MiSTer project.\n#ifndef FE_SIGNS_H\n#define FE_SIGNS_H\n\nenum { ");
	for (auto *s : names) printf("SIGN_%s, ", s);
	printf("SIGN_CAT };\nenum { FE_SIGN = 64, FE_CAT = 128 };\n\nstatic const unsigned char fe_signs[][FE_SIGN * FE_SIGN / 2] =\n{\n");
	for (int i = 0; i < n; i++) mask(signs, i * 128, 0, 128, 64, names[i]);
	printf("};\n\nstatic const unsigned char fe_cat[][FE_CAT * FE_CAT / 2] =\n{\n");
	mask(cat, 0, 5, 573, 128, "CAT");
	printf("};\n\n#endif\n");
}
