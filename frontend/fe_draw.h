#pragma once
#include <stdint.h>

// One sign of the menu on w x h pixels: 0 to 255 for each. The only place where they are drawn, for every screen.
// Its lines are equally thick on the screen across and down, in whole pixels if that is near enough: w x h pixels have to
// look like a square. Returns how many pixels wide the lines are
float fe_draw_sign(int id, int w, int h, uint8_t *out);
