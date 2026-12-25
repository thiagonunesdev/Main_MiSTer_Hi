// The MiSTer.ini of the player: one value is read or changed, everything else stays as it is, byte by byte.
#ifndef FE_INI_H
#define FE_INI_H

#include <string>
#include <utility>
#include <vector>

typedef std::vector<std::pair<std::string, std::string>> FeIniChanges; // key, value

// The value of a key in the section [MiSTer]: of the last line that counts, as the MiSTer reads it. false: there is none
bool fe_ini_get(const std::string &text, const char *key, std::string &value);

// Only the value in that line changes; its comment stays. A key that is not there gets a line of its own
std::string fe_ini_set(const std::string &text, const std::string &key, const std::string &value);

// Writes them. The file as it was before the first change stays beside it, as <file>.before_settings.
// false: nothing was changed
bool fe_ini_save(const std::string &file, const FeIniChanges &changes);

#endif
