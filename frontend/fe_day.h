// The game of the day: one of the player's own games with a text about it. The same until midnight,
// and none comes again before all of them have been here.
#ifndef FE_DAY_H
#define FE_DAY_H

#include "fe_library.h"

#define FE_DAY_TEXTS "day.txt" // in the folder of the game information
#define FE_DAY_MORE  "day_more.txt" // the same, with the texts in the folder of the stories
#ifndef FE_STORIES
#define FE_STORIES FE_DATA "stories/"
#endif
#ifndef FE_DAY_ART
#define FE_DAY_ART FE_DATA "art/" // <id>.jpg: a painting for the game of the day, instead of its screen
#endif

struct FeDayText
{
	std::string id;                 // "SNES/chronotrigger"
	std::string folder;             // of the console
	std::vector<std::string> keys;  // titles it is found under
	std::string title, year, genre, players, text[2]; // English, Portuguese
	int stars = 0;
};
std::vector<FeDayText> fe_day_read(const std::string &file);

// The file of the library that fits best, -1: the player does not have it
std::vector<int> fe_day_match(const FeLibrary &l, const std::vector<FeDayText> &t);

// Which one it is on this day (20261224). seen: lines "<day> <id>", the last one the latest; it gets the new line.
// day 0: the clock is not set, then the latest one stays. can: the ones to choose from
// The text about a game from <folder>/<console>.txt, lines "title;title|English|Portuguese" with \n between
// paragraphs, for the ones that have none of their own. False: there is none
// A fourth field is how good it is, 1 to 5; the texts may be empty.
bool fe_story(const std::string &folder, const std::string &console, const std::vector<std::string> &keys, std::string text[2], int *stars = nullptr);

// The text about any game and its stars, from the files of the game of the day or from the stories. False: nothing is known
// There is a text about it: quick, after the first time. name: of its file, without extension
bool fe_has_story(const std::string &info, const std::string &console, const std::string &name);
bool fe_about(const std::string &info, const FeGame &g, FeDayText &o);

int fe_day_pick(const std::vector<FeDayText> &t, const std::vector<bool> &can, int day, std::string &seen);

enum { FE_DAY_WAIT, FE_DAY_READY, FE_DAY_NONE };
struct FeDayGame { int state = FE_DAY_WAIT; FeGame game; FeDayText about; };

// Call it again and again while the main menu is there: true when there is something new.
// pictures: missing ones are downloaded, so every game may be chosen
bool fe_day_poll(const std::string &root, const std::string &info, bool pictures);
FeDayGame fe_day();
int fe_today(); // 20261224, 0: the clock is not set

#endif
