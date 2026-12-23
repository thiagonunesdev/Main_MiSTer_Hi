// The running game behind a menu. The chip shows either the game or a page of ours, so the frames
// that the scaler keeps in memory are drawn into the page, under the menu. The page has as many
// lines as the game: the scaler enlarges it with the same filter, scanlines included. What it does
// across is in the page already, and so are the columns of the shadow mask, which is off meanwhile.
#ifndef FE_LIVE_H
#define FE_LIVE_H

#include <stdint.h>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>
#include "fe_image.h"
#include "fe_lens.h"

#define FE_LIVE_LINES 512 // the most that fit into a page

bool fe_live_ready(const FeCoreFb &f); // the scaler has frames in memory that can be shown this way
bool fe_live_size(int &w, int &h);     // of the game on the screen. Only while no page is shown
int  fe_live_count();                  // changes with every frame

class FeLive
{
public:
	// The same menu over black and over white, one pixel per dot of the OSD: the difference tells how
	// much of the game is seen
	void menu(const FeImage &black, const FeImage &white);
	// How the core turns the frames, found by comparison with its own picture
	void turned(const FeImage &core);
	void straight() { turn = 0; sure = true; }
	bool known() const { return sure; }
	// Takes the newest frame. w: width of the game in a page that is W pixels wide.
	// The number of lines, or 0: there is none
	int  take(const FeLens &lens, unsigned lens_id, int W, int w);
	void draw(uint8_t *page, int stride);
	void forget();                         // gives the memory back
	bool alone = false;                    // without the other core
	~FeLive();
	void slow_draw(uint8_t *page, int stride) { plain = true; draw(page, stride); plain = false; } // the same without NEON, for tests

private:
	enum { SWAP = 1, FLIP_X = 2, FLIP_Y = 4 };
	int turn = 0;
	bool sure = true, plain = false;
	int raw_w = 0, raw_h = 0, raw_pitch = 0;              // of the frame
	int wide = 0, lines = 0, across = 0, page_w = 0; // of the game when it is upright, on the page, and of that
	std::vector<uint8_t> raw;
	std::vector<FeColumn> columns;
	struct Run { short to, from, n; };
	struct Tap { std::vector<Run> runs; std::vector<uint8_t> add, take; bool adds, takes; } taps[4];
	bool pair = false, half = false;
	int fine = 0;                          // of the pixels of the game, made one by one
	std::vector<uint8_t> masks_of_half[3];
	bool copies = false;                   // every pixel comes from one alone
	struct Mixed { short to, at; uint8_t more, all; int8_t from[4]; uint8_t k[4]; };
	std::vector<Mixed> few;                // the others
	struct Line { uint32_t p[2080]; operator uint32_t*() { return p; } };
	struct Hand { std::vector<uint8_t> cols, strip; std::vector<Line> wide_line; } hands[2]; // one for each thread
	std::thread helper;
	std::mutex lock;
	std::condition_variable call;
	bool called = false, busy = false, quit = false;
	std::atomic<int> next{0}, done{0};
	uint8_t *goal = nullptr;
	int goal_stride = 0, goal_x0 = 0, goal_x1 = 0;
	std::vector<uint8_t> masks[3];
	int made_from = 0, made_to = 0;
	unsigned made_lens = 0;
	FeImage black, white;                  // the menu as it came
	int menu_x = 0, menu_y = 0, menu_w = 0, menu_h = 0; // and on the page
	std::vector<uint8_t> layer, clear;     // of it: 0 hides the game, 255 shows it
	bool menu_new = false;
	int menu_page_w = 0, menu_lines = 0;
	struct Page { uint8_t *at = nullptr; int w = 0, lines = 0, x0 = 0, x1 = 0, menu_x = 0, menu_y = 0, menu_w = 0, menu_h = 0; } pages[2]; // what they hold

	bool read();
	void upright(int t, std::vector<uint32_t> &to, int &w, int &h) const;
	void place_menu();
	void work(Hand &hand);
	void help();
	void gather(Hand &hand, int y);
	void plan();
	void filter(Hand &hand, int l, uint8_t *out);
	void overlay(Hand &hand, int y);
};

#endif
