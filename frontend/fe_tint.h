#ifndef FE_TINT_H
#define FE_TINT_H

#include <stddef.h>
#include <stdint.h>

// The colour of the menu that the chip draws during a game.
//
// Every core has the same small circuit for the menu, and in it the colour is three constant bits. They are
// changed in memory while the core is loaded: the file on the card is never written. Where they are differs
// in each build of each core, so they are looked for by following the wires back from the HDMI pins, with no
// list of cores anywhere. A core in which they are not found, or not beyond doubt, is loaded as it is.

// The core that is about to be loaded. bits: 4 red, 2 green, 1 blue, -1 for the colour the core has. Gives back
// a new buffer (free it) and its size in *size, or 0 to load the original. The first time takes half a second
void *fe_tint_core(const char *path, const void *core, size_t *size, int bits);

// The parts, for the tests on a PC
struct fe_tint_spot { uint16_t x, y; uint8_t bit, inv; };
struct fe_tint_found { int count, places; uint16_t crc[96]; fe_tint_spot spot[512]; char why[160]; };
int fe_tint_find(const void *table, size_t table_size, const void *core, size_t size, fe_tint_found *out);
void *fe_tint_paint(const void *core, size_t *size, const fe_tint_found *f, int bits);

#endif
