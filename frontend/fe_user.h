// What belongs to the player: options, time spent with each game, collections, screenshots.
// Kept as text files in the folder of the frontend.
#ifndef FE_USER_H
#define FE_USER_H

#include <stdint.h>
#include <string>
#include <vector>
#include "fe_library.h"

struct FeOptions
{
	int  language = 0;
	bool ip = true;          // show the address in the main menu
	bool icons = false;      // in the main menu
	int  narrow = 2;         // width of the main menu: FeState::narrow. A new installation has 90%
	int  clear = 0;          // how much of the wallpaper shows behind it: FeState::clear
	bool last_list = false;  // open the list of the last game first
	int  covers = 0;         // download missing pictures, FE_GET_...: only when the player asks for it
};
FeOptions fe_options_load();
void fe_options_save(const FeOptions &o);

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
