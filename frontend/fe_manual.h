// Manuals of games: PDF files with the name of the game, where the MiSTer looks for them,
// docs/<console>/Manuals, or in docs/<console>. Region and version need not be in the name.
#ifndef FE_MANUAL_H
#define FE_MANUAL_H

#include <string>

// folder: as in games, "Arcade" for the arcade. name: of the file of the game, without extension.
// Empty: there is none. Otherwise relative to root, like the paths of the games
std::string fe_manual(const std::string &root, const std::string &folder, const std::string &name);

#endif
