// What the frontend shows. Plain data: the main thread fills it, the render thread gets a copy.
#ifndef FE_STATE_H
#define FE_STATE_H

#include <memory>
#include <string>
#include <vector>
#include "fe_image.h"

#define FE_ENTRIES 64
#define FE_ROOT    24

// Entries of the main menu above and below the folders
enum { FE_CONTINUE = 0, FE_SEARCH, FE_FILTER, FE_RANDOM, FE_LISTS, FE_RECENT, FE_SHOTS, FE_SCRIPTS, FE_SETTINGS, FE_OPTIONS, FE_EXTRAS, FE_TOP = FE_RECENT };

// Keys to write with: A to Z, 0 to 9, delete; for a name also space and OK
enum { FE_KB_COLS = 13, FE_KB_DEL = 36, FE_KB_SPACE = 39, FE_KB_OK = 40 };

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

	int  is_list;      // file browser
	int  home;         // it lists cores: the main menu
	int  games;        // it holds games: show artwork
	char path[256];
	char place[64];    // name of the open folder when it is not the one of the core
	int  total, selected, first, count;
	int  lead;         // entries before the first one that counts: "..", "Open without a game"
	char letter;       // jumped to this one just now
	FeEntry entry[FE_ENTRIES];

	char root[FE_ROOT][48]; // folders of the main menu
	int  root_count;
	int  extra;        // selected FE_ item in the main menu, or -1
	int  has_last;     // there is a game to continue with
	FeEntry card;      // the game to continue with, or the one drawn at random

	int  search;       // FE_SEARCHING...
	int  kb;           // selected key or field, or -1: the cursor is in the list
	struct { char name[16], value[32]; } field[FE_FIELDS]; // of the filter
	int  page;         // two columns: the list, and the card or the help
	int  shots;        // the list holds screenshots
	int  full;         // the selected one covers the screen
	char help[640];
	char query[28];
	char message[80];  // instead of an empty list
};

// scaled and blur are made from img in advance by FeView::prepare()
// stand: photo of the console, for a game without artwork
struct FeCover { FeImage img; std::vector<std::string> info; mutable FeImage scaled, blur; std::shared_ptr<FeCover> stand; };

struct FeRect { int x, y, w, h; };

#endif
