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
enum { FE_CONTINUE = 0, FE_SEARCH, FE_RANDOM, FE_RECENT, FE_SCRIPTS, FE_SETTINGS, FE_EXTRAS, FE_TOP = FE_RECENT };

// Keys of the search screen: A to Z, 0 to 9, delete
enum { FE_KB_COLS = 13, FE_KB_DEL = 36 };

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

	int  search;       // the search screen
	int  kb;           // selected key, or -1: the cursor is in the list
	char query[28];
	char message[32];  // instead of an empty list
};

// scaled and blur are made from img in advance by FeView::prepare()
// stand: photo of the console, for a game without artwork
struct FeCover { FeImage img; std::vector<std::string> info; mutable FeImage scaled, blur; std::shared_ptr<FeCover> stand; };

struct FeRect { int x, y, w, h; };

#endif
