// What belongs to the player: options, time spent with each game, collections, screenshots.
// Kept as text files in the folder of the frontend.
#ifndef FE_USER_H
#define FE_USER_H

#include <stdint.h>
#include <map>
#include <string>
#include <vector>
#include "fe_library.h"

struct FeOptions
{
	int  language = 0;
	bool ip = true;          // show the address in the main menu
	bool space = true;       // show the room left on the card, beside it
	int  top = 1;            // look of the bar on top: FeState::top. A new installation has capsules with signs
	bool top_signs = true;   // small signs in it
	bool crt = false;        // these menus also without a screen on HDMI
	bool icons = true;       // in the main menu
	bool stripes = true;     // FeState::stripes
	int smaller = 1;         // size of the main menu: 0 large, 1 medium, 2 small
	int  narrow = 2;         // width of the main menu: FeState::narrow. A new installation has 90%
	int  clear = 1;          // how much of the wallpaper shows behind it: FeState::clear
	int  theme = 0;          // colours of all menus: FeState::theme
	bool news = true;        // look every four hours whether there is a newer version
	int  hide = -1;          // the main menu goes after a while without a key; -1: the player has not chosen
	bool last_list = false;  // open the list of the last game first
	int  covers = 3;         // download missing pictures, FE_GET_...: those of the lists only when the player asks for them
};
FeOptions fe_options_load();
bool fe_options_save(const FeOptions &o);

struct FeTime
{
	std::string path;
	uint32_t seconds = 0, starts = 0;
	int64_t last = 0;        // when it was played, 0: the clock was not set
};
std::string fe_time_key(const FeGame &g);        // "snes/doom (usa)"; also made from the name of a cover
void fe_time_start(const FeGame &g);             // this one is running now
void fe_time_add(uint32_t seconds);              // it was played this long
void fe_time_save(uint32_t least);               // when that much is not on the card yet; returns at once
bool fe_time_of(const std::string &key, FeTime &t);
std::map<std::string, uint32_t> fe_times();         // seconds of all
std::vector<FeTime> fe_time_all();               // most played first
std::string fe_time_text(uint32_t seconds);      // "3 h 20 min", empty below a minute

struct FeCollection { std::string name; std::vector<std::string> paths; };
std::vector<FeCollection> fe_collections();      // by name
bool fe_collection_has(const std::string &name, const std::string &path);
bool fe_collection_set(const std::string &name, const std::string &path, bool on); // the first game makes it, the last one ends it
bool fe_collection_delete(const std::string &name);

struct FeShot { std::string file, name, core, date; };
std::vector<FeShot> fe_shots(const std::string &dir); // the latest first

#endif
