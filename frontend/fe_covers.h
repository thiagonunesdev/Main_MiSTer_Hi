// The covers on the card, and the download of missing ones, for players who have switched it on.
//
// They come from the repositories behind thumbnails.libretro.com, which RetroArch uses. RetroArch
// asks for every file by name and gets many answers "not found"; here the list of a console is
// fetched once and compared with the games, so that only files that exist are asked for.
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

enum { FE_COVERS_OFF, FE_COVERS_LOOKING, FE_COVERS_LOADING, FE_COVERS_DONE, FE_COVERS_OFFLINE, FE_COVERS_BUSY, FE_COVERS_FULL, FE_COVERS_PAUSED };
struct FeCoverStatus { int state = FE_COVERS_OFF, sys = 0, left = 0, got = 0; };

// got: called on the thread of the downloads for each new cover: folder in covers/, name of the game, file
void fe_covers_start(const std::string &root, void (*got)(const std::string &folder, const std::string &game, const std::string &file));
void fe_covers_set(bool on);
void fe_covers_pause(bool paused);                                    // the network is needed for something else
void fe_covers_near(const std::string &folder, const std::string &game); // what is on screen goes first
FeCoverStatus fe_covers_status();
void fe_covers_stop_old(); // a game has started: ends a download the main menu has left behind

#endif
