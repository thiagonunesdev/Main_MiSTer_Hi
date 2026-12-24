// Tells that there is a newer version of the frontend. Every four hours it reads a small text on GitHub;
// nothing about the player or the MiSTer goes there, and nothing is installed by itself.
#ifndef FE_NEWS_H
#define FE_NEWS_H

#include <string>
#include <vector>

#ifndef FE_NEWS_URL
#define FE_NEWS_URL "https://raw.githubusercontent.com/thiagonunesdev/Main_MiSTer_Hi/db/version.txt"
#endif
#define FE_NEWS_FILE FE_DATA "news.txt" // the day it came, then what it said; written only when that changes

struct FeNews
{
	std::string version;              // empty: nothing newer
	std::vector<std::string> text[2]; // what has changed: English, Portuguese
};

bool fe_newer(const std::string &a, const std::string &b); // "1.0-beta10" is newer than "1.0-beta9", "1.0" than both
FeNews fe_news_read(const std::string &text, const std::string &have); // the version, then lines "en ..." and "pt ..."

// Call it again and again while the main menu is there: true when there is something new
bool fe_news_poll(const char *have);
FeNews fe_news();

#endif
