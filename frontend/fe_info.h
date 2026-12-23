// Facts about a game: from its file name, an information file or an arcade .mra file.
#ifndef FE_INFO_H
#define FE_INFO_H

#include <string>
#include <vector>

std::string fe_fold(const std::string &s); // without accents: "Pokémon" is "Pokemon"
std::string fe_title_of(const std::string &name); // comparable title: no tags, case or punctuation
std::string fe_title_key(std::string name); // the same, and "Lion King, The" is "The Lion King"

// name: file name without extension. db: <core>.txt made by tools/make_info.js. mra: arcade file or "".
// The short name of an arcade file ("ffight"), which is how arcade covers are named
std::string fe_mra_setname(const std::string &mra);
// As written in these files
struct FeRaw { std::string year, genre, players, set; };
FeRaw fe_raw_info(const std::string &name, const std::string &db, const std::string &mra);

std::vector<std::string> fe_game_info(const std::string &name, const std::string &db, const std::string &mra);

#endif
