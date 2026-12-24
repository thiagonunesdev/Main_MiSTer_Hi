// Renders every screen to PNG and checks that partial redraws equal a full redraw.
// usage: viewtest <game.png> <cover.png> <wallpaper> <info.txt> <out prefix> <console.png>
#include "stb_image_write.h"
#include "../fe_view.h"
#include "../fe_info.h"
#include "../fe_text.h"
#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern unsigned char charfont[256][8];
static const char *games[] = { "Contra III - The Alien Wars (USA).sfc", "Cool Spot (USA)", "Sonic The Hedgehog 3 (USA) (Sonic Classic Collection) (Rev A)", "Desert Strike - Return to the Gulf (USA)", "Dig & Spike Volleyball (USA)", "Donkey Kong Country 2 - Diddy's Kong Quest (USA)", "Doom (USA)", "Dragon View (USA)", "Dragon's Lair (USA)" };
static const char *cores[] = { "Atari 2600", "Atari 7800", "ColecoVision", "Game Boy", "Game Boy Advance", "Master System", "Mega Drive / Genesis", "Neo Geo", "NES / Famicom", "PlayStation", "Super Nintendo", "Saturn", "TurboGrafx-16" };
static const char *roots[] = { "Arcade", "Computer", "Console", "Console (autoboot)", "Consoles RA", "DOS Games", "Favorites", "LLAPI", "Enhanced SNAC+LLAPI", "Utility" };
static void set(char *d, const char *s, size_t n) { snprintf(d, n, "%s", s); }
static void fill(FeState &s, const char **n, int count, int total, int sel, bool game)
{
	s.is_list = 1; s.total = total; s.selected = sel; s.extra = -1;
	s.first = std::max(0, std::min(sel - FE_ENTRIES / 2, total - FE_ENTRIES)); s.count = std::min(FE_ENTRIES, total - s.first);
	memset(s.entry, 0, sizeof(s.entry));
	for (int i = 0; i < s.count; i++)
	{
		int k = s.first + i;
		set(s.entry[i].name, n[k % count], 256); s.entry[i].game = game; s.entry[i].is_dir = k % 17 == 16;
		if (s.entry[i].is_dir) s.entry[i].game = 0; else if (!game) set(s.entry[i].tag, "25.03.14", 12);
	}
}
int main(int, char **v)
{
	int bad = 0;
	FeCover cov, dir, con; FeImage game, wall, bg;
	if (!fe_load_image(v[1], game) || !fe_load_image(v[2], cov.img) || !fe_load_image(v[3], wall) || !fe_load_image(v[6], con.img)) return 2;
	fe_trim(con.img);
	auto photo = std::make_shared<FeCover>(); photo->img = con.img;
	for (auto c : cores) dir.info.push_back(std::string(c) + "\t25.03.14");
	static FeOsdText osd, blank;
	auto line = [&](int r, const char *t, bool inv) { for (int i = 0; t[i] && i < 32; i++) for (int b = 0; b < 8; b++) osd[r][i * 8 + b] = charfont[(unsigned char)t[i]][b] ^ (inv ? 255 : 0); };
	line(2, "      Storage: SD card", 0); line(5, "  Remap keyboard            \x16", 1); line(6, "  Define joystick buttons   \x16", 0); line(7, "  Scripts                   \x16", 0);
	// page, output, how often the screen shows a pixel: video_mode 0 to 14, 21:9, 240 lines, and fb_size=2 at 1080
	const int modes[][5] = { {1920,1080,1920,1080,1}, {1280,720,1280,720,1}, {1280,720,1280,1440,2}, {720,480,720,480,1}, {640,240,1280,240,1}, {2560,810,2560,810,1},
		{1024,768,1024,768,1}, {720,576,720,576,1}, {1280,1024,1280,1024,1}, {800,600,800,600,1}, {640,480,640,480,1}, {1366,768,1366,768,1}, {1024,600,1024,600,1}, {960,720,1920,1440,1}, {1024,768,2048,1536,1}, {960,540,1920,1080,1} };
	for (auto &m : modes) // letters: whole pixels of the page for each dot, no wider than high, and room for the menus
	{
		fe_page(m[0], m[1], m[2], m[3], m[4]);
		int dot, line;
		fe_size(m[2], m[3], dot, line);
		const float shape = (m[3] <= 576 ? 4.f / 3 * m[3] / m[2] : (float)m[4]) * dot / line;
		if (dot % (m[2] / m[0]) || line % (m[3] / m[1])) { bad++; printf("uneven letters: %dx%d\n", m[2], m[3]); }
		if (shape < .4f || shape > 1.2f) { bad++; printf("shape of the letters %.2f: %dx%d\n", shape, m[2], m[3]); }
		if (m[2] / dot < 498 || m[3] / line < 230) { bad++; printf("no room, %d x %d: %dx%d\n", m[2] / dot, m[3] / line, m[2], m[3]); }
		if (getenv("VT_SIZES")) printf("%dx%d: page %dx%d, %d x %d dots, letters %.2f, menu %d%% x %d%%, small %d\n", m[2] * m[4], m[3], m[0], m[1], m[2] / dot, m[3] / line, shape, 45000 / (m[2] / dot), std::min(240, m[3] / line - 26) * 100 / (m[3] / line), fe_has_small(m[2], m[3]));
	}
	if (getenv("VT_SIZES")) return bad != 0;
	const char *names[] = { "root", "extra", "console", "arcade", "settings", "ingame", "idle", "hidden", "up", "folder", "letter", "continue", "random", "search", "searchgame", "consoles", "favorites", "noart", "options", "lists", "collect", "name", "filter", "shots", "whole", "playcollect", "playname", "docs", "window", "game", "playgame", "day" };
	const int screens = sizeof(names) / sizeof(*names);
	const bool pt = getenv("VT_PT"), shot_only = getenv("VT_STILL");
	fe_language_set(pt ? FE_PORTUGUESE : FE_ENGLISH);
	for (auto &m : modes)
	{
		if (getenv("VT_MODE") && m[2] * 10000 + m[3] != atoi(getenv("VT_MODE"))) continue;
		fe_page(m[0], m[1], m[2], m[3], m[4]);
		const int tries = &m - modes < 6 ? 100 : 30;
		FeView a(charfont);
		static unsigned ms; if (!shot_only) a.clock = [] { return ms; }; // things move, and are at rest in the end
		unsigned id = 0; int was = -1;
		for (int step = 0; step < tries + screens; step++)
		{
			const int scr = step < tries ? rand() % screens : step - tries; const bool shot = step >= tries;
			static FeState s; memset(&s, 0, sizeof(s));
			const bool play = scr == 5 || (scr > 7 && scr < 11) || scr == 14 || scr == 25 || scr == 26 || scr == 30;
			s.visible = scr != 7; s.menu_core = !play; s.size = 16; s.idle = scr == 6 ? 3 : 0; s.wallpaper = 1;
			set(s.core, play ? "SNES" : "MENU", 64); set(s.status, step & 1 ? " MiSTer \x1c\x04\x94  Dec 22 Tu 21:47:05" : " MiSTer \x1c    Dec 22 Tu 21:47:05", 64);
			if (rand() % 4 || shot) set(s.ip, "192.168.0.10", 24);
			s.stripes = shot ? !getenv("VT_PLAIN") : rand() % 2;
			s.top = shot ? !!getenv("VT_TOP") : rand() % 2; s.top_signs = shot ? !!getenv("VT_SIGNS") : rand() % 2;
			if (shot || rand() % 3) { set(s.space, shot ? "SD 5,1GB" : rand() % 2 ? "SD 1,8TB" : "USB 238GB", 16); s.space_low = shot ? !getenv("VT_ROOM") : rand() % 2; }
			for (auto r : roots) { s.root_num[s.root_count] = shot ? 1204 >> s.root_count : rand() % 3 * 40; set(s.root[s.root_count++], r, 48); }
			s.no_icons = shot ? scr == 1 : rand() % 4 == 0;
			s.smaller = shot ? getenv("VT_SMALL") ? atoi(getenv("VT_SMALL")) : 0 : rand() % 3;
			s.narrow = shot ? getenv("VT_NARROW") ? FE_WIDTHS - 1 : 2 : rand() % 8 ? s.narrow : rand() % FE_WIDTHS;
			s.clear = shot && getenv("VT_CLEAR") ? atoi(getenv("VT_CLEAR")) : shot ? scr == 1 ? 2 : scr == 11 ? 1 : scr == 0 ? 3 : 0 : rand() % 8 ? s.clear : rand() % FE_CLEARS;
			if (shot ? getenv("VT_NEWS") != nullptr : rand() % 3 == 0)
			{
				set(s.news.version, "1.0-beta8", 24); set(s.news.have, "1.0-beta7", 24);
				set(s.news.text, pt ? "Tela nova para o jogo do dia\nJogos de outro disco abrem mais depressa quando a lista é grande\nCorreções\n" : "New screen for the game of the day\nFixes\n", 1024);
			}
			s.extra_num[FE_LISTS] = 3; s.extra_num[FE_SHOTS] = 27;
			s.home = !play && scr != 4 && scr != 28 && scr != 6 && scr != 7; FeSide side; side.pending = !shot && rand() % 3 == 0;
			const int r = shot ? 2 : rand() % 9;
			if (scr < 2) { fill(s, roots, 10, 10, r, 0); for (int i = 0; i < 10; i++) s.entry[i].is_dir = 1; side.key = "?" + std::to_string(r); side.data = &dir; if (getenv("VT_FAV") && shot) { static FeCover fav; fav.info.clear(); int k = 0; for (auto *g : games) { std::string t = g; fav.info.push_back(t.substr(0, t.find(" (")) + "\t" + (k % 3 == 0 ? "SNES" : k % 3 == 1 ? "Arcade" : "MegaDrive")); k++; } side.data = &fav; for (int i = 0; i < s.root_count; i++) if (!strcmp(s.root[i], "_Favorites")) s.selected = i; } if (scr == 1) { s.extra = s.news.version[0] && (shot || r % 2) ? FE_NEWS : FE_SHOTS + r % 3; side.data = nullptr; side.key = ""; side.pending = false; } }
			else if (scr == 2) { set(s.path, "_Console", 256); fill(s, cores, 13, 30, r * 3, 0); for (int i = 0; i < s.count; i++) if (!s.entry[i].is_dir) set(s.entry[i].tag, i % 3 ? i % 2 ? "1012  25.03.14" : "81  25.03.14" : i % 4 ? "25.03.14" : "726          ", 24); }
			else if (scr == 3 || scr == 5)
			{
				set(s.path, scr == 3 ? "_Arcade" : "games/SNES", 256); fill(s, games, 9, shot ? 300 : 9, shot ? 119 : r, 1); s.games = 1;
				const char *n = games[(shot ? 119 : r) % 9]; side.key = n; cov.info = fe_game_info(n, v[4], ""); if (shot || r & 1) cov.info.push_back("Manual  press X"); side.data = rand() % 3 || shot ? &cov : nullptr; if (side.data) side.key += "+";
			}
			else if (scr == 12 && getenv("VT_FAV"))
			{
				fill(s, roots, 10, 10, 0, 0); for (int i = 0; i < 10; i++) s.entry[i].is_dir = 1;
				static FeCover fav; fav.info.clear();
				static const char *of[] = { "SNES", "Arcade", "MegaDrive", "PSX", "SNES", "NeoGeo", "GBA" };
				int k = 0; for (auto *g : games) { std::string n = g; fav.info.push_back(n.substr(0, n.find(" (")) + "\t" + of[k++ % 7]); }
				s.has_last = 1; s.extra = -1; s.selected = 6; side.key = "?fav"; side.data = &fav; side.pending = false;
			}
			else if (scr == 11 || scr == 12)
			{
				fill(s, roots, 10, 10, 0, 0); for (int i = 0; i < 10; i++) s.entry[i].is_dir = 1;
				s.has_last = 1; s.extra = scr == 11 ? FE_CONTINUE : FE_RANDOM;
				const char *n = games[r % 9]; set(s.card.name, n, 256); set(s.card.tag, "SNES", 12); s.card.game = 1; s.card.fav = r & 1;
				side.key = std::string("c") + n; cov.info = fe_game_info(n, v[4], ""); side.data = &cov;
				if (scr == 11)
				{
					// the last game: screen and cover, only the cover, only the photo of the console, the screen alone; the words come first
					static FeCover last[5];
					if (!last[0].img.ok())
					{
						last[0].img = game; last[0].front = std::make_shared<FeCover>(); last[0].front->img = cov.img;
						if (getenv("VT_SCREEN")) { fe_load_image(getenv("VT_SCREEN"), last[0].img); fe_load_image(getenv("VT_COVER"), last[0].front->img); }
						last[1].img = cov.img; last[1].box = true; last[2].stand = photo; last[3].img = game;
						for (auto &l : last) { l.deep = true; l.info = { "Played  12h 40min", "Last    22 Dez 2026" }; }
						last[3].info.clear();
					}
					const int k = shot ? getenv("VT_LAST") ? atoi(getenv("VT_LAST")) : 0 : rand() % 5;
					side.key = "+" + std::to_string(k); side.data = &last[k];
					if (rand() % 2) a.prepare_scene(last[k]);
				}
			}
			else if (scr == 27)
			{
				static const char *docs[] = { "..", "3DO", "Amiga", "Game Boy manual", "gamers_78", "Readme" };
				fill(s, docs, 6, 6, r % 6, 0); set(s.path, "docs", 256); s.tool = FE_DOCS;
				for (int i = 0; i < 6; i++) { s.entry[i].is_dir = i < 3; s.entry[i].up = !i; set(s.entry[i].tag, i < 3 ? "" : i == 5 ? "TXT" : "PDF", 24); }
				side.data = nullptr; side.key = "";
			}
			else if (scr == 28 || scr == 4) { s.extra = scr == 4 ? FE_SETTINGS : FE_RECENT; s.row_at = 5; set(s.title, scr == 4 ? "Define buttons" : "Recent Cores", 32); side.data = nullptr; side.key = ""; }
			else if (scr > 17)
			{
				static const char *opt[][2] = { { "Language", "English" }, { "Show the IP address", "On" }, { "Start in", "Main menu" }, { "Download pictures", "Game screen" } };
				static const char *own[] = { "Most played", "RPG", "PARA TERMINAR", "COM AMIGOS" };
				static const char *field[][2] = { { "Console", "Super Nintendo" }, { "Genre", "Role-playing" }, { "Year", "1990 to 1999" }, { "Players", "2 or more" }, { "Order", "Name" } };
				s.games = s.is_list = 1;
				set(s.path, tr(scr == 18 ? "MiSTer Hi" : scr == 19 ? "My lists" : scr == 22 ? "Filter" : scr == 23 || scr == 24 ? "Screenshots" : "Collections"), 256);
				s.page = scr < 21 || scr == 25; s.search = scr == 21 || scr == 26 ? FE_NAMING : scr == 22 ? FE_FILTERING : 0; s.kb = s.search ? scr == 22 ? r % 5 : shot ? FE_KB_SPACE : rand() % 41 : -1;
				if (s.kb == 37 || s.kb == 38) s.kb = 36;
				if (scr < 21 || scr == 25) fill(s, own, 4, 4, r % 4, 0);
				if (scr == 22 || scr == 23 || scr == 24) fill(s, games, 9, 36, r, 1);
				for (int i = 0; i < s.count; i++)
				{
					FeEntry &e = s.entry[i];
					e.is_dir = 0; set(e.tag, "SNES", 24);
					if (scr == 18) { set(e.name, tr(opt[i][0]), 256); set(e.tag, i ? tr(opt[i][1]) : fe_language_name(fe_language()), 24); }
					if (scr == 19) { if (!i) set(e.name, tr(own[0]), 256); set(e.tag, i ? "12" : "37", 24); }
					if (scr == 20 || scr == 25) { if (i == 3) { set(e.name, tr("New collection..."), 256); e.tag[0] = 0; } else { set(e.name, own[i + 1], 256); set(e.tag, i ? "[ ]" : "[X]", 24); } }
				}
				if (scr == 18) set(s.help, (std::string(tr("The cover or the screen of the game, from the libretro project as in RetroArch. It is fetched when the cursor stops on a game without a picture. Yours are never replaced. Never while you play.")) + (fe_language() ? "\n\n35 baixadas" : "\n\n35 downloaded")).c_str(), sizeof(s.help));
				if (scr == 19) set(s.help, (std::string("\tChrono Trigger (USA)\n\tFinal Fantasy III (USA) (Rev 1)\n\tSecret of Mana (USA)\n\n") + tr("X: delete the collection")).c_str(), sizeof(s.help));
				if (s.search == FE_NAMING) set(s.query, "COM AMIGOS", 28);
				if (scr == 22) for (int i = 0; i < 5; i++) { set(s.field[i].name, i ? tr(field[i][0]) : "Console", 16); set(s.field[i].value, tr(field[i][1]), 32); }
				if (scr == 20 || scr == 21 || scr > 24) { set(s.card.name, games[1], 256); s.card.game = 1; }
				s.shots = scr == 23 || scr == 24; s.full = scr == 24;
				if (scr == 22) set(s.hint, tr("X: clear  Y: this row"), 40);
				s.asking = s.shots && s.full;
				if (s.shots) set(s.hint, tr(s.asking ? "Delete? X: yes  B: no" : "X: delete"), 40);
				side.key = scr < 20 ? "" : "z" + std::to_string(r); cov.info = fe_game_info(games[1], v[4], ""); cov.info.push_back("Played  12 h 5 min"); cov.info.push_back("Last    21 " + std::string(tr("Dec")) + " 2026");
				static FeCover pic; if (!pic.img.ok()) pic.img = game; pic.info = { "System  SNES", "Date    2026-12-21 18:07" };
				side.data = scr < 20 ? nullptr : s.shots ? &pic : &cov;
				if (scr < 20) side.pending = false;
			}
			else if (scr > 12)
			{
				static const char *tags[] = { "SNES", "MegaDrive", "GAMEBOY2P" };
				static const char *names[] = { "Open without a game", "Game Boy", "Game Boy Color" };
				s.search = scr == 13 || scr == 14; s.kb = s.search && r % 3 != 1 ? (shot && getenv("VT_SPACE")) || r == 11 ? FE_KB_SPACE : r * 4 : -1; set(s.query, s.search ? "DRAG" : "", 28);
				set(s.path, s.search ? "Search" : scr == 15 ? "Gameboy" : "_Favorites", 256);
				if (scr == 15) fill(s, names, 3, 3, r % 3, 0); else fill(s, games, 9, 36, r, 1);
				s.games = 1; s.lead = scr == 15 ? s.total : scr == 16 ? 1 : 0;
				for (int i = 0; i < s.count; i++)
				{
					FeEntry &e = s.entry[i];
					e.is_dir = scr == 15 && i; e.game = scr != 15;
					set(e.tag, scr == 15 ? i ? "728" : "" : tags[i % 3], 12);
					e.fav = scr == 16 || (scr != 15 && i % 4 == 1);
				}
				side.key = scr == 15 ? "!SNES" : "s" + std::to_string(r); cov.info = fe_game_info(s.entry[s.selected].name, v[4], "");
				side.data = scr == 15 ? &con : &cov;
				if (scr == 17) { static FeCover none; none.info = cov.info; none.stand = photo; side.data = &none; side.key = "n" + std::to_string(r); }
			}
			else if (scr > 7)
			{
				set(s.path, "games/SNES", 256); fill(s, games, 9, 728, scr == 8 ? 0 : 16, 1); s.games = 1;
				{
					s.rail = shot ? scr == 10 || getenv("VT_RAIL") ? 2 : 1 : s.games ? rand() % 3 : 0; s.rail_at = rand() % (FE_LETTERS + 1) - 1;
					for (int i = 0; i < FE_LETTERS; i++) s.rail_has[i] = rand() % 5 != 0;
					if (shot) { const FeEntry &e = s.entry[std::max(0, std::min(s.count - 1, s.selected - s.first))]; s.rail_at = isalpha((unsigned char)e.name[0]) ? toupper(e.name[0]) - 'A' + 1 : 0; s.rail_has[s.rail_at] = 1; }
				}
				if (scr == 8) { set(s.entry[0].name, "..", 256); s.entry[0].is_dir = s.entry[0].up = 1; s.entry[0].game = 0; set(s.entry[1].name, "Open without a game", 256); s.entry[1].game = 0; s.lead = 2; side.key = "!SNES"; side.data = rand() % 3 || shot ? &con : nullptr; if (side.data) side.key += "+"; }
			}
			if (scr == 18)
			{
				static const struct { const char *name, *value; int kind; } rows[FE_SETS][FE_ROWS] = {
					{ { "Global volume", "\6", FE_ROW_LEVEL }, { "Core volume", "\10\2", FE_ROW_LEVEL } },
					{ { "Colour of the menus", "Blue", 0 }, { "Opacity of the menu", "85%", 0 }, { "Size of the menu", "Normal", 0 }, { "Width of the menu", "90%", 0 }, { "Show icons", "Off", 0 }, { "Language", "English", 0 } },
					{ { "Style of the top", "Capsules", 0 }, { "Icons at the top", "On", 0 }, { "IP address", "On", 0 }, { "Free space", "On", 0 } },
					{ { "Start in", "Main menu", 0 }, { "Download pictures", "Game screen", 0 }, { "Games are on", "SD card", FE_ROW_TEXT } },
					{ { "Joypad buttons", "", 1 }, { "Keyboard", "", 1 }, { "Mouse buttons", "", 1 }, { "Forget the buttons", "", 1 } },
					{ { "SD card", "\142116 de 119 GB", FE_ROW_SPACE }, { "MiSTer.ini", "240p", 0 }, { "Information", "1920x1080 60 Hz", FE_ROW_TEXT }, { "Restart", "Only the menu", 0 } } };
				fill(s, roots, 10, 10, 0, 0);
				s.page = s.games = s.search = s.rail = 0; s.path[0] = 0; s.extra = FE_SETTINGS; set(s.version, "MiSTer Hi 1.0-beta5", 32);
				s.set_group = shot ? getenv("VT_GROUP") ? atoi(getenv("VT_GROUP")) : 1 : rand() % (FE_SETS + 2) - 2;
				if (s.set_group >= 0) for (auto &r : rows[s.set_group]) if (r.name) { auto &o = s.row[s.rows++]; set(o.name, tr(r.name), 32); set(o.value, r.kind == 1 || r.kind == 2 || r.kind == 3 ? r.value : tr(r.value), 24); o.kind = r.kind; }
				s.row_at = shot ? getenv("VT_LEFT") || s.set_group < 0 ? -1 : 0 : s.set_group < 0 ? -1 : rand() % (s.rows + 1) - 1;
				set(s.note, s.row_at < 0 ? "MiSTer 261222  OS 250402  2.6 GB" : tr("From the libretro project, when the cursor stops on a game without one"), 128);
				side.data = nullptr; side.key = ""; side.pending = false;
			}
			if (scr == 29 || scr == 30)
			{
				static const char *rows[] = { "Read the manual", "Collections", "Favorite" }, *tags[] = { "PDF", "", "[ ]" };
				const char *n = "Legend of Zelda, The - A Link to the Past (USA)";
				fill(s, roots, 3, 3, 0, 0); s.page = s.games = 1; s.lead = 3; set(s.path, tr("Options"), 256);
				for (int i = 0; i < 3; i++) { set(s.entry[i].name, tr(rows[i]), 256); set(s.entry[i].tag, tags[i], 24); }
				set(s.card.name, n, 256); set(s.card.tag, "SNES", 12); s.card.game = 1;
				memset(&s.day, 0, sizeof(s.day));
				s.page = 2; set(s.day.folder, "SNES", 24);
				if (shot || rand() % 4) s.day.stars = 5;
				if (shot ? !getenv("VT_NOTEXT") : rand() % 4)
				{
					const char *t = pt ? "Quando o mago Agahnim quebra o selo de um poder antigo, o jovem Link ouve o pedido de socorro da princesa Zelda e parte para o castelo. Entre o Mundo da Luz e o Mundo das Trevas, ele atravessa masmorras, encontra ferramentas e resolve enigmas para reunir os sete descendentes dos sábios." : "When the wizard Agahnim breaks the seal of an ancient power, young Link hears the plea of princess Zelda and sets out for the castle. Between the Light World and the Dark World he crosses dungeons, finds tools and solves puzzles to gather the seven descendants of the sages.";
					for (int i = shot ? 3 : 1 + rand() % 3; i--; ) { strcat(s.day.text, t); if (i) strcat(s.day.text, "\n"); }
					s.day.reading = shot ? 0 : rand() % 2; s.day.from = shot ? 0 : rand() % 40;
				}
				side.key = std::string("g") + n; cov.info = fe_game_info(n, v[4], ""); cov.info.push_back(std::string("Manual  ") + tr("press X")); if (getenv("VT_STORY") || !shot) cov.info.push_back("Story   X"); if (getenv("VT_STORY") && atoi(getenv("VT_STORY")) == 2) cov.info.erase(std::remove(cov.info.begin(), cov.info.end(), std::string("Manual  ") + tr("press X")), cov.info.end()); side.data = &cov;
			}
			if (scr == 31)
			{
				static const struct { const char *title, *folder, *genre, *text[2]; int players; } day[] = {
					{ "Chrono Trigger", "SNES", "Role-playing", { "A teleporter fails, and young Crono crosses time to save a mysterious girl. But the future he finds lies in ruins. From prehistory to the end of the world, gather heroes of every age and change the fate of the planet.", "Um teletransporte falha, e o jovem Crono atravessa o tempo para salvar uma garota misteriosa. Mas o futuro que ele encontra está em ruínas. Da pré-história ao fim do mundo, reúna heróis de todas as eras e mude o destino do planeta." }, 1 },
					{ "Castlevania: Symphony of the Night", "PSX", "Adventure", { "Dracula's castle has risen again, and this time his own son Alucard walks in to end it. Explore every hall, collect weapons, turn into a bat or a wolf. And when it seems over, look up.", "O castelo de Drácula ressurgiu, e desta vez é Alucard, seu próprio filho, quem entra para acabar com tudo. Explore cada salão, junte armas, vire morcego ou lobo. E quando parecer o fim, olhe para cima." }, 1 },
					{ "Donkey Kong Country 2", "MegaDrive", "Platform", { "Donkey Kong has been kidnapped by pirates! Diddy and Dixie climb masts, ride animals and cross haunted parks to bring him back. Music to remember forever, and secrets in every corner.", "Donkey Kong foi sequestrado por piratas! Diddy e Dixie sobem mastros, montam em bichos e cruzam parques assombrados para trazê-lo de volta. Música para lembrar a vida toda e segredos em cada canto." }, 2 } };
				fill(s, roots, 10, 10, 0, 0); for (int i = 0; i < 10; i++) s.entry[i].is_dir = 1;
				s.has_day = 1; s.extra = FE_DAY; s.search = s.page = s.games = 0; s.path[0] = 0;
				const auto &d = day[(shot ? getenv("VT_DAY") ? atoi(getenv("VT_DAY")) : 0 : rand()) % 3];
				if (shot || rand() % 5) { set(s.day.title, d.title, 80); set(s.day.folder, d.folder, 24); set(s.day.year, "1995", 8); set(s.day.genre, d.genre, 24); set(s.day.text, d.text[pt], sizeof(s.day.text)); s.day.players = d.players; s.day.stars = 4; if (shot ? !!getenv("VT_LONG") : rand() % 2) { for (int i = 0; i < 4; i++) { strcat(s.day.text, "\n"); strcat(s.day.text, d.text[pt]); } s.day.reading = shot ? 1 : rand() % 2; s.day.from = shot ? 2 : rand() % 60; } }
				static FeCover snap, high, none, both; if (!snap.img.ok()) { snap.img = game; snap.art = true; high.img = cov.img; high.box = true; none.stand = photo; both.img = game; both.front = std::make_shared<FeCover>(); both.front->img = cov.img; if (getenv("VT_SCREEN")) { fe_load_image(getenv("VT_SCREEN"), both.img); fe_load_image(getenv("VT_COVER"), both.front->img); } }
				const int k = shot ? getenv("VT_SCREEN") ? 3 : getenv("VT_DAY") ? atoi(getenv("VT_DAY")) : 0 : rand() % 4;
				side.data = k == 0 ? &snap : k == 1 ? &high : k == 2 ? &none : &both; side.key = "*" + std::to_string(k); s.getting = shot ? !!getenv("VT_GET") : rand() % 3 == 0;
				if (rand() % 2) a.prepare_scene(*side.data);
			}
			if (side.pending) side.data = nullptr;
			if (play != (was == 1) || was < 0)
			{
				if (play) fe_game_background(bg, m[0], m[1], &game, (int)((long long)m[3] * 4 / 3 * m[0] / m[2]), m[1]); else fe_scale(wall, bg, m[0], m[1]);
				id++; was = play;
			}
			std::vector<uint32_t> before = a.img.px;
			ms += rand() % 90; a.render(s, scr == 4 || scr == 28 ? osd : blank, bg, id, m[2], m[3], side);
			const bool loading = scr == 31 && s.getting;
			for (int n = 0; a.again_in && n < (loading ? rand() % 60 : 100); n++)
			{
				const std::vector<uint32_t> was_px = a.img.px;
				ms += a.again_in;
				a.render(s, scr == 4 || scr == 28 ? osd : blank, bg, id, m[2], m[3], side);
				std::vector<uint32_t> px = was_px;
				for (const FeRect &q : a.dirty) for (int y = std::max(0, q.y); y < std::min(m[1], q.y + q.h); y++) for (int x = std::max(0, q.x); x < std::min(m[0], q.x + q.w); x++) px[y * m[0] + x] = a.img.px[y * m[0] + x];
				if (px != a.img.px) { bad++; printf("not marked while moving: %s %dx%d\n", names[scr], m[2], m[3]); }
				a.dirty.assign(1, FeRect{ 0, 0, m[0], m[1] }); // the comparison below is with the first one
				if (n == 99) { bad++; printf("never at rest: %s\n", names[scr]); }
			}
			FeView f(charfont); f.render(s, scr == 4 || scr == 28 ? osd : blank, bg, id, m[2], m[3], side);
			// scroll position and the previous folder are kept on purpose while moving
			if (!side.pending && scr != 2 && scr != 3 && (scr < 11 || (scr == 31 && !s.getting && !s.day.from)) && !play && a.img.px != f.img.px) { bad++; printf("differs: %s %dx%d\n", names[scr], m[2], m[3]); }
			if (before.size() == a.img.px.size())
			{
				for (const FeRect &q : a.dirty) for (int y = std::max(0, q.y); y < std::min(m[1], q.y + q.h); y++) for (int x = std::max(0, q.x); x < std::min(m[0], q.x + q.w); x++) before[y * m[0] + x] = a.img.px[y * m[0] + x];
				if (before != a.img.px) { bad++; printf("not marked: %s %dx%d\n", names[scr], m[2], m[3]); }
			}
			if (!shot || scr == 6 || scr == 7) continue;
			std::vector<uint32_t> out = a.img.px;
			for (auto &p : out) p = 0xFF000000 | (p & 0xFF00) | (p >> 16 & 255) | (p & 255) << 16;
			stbi_write_png((std::string(v[5]) + names[scr] + "_" + std::to_string(m[2]) + "x" + std::to_string(m[3]) + (&m == modes + 15 ? "_half.png" : ".png")).c_str(), m[0], m[1], 4, out.data(), m[0] * 4);
		}
	}
	{
		// Arcade, then an entry without a list, then a folder that is still being read: nothing of Arcade
		FeView a(charfont), f(charfont);
		static FeState s; memset(&s, 0, sizeof(s));
		s.is_list = s.home = s.visible = s.menu_core = 1; s.extra = -1; s.root_count = 2; set(s.root[0], "_Arcade", 48); set(s.root[1], "_Favorites", 48);
		FeSide side; side.key = "a"; side.data = &dir; side.pending = false;
		fe_scale(wall, bg, 1920, 1080);
		a.render(s, blank, bg, 1, 1920, 1080, side);
		const std::vector<uint32_t> list = a.img.px;
		s.extra = FE_RECENT; side.key = ""; side.data = nullptr;
		a.render(s, blank, bg, 1, 1920, 1080, side);
		s.extra = -1; s.selected = 1; side.key = "b"; side.pending = true;
		a.render(s, blank, bg, 1, 1920, 1080, side); f.render(s, blank, bg, 1, 1920, 1080, side);
		if (a.img.px != f.img.px || a.img.px == list) { bad++; printf("an old list is shown\n"); }
	}
	printf("%d failures\n", bad);
	return bad != 0;
}
