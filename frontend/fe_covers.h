// The covers on the card, and the download of missing ones, for players who have switched it on.
//
// As in RetroArch, the cover of a game is looked for when the cursor rests on it, never for the
// whole collection at once: that would fill the card with pictures nobody looks at. They come from
// the repositories behind thumbnails.libretro.com. The list of a console is fetched once, into
// memory, so that only files that exist are asked for. A picture is written to the card once,
// when it is complete.
#ifndef FE_COVERS_H
#define FE_COVERS_H

#include <map>
#include <string>
#include <vector>

#ifndef FE_COVERS
#define FE_COVERS "/media/fat/covers/"
#endif

// One folder of covers. A game takes the one with its name, or else the same title from another
// region or revision
class FeCoverDir
{
public:
	std::string dir;
	void read(const std::string &d);
	std::string find(const std::string &name) const; // file name, or empty
	void add(const std::string &file);
	bool empty() const { return exact.empty(); }
private:
	std::map<std::string, std::string> exact, title;
};

// Which of the files on the server fits a game
class FeCoverList
{
public:
	struct Item { std::string file; int source; };
	void add(const std::string &file, int source); // "Name (USA).png"
	const Item *find(const std::string &name) const;
	size_t size() const { return items.size(); }
private:
	std::vector<Item> items;
	std::map<std::string, int> exact;
	std::multimap<std::string, int> title;
};
std::vector<std::string> fe_cover_names(const std::string &json); // file names in an answer of the GitHub API

enum { FE_COVERS_OFF, FE_COVERS_READY, FE_COVERS_LOADING, FE_COVERS_OFFLINE, FE_COVERS_BUSY, FE_COVERS_FULL, FE_COVERS_PAUSED };
struct FeCoverStatus { int state = FE_COVERS_OFF, got = 0; bool asking = false; /* not known yet whether there is a picture for what the cursor is on */ };

// What to download. Pictures of the game itself go in covers/screens/, beside the covers
enum { FE_GET_NOTHING, FE_GET_COVERS, FE_GET_SCREENS, FE_GET_DAY /* only for the game of the day */ };
#define FE_SCREENS FE_COVERS "screens/"

// got: called on the thread of the downloads for each new one: folder in covers/, name of the game, file
void fe_covers_start(const std::string &root, void (*got)(const std::string &folder, const std::string &game, const std::string &file));
void fe_covers_set(int what);
void fe_covers_pause(bool paused);                                    // the network is needed for something else
void fe_covers_want(const std::string &folder, const std::string &game, bool scene = false); // the cursor is on it; empty: on no game. scene: both its screen and its cover
FeCoverStatus fe_covers_status();
int fe_fetch(const std::string &url, const std::string &name, std::string &text, size_t most); // one small file, on the thread of the caller. The answer of the server, 0: none
void fe_covers_stop_old(); // a game has started: ends a download the main menu has left behind

#endif
