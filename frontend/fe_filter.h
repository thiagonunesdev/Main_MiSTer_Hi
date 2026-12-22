// Games by console, genre, year and number of players.
#ifndef FE_FILTER_H
#define FE_FILTER_H

#include <atomic>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "fe_info.h"
#include "fe_library.h"

struct FeFact { short year = 0; signed char genre = -1; unsigned char players = 0; }; // 0, -1: not known
struct FeFacts
{
	std::shared_ptr<const FeLibrary> lib;
	std::vector<FeFact> of; // of each game in lib
};
void fe_facts_start(const std::string &root); // the facts of the present library, on a thread; again when it has changed
std::shared_ptr<const FeFacts> fe_facts();    // null: not ready
int fe_facts_percent();

FeFact fe_fact_of(const FeRaw &r);
const char *fe_genre_name(int genre);

// The .mra files take half a minute to read. What is needed of them is kept, by path.
// stop: may be null; the result is not complete then
std::map<std::string, FeRaw> fe_arcade_info(const std::string &root, const FeLibrary &l, const std::atomic<bool> *stop, std::atomic<int> *percent);

enum { FE_BY_SYSTEM, FE_BY_GENRE, FE_BY_YEAR, FE_BY_PLAYERS, FE_BY_ORDER, FE_FILTERS };
enum { FE_ANY = -1000 };
struct FeFilter { int v[FE_FILTERS] = { FE_ANY, FE_ANY, FE_ANY, FE_ANY, 0 }; };

// What a row can be set to. System: as in fe_systems, -1 arcade. Year: 1991, or -1990 for ten of
// them. Players: at least. Order: 0 name, 1 most played, 2 year
std::vector<int> fe_filter_values(const FeFacts &f, int row);
std::string fe_filter_text(int row, int value); // in the language of the player
std::vector<int> fe_filter(const FeFacts &f, const FeFilter &w);

#endif
