// Shows what the filters, gamma curves and shadow masks of the FPGA do to the running game, on
// a photo of it: the same arithmetic as sys/ascal.vhd and sys/shadowmask.sv.
#ifndef FE_LENS_H
#define FE_LENS_H

#include <functional>
#include <vector>
#include "fe_state.h"

// What the core is set to. Plain data, from video_lens_setup()
struct FeLensSetup
{
	int  filter;       // the scaler uses the files below, or else the nearest pixel
	int  version;      // of the scaler, as the core reports it: 4 has all 256 steps, below it 64 or 16
	int  mask_mode;    // 1 normal, 2 double size, 3 rotated, 4 both; 0 no mask
	int  gamma_on;
	char horz[1200], vert[1200], mask[1200], gamma[1200]; // full paths
};

// A picture the core makes in memory by itself
struct FeCoreFb { uint32_t base; int w, h, stride, format; }; // format as in sys/ascal.vhd. No width: there is none

// How a pixel of a line of the screen is made: up to four beside pixel at, the first ones
// are added and the others taken away, in 128 parts; then the mask, in 64 parts. Blue first
struct FeColumn
{
	int at, more, all;
	struct { int at; uint8_t k; } t[4];
	uint8_t mask[3];
};

class FeLens
{
public:
	void load(const FeLensSetup &s, int out_h);
	// Draws the part r of the game, which covers w x h pixels of the screen, at dx, dy of dst.
	// stop is asked now and then; true: leave the rest. Returns false when it was
	bool draw(const FeImage &game, int w, int h, FeRect r, FeImage &dst, int dx, int dy, const std::function<bool()> &stop) const;
	void columns(int game_w, int w, std::vector<FeColumn> &o) const; // the mean of the lines of the mask
	const std::vector<uint8_t> &curve() const { return gamma; } // 256 x red, green, blue

private:
	struct Filter { bool adaptive; short a[256][4], b[256][4]; }; // for dark and for bright pixels
	Filter horz, vert;
	struct { int w, h, twice, turned; unsigned short lut[256]; bool on; } mask;
	std::vector<uint8_t> gamma;
	static void read_filter(const char *file, int version, Filter &f);
	void read_mask(const char *file, int out_h, int mode);
};

// The game as it is with another curve than the one it was taken with
void fe_lens_gamma(const FeImage &game, const std::vector<uint8_t> &was, const std::vector<uint8_t> &is, FeImage &out);

#endif
