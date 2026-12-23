// Draws the menus in the look of the MiSTer OSD.
#ifndef FE_VIEW_H
#define FE_VIEW_H

#include <mutex>
#include "fe_state.h"

// Artwork and facts about the selected game, or the contents of the selected folder
struct FeSide
{
	std::string key;       // identifies the contents
	bool pending = false;  // the picture is still loading; the facts may be there
	const FeCover *data = nullptr;
};

// The running game as it is on screen
void fe_game_background(FeImage &bg, int w, int h, const FeImage *game, int game_w, int game_h);

// Where the list of games goes during a game, in OSD pixels. The box follows on its right
void fe_window(int out_w, int out_h, int h, int &x, int &y);

// A screen is composed in OSD pixels, compared with the previous one, and only what differs
// is drawn: the MiSTer CPU needs several video frames to repaint 1080 lines.
class FeView
{
public:
	FeImage img;               // the current frame
	std::vector<FeRect> dirty; // areas changed by the last render()

	explicit FeView(const unsigned char (*f)[8]) : font(f) {}
	// bg_id must change whenever bg does. out_w, out_h: size of the video output
	void render(const FeState &s, const FeOsdText &osd, const FeImage &bg, unsigned bg_id, int out_w, int out_h, const FeSide &side);
	// The slow part of showing artwork; any thread, before it is given to render()
	void prepare(const FeCover &c);

private:
	enum { BACK, PANEL, INK, ART, BLACK, DROP, TINT, SHADE, COLOURS, SIGNS = 64 }; // SHADE: every other line of a list; DROP: backdrop of the box; from COLOURS on: fixed colours; from SIGNS on: smooth drawings
	const unsigned char (*font)[8];
	int cols = 0, rows = 0;    // screen size in OSD pixels
	std::vector<uint8_t> now, last;
	std::string bg_key, art_key;
	std::vector<std::string> folder; // stays while the next one loads
	int top = 0;
	std::string top_path;
	float pixel = 1;           // width / height of an OSD pixel on the display
	struct { FeRect r; const FeCover *c; } art;
	int bar = INK, on = PANEL; // highlights and the letters on them
	uint32_t tint = 0;         // colour of the console
	FeImage drop;              // the box behind its contents, one pixel per OSD pixel
	std::mutex room_lock;
	struct { int w = 0, h = 0, box_h = 0; float pixel = 1, px = 1, py = 1; } room; // for artwork: OSD pixels, shape and size of these
	std::string drop_key;

	// Drawings with the pixels of the screen instead of those of the OSD
	struct Sign { FeRect r; int id, look; bool operator==(const Sign &o) const { return r.x == o.r.x && r.y == o.r.y && r.h == o.r.h && id == o.id && look == o.look; } };
	std::vector<Sign> signs, last_signs;
	std::vector<uint8_t> ink;  // one of them in its size on the screen
	int ink_id = -1, ink_w = 0, ink_h = 0;
	void ink_of(int id, int w, int h);

	void fill(int x, int y, int w, int h, int v);
	enum { ON_INK, ON_PANEL, ON_YELLOW };
	int  sign(int x, int y, int h, int id, int look); // look: what it is drawn on. Returns the width
	void text(int x, int y, const std::string &s, int v = INK);
	void tabs(int x, int y, int w, int at);
	void strip(int x, int y, int h, const std::string &title);
	void list(const FeState &s, int x, int y, int w, int h, int step, int left = 6, int right = 6);
	void picture(const FeCover &c, int x, int y, int w, int h, bool usual = true);
	void note(const FeState &s, const FeEntry *e, int x, int y, int w, int h, const FeCover *c = nullptr, bool wait = false);
	void game_box(const FeState &s, int x, int y, int w, int h, const FeSide &side, const FeEntry *card = nullptr);
	void games_menu(const FeState &s, int x, int y, int w, int h, const FeSide &side);
	void star(int x, int y, int v);
	void page(const FeState &s, int x, int y, int w, int h, const FeSide &side);
	void whole(const FeState &s, const FeSide &side);
	int  above(const FeState &s, int x, int y, int w);
	int  fields(const FeState &s, int x, int y, int w);
	void columns(unsigned char ch, uint16_t *c);
	int  search_keys(const FeState &s, int x, int y, int w);
	bool flag(int x, int y, const std::string &region);
	void play_box(const FeState &s, int x, int y, int w, int h, const FeSide &side);
	void backdrop(int x, int y, int w, int h, const FeSide &side);
	void header(const FeState &s, int x, int y, int w, int h, bool wide);
	void main_menu(const FeState &s, const FeSide &side, const FeOsdText *osd = nullptr);
	void heading(int x, int y, int w, const std::string &t);
	void settings(const FeState &s, int x, int y, int w, int h);
	void stock_window(const FeState &s, const FeOsdText &osd);
};

#endif
