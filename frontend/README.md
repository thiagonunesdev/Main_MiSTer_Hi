# MiSTer Hi (the `frontend` of the code)

Replaces the MiSTer menu on HDMI (CRTs are not supported yet),
both in the main menu and during games. The official `MiSTer` binary is not modified.

## Install

Users: run `dist/mister_hi_install_update.sh` on the MiSTer, see [dist/README.md](dist/README.md).

By hand, with a build of this branch (`make`, output `bin/MiSTer`):

1. Copy it to `/media/fat/frontend/MiSTer_Frontend`.
2. In `/media/fat/MiSTer.ini`, inside the `[MiSTer]` section, add `main=frontend/MiSTer_Frontend`.
3. Reboot.

Artwork: `/media/fat/covers/<core>/<file name>.png` (or `.jpg`), arcade in `covers/Mame/<setname>.png`.

## Release

`node tools/make_release.js <program> <folder with info/ and systems/> <output>` makes the contents
of the `db` branch: the files, `db.json` for the Downloader and `files.txt` for the installer.

## Turn off

Remove the `main=` line, or create an empty file `/media/fat/frontend/disabled`, and reboot.

## Main menu

Three tabs, turned with L and R: Systems (the folders of cores), Library (continue, favorites, search, filter,
random, lists) and MiSTer (screenshots, documents, scripts, settings). Entries on the left,
contents of the highlighted one on the right. The menu button hides the menu. Core names come from `names.txt`, the background from `menu.png`,
`menu.jpg` or a random file of `wallpapers/`. Lists of .mra files show artwork and information.

## During a game

The framebuffer replaces the picture of the core; the hardware cannot blend them. Menus of a
running game therefore stay on the stock OSD, over the live picture. Only the game browser is
drawn by the frontend: the same OSD window in the colour of the console, plus a box with the
artwork, name, maker, year, genre, players and region. The game behind is dimmed.

Resting on a file in a list of filters, gamma curves or shadow masks previews it. Nothing is
saved until it is selected, and leaving the list brings the previous one back.

While the list of games is open the running game is silent, and paused in the cores that have
the option "Pause when OSD is open". Its setting comes back when the list closes.

The change between the stock OSD and the frontend happens in the gap between two frames.

The browser follows the folder. In the folder of another console (`fe_systems.h`) it lists the
games of that console, and choosing one starts its core with it. `_Arcade` and the other folders
of cores work as in the main menu. A zip or a disc folder with a
single game opens at once.

**Screenshot** is the last entry of the menu of the core (and is in System too, for cores with a menu of their own). It saves the picture of the game, without the menu, in `screenshots/<core>/`.

## List of games

Left and right turn the page. Held, they jump from letter to letter.

## Game information

`/media/fat/frontend/info/<core>.txt`, made by `tools/make_info.js` from the libretro database
(https://github.com/libretro/libretro-database, CC BY-SA 4.0). Games and fields it lacks come from
Wikidata (CC0), fetched by `tools/wikidata.sh`: the same rule for every console. Region, version and languages
come from the file name; arcade games use their .mra file.

## Main menu entries
- **Continue**: the last game that was started, from any list. Kept in `frontend/last.txt`.
- **Search**: finds a game by any part of its name, on every console and in the arcade list.
  Start opens it from any list of games. A real keyboard works too.
- **Random game**: left and right draw another one, the confirm button starts it.

The names come from `games/<console>` and the top level of `_Arcade`. They are kept in
`frontend/library.txt`. The card is read again a few seconds after the main menu starts, at low
priority, never during a game.

## Consoles
The folders of cores list every core, with the number of its games on the card. A core with games
shows them first, and the game starts in the core that was chosen, also one from `_LLAPI`,
`_Consoles RA` or an older release. "Open without a game" starts the core alone. A core without
games starts at once. When a core has games in several folders (Game Boy and Game Boy Color), it
asks which. Cores are matched to folders by name, see `fe_systems.h`.

Search, Random game and Continue use the newest release in `_Console`; Continue goes back to
another core when the game was played there.

## Favorites
Y marks the game under the cursor with a star, Y again takes it out. A favorite is a file in
`_Favorites`: a .mgl for a console game, a copy of the .mra for an arcade game. The official
MiSTer can start them as well. Arcade games need a link `_Favorites/cores`, made when it is missing.
Folders inside `_Favorites` are never changed.

## Console photos

`/media/fat/frontend/systems/<folder in games>.png`, made by `tools/make_systems.js`: photos by
Evan-Amos from Wikimedia Commons, public domain or CC BY-SA 3.0; `LICENSE.txt` there has the
credits of each one. Shown on `..` and on the folders of the consoles; without a photo there is
only the name. Any PNG or JPEG with the same name can take their place, a white background
becomes transparent.

## How it works

Everything has the look of the MiSTer OSD: its font, its pixel size and its colours. The menu
logic stays in the official `menu.cpp`; the hooks copy what it shows into `FeState`.
Changes to official files are marked `FRONTEND HOOK`.

- `frontend.cpp`: bridge to MiSTer (state, framebuffer, threads)
- `fe_view.cpp`: draws the screens
- `fe_systems.h`: core and slot of each console, from the systems list of mrext
  (https://github.com/wizzomafizzo/mrext, GPL-3.0)
- `fe_info.cpp`: facts about a game
- `fe_crash.cpp`: starts MiSTer again after a crash and writes the reason to `crash.txt`
- `tools/fe_log.sh`: optional, not installed; started at boot, records the state of the system in `logs/`, to find out why
  a machine froze
- `fe_image.cpp`: image loading and scaling
- `tools/viewtest.cpp`: checks the drawing on a PC and renders the screens to PNG

Third party: stb (public domain / MIT).
