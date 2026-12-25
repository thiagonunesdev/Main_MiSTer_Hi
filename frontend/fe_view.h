// Draws the menus in the look of the MiSTer OSD.
#ifndef FE_VIEW_H
#define FE_VIEW_H

#include <atomic>
#include <functional>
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

// Size of an OSD pixel for this size of the output
void fe_size(int out_w, int out_h, int &dot, int &line);
void fe_scene(const FeCover &c, int w, int h, float shape); // the picture of the game of the day. shape: width / height of a pixel
// The page the menus are drawn on: above 1080 lines it has fewer pixels than the output, and each dot of a letter
// takes whole ones of these. wide: 2 where the screen shows every pixel of the output twice, side by side
void fe_page(int w, int h, int out_w, int out_h, int wide);
bool fe_has_small(int out_w, int out_h); // whether there is a smaller size of the main menu

// Where the list of games goes during a game, in OSD pixels. The box follows on its right
void fe_window(int out_w, int out_h, int h, int &x, int &y);

// The video settings: where the game is to be seen beside the menu. All in OSD pixels
struct FeLensPlace { int from, cut, to, top, bottom; }; // cut: the file under the cursor from here on
FeLensPlace fe_lens_place(const FeState &s, int out_w, int out_h);

// A screen is composed in OSD pixels, compared with the previous one, and only what differs
// is drawn: the MiSTer CPU needs several video frames to repaint 1080 lines.
class FeView
{
public:
	FeImage img;               // the current frame
	std::vector<FeRect> dirty; // areas changed by the last render()

	explicit FeView(const unsigned char (*f)[8]) : font(f) {}
	// bg_id must change whenever bg does. out_w, out_h: size of the video output
	bool render(const FeState &s, const FeOsdText &osd, const FeImage &bg, unsigned bg_id, int out_w, int out_h, const FeSide &side);
	// With this, no frame is kept: every line goes out as soon as it is drawn, while it is in the cache
	std::function<void(int y, int x, int n, const uint32_t *px)> line_out;
	// What takes more than a moment is not to be seen growing from the top: held lines wait until show_held()
	std::function<void(bool on)> hold;
	// The same line in the format of the page. With this the mixed background is kept, and a change of the option copies it
	std::function<void(int y, int x, int n, const uint16_t *px)> line_565;
	bool get_ready(const FeImage &bg); // a few lines of that background; false: all is there. Between two calls of render()
	std::function<void()> show_held;
	bool was_there = false; // the menu was on the screen: when it comes back or goes, that is one change, too
	bool tab_turned = false; // without the way there: tabs, list and picture of the other tab wait for each other
	bool tab_held = false, tab_ready = false; // the contents of another tab, all at once when complete
	// Asked between the lines of the box: true when there is something newer to draw. render() then returns
	// false, and the next one goes on with what is missing
	std::function<bool()> stop;
	// Milliseconds. With this a few things move for a moment when something changes; again_in: render() wants
	// to be called after so many of them, 0 when all stands still
	std::function<unsigned()> clock;
	// Waits for the next picture of the screen: what slides moves once in each of them
	std::function<void()> beat;
	int again_in = 0;
	float tab_at() const { return slide.now; } // where the light piece on the tabs is
	void again(); // the next render() draws everything
	void forget(); // gives the memory back; the next render() draws everything
	std::atomic<int> story_more{0}; // how many lines the text of the game of the day can be moved up
	bool note_cut = false; // the explanation of a setting did not fit: for the tests
	void stroke(int &w, int &h) const { w = pen_x(); h = pen_y(); } // for the tests: of a letter, in pixels of the page
	// The shape of the screen, for letters, signs, logo and pictures alike. Nothing else may ask for a resolution
	int  tall() const { return std::max(1, (int)(pixel * img_h * cols / rows / img_w + .5f)); } // lines of the page that look as high as one of its pixels is wide
	bool made_for() const { return broad == 11 || broad == 13; } // 2 by 3 pixels, made smaller: everything has the share of the screen it has at 1080 lines
	int  letter_at(int x) const;
	int  ends_at(int x) const { return broad == 11 ? x & ~7 : x; } // the same for what ends at an edge: never nearer to it
	int  pen_x() const { return broad == 11 ? 1 : mixed ? (broad + 5) / 8 : img_w / cols; } // how thick a letter is, always whole pixels
	int  pen_y() const { return mixed ? (mixed + 4) / 8 : img_h / rows; }
	int logo_part = 0; // for the tests: of the height of the bar, in hundredths
	int logo_tall = 0; // for the tests: lines of the page for one of the logo
	int sign_line = 0; // for the tests: the thickest line of a sign, in hundredths of its width
	int sign_least = 999; // for the tests: the fewest columns a sign was drawn with
	bool logo_soft = false; // for the tests: the logo had to be drawn in a size it has no drawing for
	void changed(FeRect r); // so has this part of bg, and nothing else
	// The slow part of showing artwork; any thread, before it is given to render()
	void prepare(const FeCover &c, const std::string &name = "", const std::string &system = "");
	void prepare_scene(const FeCover &c); // for the game of the day

	// The room of the tab of another program, in OSD pixels, and the colours it should use
	struct { int x = 0, y = 0, w = 0, h = 0, foot = 0, broad = 0, tall = 0, cols = 0, rows = 0, shape = 180, sign = 0; uint32_t ink = 0, dim = 0, white = 0, panel = 0; } guest;
	void guest_at(const FeState &s); // where it is
	bool guest_ground(const FeState &s, const FeImage &bg, bool idle = false); // what it draws on: the lines go to line_out
private:
	enum { BACK, PANEL, INK, ART, BLACK, DROP, TINT, SHADE, SIDE, HOLE, NUMBER, NUMBER_INK, COLOURS, SIGNS = 64 }; // HOLE: another program draws there; SIDE: the column on the left of the main menu; NUMBER: its numbers, there and on the cursor; SHADE: every other line of a list; DROP: backdrop of the box; from COLOURS on: fixed colours; from SIGNS on: smooth drawings
	const unsigned char (*font)[8];
	int cols = 0, rows = 0;    // screen size in OSD pixels
	int dot = 1, line = 1;     // size of one
	std::vector<uint8_t> now, last;
	int img_w = 0, img_h = 0;
	int split = 0;             // the box begins here: it is drawn after the list
	std::vector<int> at_x, at_y; // where the OSD pixels are on the screen
	int cell = 0;               // which size of the dots the drawings in inks are for
	int mixed = 0, broad = 0;   // OSD pixels that are no whole ones of the page: their height and width in eighths
	std::vector<int> row_of;   // the row of a line
	enum { THIN = 1, RAISED = 2, SHADOW = 4 }; // in pen: of a letter or a thin line, of a letter with a shadow, where that may fall
	std::vector<uint8_t> cells_up, pens_up, shadow, shaded; // for the shadow: the line of the letters, its pixels, the rows with one
	std::vector<uint8_t> pen, last_pen, cells, pens; // with mixed: what belongs to letters and thin lines, on the screen and before; for one line
	void ink(int x, int y, int v) { const size_t i = (size_t)y * cols + x; now[i] = v; if (mixed && broad != 11) pen[i] = 1; }
	std::vector<uint32_t> row, mix[4]; // a line, and the same one as panel, shade, letters and column
	struct { uint32_t k = 0, add = 0; std::vector<uint16_t> px; std::vector<uint8_t> have; } lay[4]; // the background as panel, shade, letters and column, ready for the page
	const uint16_t *lay_line(const FeImage &bg, int i, int j);
	bool quick = false; // they are in use
	int ready_at = 0;
	std::vector<uint16_t> out;
	std::string bg_key, art_key;
	std::vector<std::string> folder; // stays while the next one loads,
	bool folder_drawn = false;       // but not when something else was there in between
	int top = 0;
	std::string top_path;
	float pixel = 1;           // width / height of an OSD pixel on the display
	struct { FeRect r; const FeCover *c; bool black; /* what is behind it */ int show; /* 0 to 16: how bright it is */ bool dark; FeRect lit; /* darker for the text on it, but not here: in pixels of the screen, from its corner */ } art;
	int bar = INK, on = PANEL; // highlights and the letters on them
	uint32_t tint = 0;         // colour of the console
	uint32_t soft = 0;         // of the less important letters
	FeImage drop;              // the box behind its contents, one pixel per OSD pixel
	std::mutex room_lock;
	struct { int w = 0, h = 0, box_h = 0, play_h = 0; float pixel = 1, px = 1, py = 1; } room; // for artwork: OSD pixels, shape and size of these
	struct { int w = 0, h = 0; float shape = 1; /* of a pixel of the screen */ } stage; // of the picture of the game of the day, in pixels of the screen; room_lock
	std::string drop_key;

	// Drawings with the pixels of the screen instead of those of the OSD
	struct Sign { FeRect r; int id, look; bool operator==(const Sign &o) const { return r.x == o.r.x && r.y == o.r.y && r.h == o.r.h && id == o.id && look == o.look; } };
	std::vector<Sign> signs, last_signs;
	struct Ink { int id, w, h; std::vector<uint8_t> px; };
	std::vector<Ink> inks; // each in its size on the screen: a line may cross several
	const uint8_t *ink_of(int id, int w, int h);
	std::vector<std::string> words; // small letters that are drawn as a whole
	uint8_t ink_at[256] = {};
	bool word(int x, int y, int w, int h, const std::string &s, int v);
	int  word_of(const std::string &s);
	void small_word(const std::string &s, int w, int h, uint8_t *out);

	void fill(int x, int y, int w, int h, int v);
	enum { ON_INK, ON_PANEL, ON_YELLOW, ON_SIDE, ON_LOW, ON_SHADE, ON_BLACK, ON_ANY = 1024 }; // and 0 to 16 more: how bright
	int  sign(int x, int y, int h, int id, int look); // look: what it is drawn on. Returns the width
	void text(int x, int y, const std::string &s, int v = INK);
	void counter(int x, int y, const std::string &digits, int v);
	void small_text(int x, int y, const std::string &s, int v = INK);
	void tabs(int x, int y, int w, int at, bool all);
	int window_at(int w) const;
	bool waiting(int x, int y, int w, int h, unsigned since, int show);
	void soon(int ms) { if (ms < 1) ms = 1; if (!again_in || ms < again_in) again_in = ms; }
	unsigned at_ms = 0;        // of this frame
	struct { bool seen = false, drawn = false; int to = 0; int row = 0; /* its last one */ float from = 0, now = 0; unsigned since = 0; } slide; // the light piece on the tabs
	struct { bool on = false, going = false, drawn = false; unsigned since = 0, gone = 0; } wait; // for the pictures of the day
	void strip(int x, int y, int h, const std::string &title);
	void letters(const FeState &s, int x, int y, int h);
	int  sign_lines() const;
	int  sign_place() const { return std::max(10, (sign_lines() + 1) & ~1); }
	void list_sign(int text, int y, int high, int id, int look);
	int  text_at(int x, int left) const;
	void groups(const FeState &s, int x, int y, int w, int h);
	void list(const FeState &s, int x, int y, int w, int h, int step, int left = 6, int right = 6);
	void picture(const FeCover &c, int x, int y, int w, int h, bool usual = true);
	void note(const FeState &s, const FeEntry *e, int x, int y, int w, int h, const FeCover *c = nullptr, bool wait = false);
	// What is told of a game: one and the same look wherever a game is shown
	struct Told { std::string name, version, maker, played; std::vector<std::string> labels; int stars = 0; };
	Told told(const std::string &name, const std::string &system, const FeCover *c);
	int tell(const Told &g, int x, int y, int w, int most, bool draw); // from y down, no higher than 'most': how high it is
	void game_box(const FeState &s, int x, int y, int w, int h, const FeSide &side, const FeEntry *card = nullptr);
	void games_menu(const FeState &s, int x, int y, int w, int h, const FeSide &side);
	void star(int x, int y, int v);
	void large(int x, int y, const std::string &s, int k, int v);
	void raised(int x, int y, const std::string &s, int k, int v);
	int  tags(const std::vector<std::string> &t, int x, int y, int w, bool draw); // on light pieces, the first one lighter. Returns the lines of them
	void story(const FeState &s, int x, int y, int w, int most, int each, int hint);
	void about(const FeState &s, int x, int y, int w, int h);
	void go_on(const FeState &s, int x, int y, int w, int h, const FeSide &side);
	void game_of_the_day(const FeState &s, int x, int y, int w, int h, const FeSide &side);
	void page(const FeState &s, int x, int y, int w, int h, const FeSide &side);
	void whole(const FeState &s, const FeSide &side);
	int  above(const FeState &s, int x, int y, int w);
	int  fields(const FeState &s, int x, int y, int w);
	void columns(unsigned char ch, uint16_t *c);
	void picked(int x, int y, int w, int h, bool cursor);
	int  search_keys(const FeState &s, int x, int y, int w);
	bool flag(int x, int y, const std::string &region);
	void play_box(const FeState &s, int x, int y, int w, int h, const FeSide &side);
	void backdrop(int x, int y, int w, int h, const FeSide &side);
	void header(const FeState &s, int x, int y, int w, int h, bool wide);
	void lens(const FeState &s, const FeOsdText &osd);
	struct Key { const char *key, *does; };
	std::vector<Key> keys(const FeState &s, const FeSide &side, bool stock);
	void button_letters(const std::string &name, int w, int h, uint8_t *out);
	int  button(int x, int y, const std::string &name, bool draw = true); // round, as on the controller. Returns the width
	void footer(const std::vector<Key> &k, int x, int y, int w);
	void main_menu(const FeState &s, const FeSide &side, const FeOsdText *osd = nullptr);
	void heading(int x, int y, int w, const std::string &t);
	void settings(const FeState &s, int x, int y, int w, int h);
	void stock_window(const FeState &s, const FeOsdText &osd);
};

#endif
