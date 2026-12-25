// All games on the card, the favorites, and the game played last. Paths are relative to the
// root of the card: "games/SNES/Name.zip", "_Arcade/Name.mra", "../usb0/games/SNES/Name.zip".
#ifndef FE_LIBRARY_H
#define FE_LIBRARY_H

#include <memory>
#include <string>
#include <vector>
#include "fe_systems.h"

#ifndef FE_DATA
#define FE_DATA "/media/fat/frontend/"
#endif

std::string fe_read_file(const std::string &name, size_t most = 16 << 20);
bool fe_damaged(const std::string &name, const std::string &read); // not all of the file could be read
bool fe_write_file(const std::string &name, const std::string &text); // complete or not at all

struct FeGame
{
	std::string name;  // as shown
	std::string path;
	std::string base;  // name of its artwork, without extension
	int sys = -1;      // index in fe_systems, or -1: arcade
	std::string rbf;   // core to use, "_LLAPI/SNES_LLAPI"; empty: the one in _Console
};

struct FeLibrary
{
	std::vector<FeGame> games;      // by name
	std::vector<std::string> plain; // the names as fe_search() compares them
	std::vector<int> count;         // of each system; arcade is the last one
};

const char *fe_sys_folder(int sys); // "SNES", "Arcade"
const char *fe_sys_title(int sys);  // "Super Nintendo"
int  fe_sys_of(const std::string &path);         // from games/<folder>/, -1 when unknown

// The folders with the games of a system: on USB disks, the network and the card, in the order in
// which the MiSTer looks for them. It uses the first one; here all of them count
std::vector<std::string> fe_homes(const std::string &root, int sys);
std::string fe_home_in(const std::string &path); // "../usb0/games/SNES" of a file in it, or empty
std::string fe_home_best(const std::string &root, int sys); // the one with most games
bool fe_sys_loads(int sys, const std::string &file); // by extension

// Reads the list kept from last time, then, when look is set, the card. Runs on a thread of its own
void fe_library_start(const std::string &root, bool look);
std::shared_ptr<const FeLibrary> fe_library(); // null until it is known
FeLibrary fe_library_scan(const std::string &root);
void fe_library_index(FeLibrary &l);            // sorts, fills plain and count

std::vector<int> fe_search(const FeLibrary &l, const std::string &query); // best first

// Fills in the rest from the path. False: not a game that can be started
bool fe_game_from(const std::string &root, const std::string &path, FeGame &g);
std::string fe_playing_text(const std::string &root, const FeGame &g); // what his friends see
std::string fe_game_key(const std::string &path); // the same for all ways to write a path
std::string fe_file_in_zip(const std::string &zip, int sys); // the only game in it, or ""
std::string fe_mgl(const FeGame &g, const std::string &file); // file: as the core shall load it

void fe_last_save(const std::string &path, const std::string &rbf = "");
std::string fe_last_load();
struct FeRecent { std::string path, label; };
std::vector<FeRecent> fe_recent_load(); // newest first
void fe_recent_add(const std::string &path, const std::string &label);
void fe_recent_drop();
std::string fe_last_core(); // FeGame::rbf of it

// A core in the main menu: an .rbf file, or an .mgl file that starts one
struct FeCore
{
	std::string file;      // as listed: "_Console/SNES_20260603.rbf"
	std::string rbf;       // "_Console/SNES_20260603", empty: not a core for games
	std::vector<int> systems; // the ones it plays
};
FeCore fe_core(const std::string &root, const std::string &file);
std::vector<int> fe_core_games(const std::string &root, const FeCore &c); // the systems with games on the card
std::string fe_core_resolve(const std::string &root, const std::string &rbf); // the file to load, without .rbf: this one, or the newest with its name
std::string fe_core_memo(const std::string &root, const FeGame &g, const std::string &rbf); // what to keep in FeGame::rbf for it

// Favorites are files in _Favorites, as made by favorites.sh. Folders inside are never changed
void fe_favorites_start(const std::string &root); // reads them ahead
bool fe_is_favorite(const std::string &root, const std::string &path);
bool fe_favorite_set(const std::string &root, const FeGame &g, const std::string &mgl, bool on);
std::string fe_favorite_console(const std::string &root, const std::string &file); // its folder, for any thread
const FeGame *fe_favorite_game(const std::string &root, const std::string &file); // of an .mgl in _Favorites

#endif
