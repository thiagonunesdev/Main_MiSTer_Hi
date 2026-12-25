// What the frontend shows. Plain data: the main thread fills it, the render thread gets a copy.
#ifndef FE_STATE_H
#define FE_STATE_H

#include <memory>
#include <string>
#include <vector>
#include "fe_image.h"

#define FE_ENTRIES 64
#define FE_ROOT    64
#define FE_STORY   6000 // bytes of a text about a game

// Entries of the main menu above and below the folders
enum { FE_CONTINUE = 0, FE_SEARCH, FE_FILTER, FE_RANDOM, FE_LISTS, FE_RECENT, FE_NEWS, FE_SHOTS, FE_DOCS, FE_SCRIPTS, FE_SETTINGS, FE_RESTART, FE_EXTRAS, FE_TOP = FE_NEWS, FE_DAY = FE_EXTRAS, FE_GUEST }; // FE_DAY: the game of the day, above the folders
enum { FE_TAB_SYSTEMS, FE_TAB_LIBRARY, FE_TAB_GUEST, FE_TAB_MISTER, FE_TABS }; // GUEST: another program draws what is in it, fe_guest.h
// of the main menu: the folders, up to FE_TOP and the favorites, the rest

// Rows of the settings: a value, something that opens, a level from 0 to 8 in value[0]
enum { FE_ROW_VALUE, FE_ROW_OPENS, FE_ROW_LEVEL, FE_ROW_SPACE, FE_ROW_TEXT, FE_ROW_HEAD }; // SPACE: value[0] percent in use + 1, then the text; TEXT: left and right do not change it; HEAD: name of those below, never under the cursor
#define FE_ROWS 16 // the most in a group
enum { FE_SET_CLOSED = -2, FE_SET_BACK, FE_SET_PICTURE, FE_SET_SOUND, FE_SET_LOOK, FE_SET_TOP, FE_SET_GAMES, FE_SET_PADS, FE_SET_SYSTEM, FE_SETS }; // groups of the settings
#define FE_LETTERS 27 // beside a list of games: # and A to Z
#define FE_THEMES 8 // colours of the menus: all that the chip can draw. 0: of the MiSTer
#define FE_WIDTHS 5 // steps of the width of the main menu, 5% each
#define FE_CLEARS 5 // steps of the wallpaper behind the main menu

// Lists of files and menus shown beside the game
enum { FE_LENS_FILTER = 1, FE_LENS_SCAN, FE_LENS_GAMMA, FE_LENS_MASK, FE_LENS_PRESET, FE_LENS_MENU, FE_LENS_PLAIN }; // MENU: the text of the OSD; PLAIN: any other menu, in the middle
#define FE_LENS_TIMES 3 // enlarged

// Keys to write with: A to Z, 0 to 9, delete; for a name also space and OK
enum { FE_KB_FIRST = 10, FE_KB_DEL = 36, FE_KB_SPACE = 37, FE_KB_OK = 38 }; // places in FeKeyboard::keys() of fe_keys.h

// What is above the list
enum { FE_NOTHING, FE_SEARCHING, FE_FILTERING, FE_NAMING };
#define FE_FIELDS 5

typedef unsigned char FeOsdText[16][256]; // contents of the OSD: 8 pixel rows per line, bit 0 on top

struct FeEntry
{
	char name[256];
	char tag[24];      // release date of a core and how many games it has, console of a game
	char is_dir;
	char up;
	char game;         // artwork is expected for it
	char file[256];    // arcade: name of the .mra file
	char fav;          // a favorite
	int  count;        // a core: how many games it has
	char key[512];     // artwork, when the name and the folder do not tell
};

struct FeState
{
	int  visible;      // a menu is open
	int  menu_core;    // main menu, no game running
	int  idle;         // screensaver level
	int  wallpaper;
	int  size;         // lines of the OSD
	char core[64];
	char status[64];   // clock line of the main menu
	char ip[24];       // address in the network, or empty
	int  no_ip;        // it is not wanted
	char space[16];    // left on the card: "SD 5.1 GB", or empty
	int  space_low;    // it is nearly full
	int  top;          // the bar on top: 0 the name on a light piece, 1 every item in a capsule
	int  top_signs;    // with a small sign before every item
	int  no_icons;     // nor are the icons of the main menu
	int  stripes;      // every other line of the lists is a little lighter; not of the menus
	int  smaller;      // the main menu: 0 large, 1 medium, 2 small, where fe_has_small() says so
	int  narrow;       // width of the main menu: 0 is the full one, FE_WIDTHS - 1 the least with room for all
	int  clear;        // how much of the wallpaper shows behind it, 0 to FE_CLEARS - 1

	int  theme;        // 0 to FE_THEMES - 1

	int  is_list;      // file browser
	int  home;         // it lists cores: the main menu
	int  games;        // it holds games: show artwork
	int  tool;         // or files of this entry of the main menu: FE_DOCS, FE_SCRIPTS
	char title[32];    // of the stock window
	char path[256];
	char place[64];    // name of the open folder when it is not the one of the core
	int  total, selected, first, count;
	int  lead;         // entries before the first one that counts: "..", "Open without a game"
	int  rail;         // letters beside the list: 1 shown, 2 the cursor is in them
	int  rail_at;      // the one of the selected entry, or -1
	char rail_has[FE_LETTERS]; // there are entries with it
	FeEntry entry[FE_ENTRIES];

	char root[FE_ROOT][48]; // folders of the main menu
	int  root_count;
	int  root_num[FE_ROOT]; // how much is in each, 0: not known yet
	int  guest;        // the tab of the other program is there
	int  extra_num[FE_EXTRAS];
	int  extra;        // selected FE_ item in the main menu, or -1
	int  has_last;     // there is a game to continue with
	FeEntry card;      // the game to continue with, or the one drawn at random

	int  has_day;      // there is a game of the day; its picture is that of the card
	struct { char title[80], folder[24], year[8], genre[24], text[FE_STORY]; int players, stars, reading, from; } day; // text: UTF-8; reading: the cursor is in it; from: first line shown

	struct { char version[24], have[24], text[1024]; } news; // a newer version of the frontend, or empty; what has changed: a line each

	int  set_group;    // of the settings: FE_SET_...
	struct { char name[32], value[32]; int kind; } row[FE_ROWS]; // its settings
	int  rows, row_at;  // row_at -1: the cursor is still on the groups, or in the main menu
	char version[32];  // of the frontend
	char note[192];    // about the row, or the version

	int  search;       // FE_SEARCHING...
	int  kb;           // selected key or field, or -1: the cursor is in the list
	struct { char name[16], value[32]; } field[FE_FIELDS]; // of the filter
	int  page;         // two columns: the list, and the card or the help. 2: the options of a game, with the text of 'day' below them
	int  shots;        // the list holds screenshots
	int  getting;      // its cover is being downloaded
	int  full;         // the selected one covers the screen
	char help[640];
	char hint[40];     // what a button does, in the title of the list
	int  asking;       // it is a question, and takes the place of the title
	char query[28];
	int  lens;         // video settings of a running game: FE_LENS_FILTER...
	int  lens_split;   // the file under the cursor changes the picture: before and now
	int  lens_zoom;
	int  lens_peek;    // a button shows the game itself
	int  lens_w;       // width of the game, in pixels of the screen
	char notice[80];   // over everything for a moment: why something did not work
	char message[80];  // instead of an empty list
};

// scaled and blur are made from img in advance by FeView::prepare()
// stand: photo of the console, for a game without artwork
struct FeCover { FeImage img; std::vector<std::string> info; mutable FeImage scaled, blur; std::shared_ptr<FeCover> stand, front; /* beside img, the screen of the game: its cover */ bool art = false; /* a painting, not a screen of the game: its own proportions */ bool box = false; /* img is the cover: there is no screen of the game */ bool deep = false; /* a dark scene: letters stand all over it */ };

struct FeRect { int x, y, w, h; };

#endif
