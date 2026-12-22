// Renders every screen to PNG and checks that partial redraws equal a full redraw.
// usage: viewtest <game.png> <cover.png> <wallpaper> <info.txt> <out prefix> <console.png>
#include "stb_image_write.h"
#include "../fe_view.h"
#include "../fe_info.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern unsigned char charfont[256][8];
static const char *games[] = { "Contra III - The Alien Wars (USA).sfc", "Cool Spot (USA)", "Sonic The Hedgehog 3 (USA) (Sonic Classic Collection) (Rev A)", "Desert Strike - Return to the Gulf (USA)", "Dig & Spike Volleyball (USA)", "Donkey Kong Country 2 - Diddy's Kong Quest (USA)", "Doom (USA)", "Dragon View (USA)", "Dragon's Lair (USA)" };
static const char *cores[] = { "Atari 2600", "Atari 7800", "ColecoVision", "Game Boy", "Game Boy Advance", "Master System", "Mega Drive / Genesis", "Neo Geo", "NES / Famicom", "PlayStation", "Super Nintendo", "Saturn", "TurboGrafx-16" };
static const char *roots[] = { "Arcade", "Computer", "Console", "Console (autoboot)", "Consoles RA", "DOS Games", "Favorites", "LLAPI", "Other", "Utility" };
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
	const int modes[][4] = { {1920,1080,1920,1080}, {1280,720,1280,720}, {1280,720,2560,1440}, {720,480,720,480}, {640,240,1280,240} };
	const char *names[] = { "root", "extra", "console", "arcade", "settings", "ingame", "idle", "hidden", "up", "folder", "letter", "continue", "random", "search", "searchgame", "consoles", "favorites", "noart" };
	for (auto &m : modes)
	{
		FeView a(charfont);
		unsigned id = 0; int was = -1;
		for (int step = 0; step < 98; step++)
		{
			const int scr = step < 80 ? rand() % 18 : step - 80; const bool shot = step >= 80;
			static FeState s; memset(&s, 0, sizeof(s));
			const bool play = scr == 5 || (scr > 7 && scr < 11) || scr == 14;
			s.visible = scr != 7; s.menu_core = !play; s.size = 16; s.idle = scr == 6 ? 3 : 0; s.wallpaper = 1;
			set(s.core, play ? "SNES" : "MENU", 64); set(s.status, step & 1 ? " MiSTer \x1c\x04\x94  Dec 22 Tu 21:47:05" : " MiSTer \x1c    Dec 22 Tu 21:47:05", 64);
			if (rand() % 4 || shot) set(s.ip, "192.168.0.10", 24);
			for (auto r : roots) set(s.root[s.root_count++], r, 48);
			s.home = !play && scr != 4 && scr != 6 && scr != 7; FeSide side; side.pending = !shot && rand() % 3 == 0;
			const int r = shot ? 2 : rand() % 9;
			if (scr < 2) { fill(s, roots, 10, 10, r, 0); for (int i = 0; i < 10; i++) s.entry[i].is_dir = 1; side.key = "?" + std::to_string(r); side.data = &dir; if (scr == 1) { s.extra = FE_RECENT + r % 3; side.data = nullptr; side.key = ""; side.pending = false; } }
			else if (scr == 2) { set(s.path, "_Console", 256); fill(s, cores, 13, 30, r * 3, 0); for (int i = 0; i < s.count; i++) if (!s.entry[i].is_dir) set(s.entry[i].tag, i % 3 ? i % 2 ? "1012  25.03.14" : "81  25.03.14" : i % 4 ? "25.03.14" : "726          ", 24); }
			else if (scr == 3 || scr == 5)
			{
				set(s.path, scr == 3 ? "_Arcade" : "games/SNES", 256); fill(s, games, 9, shot ? 300 : 9, shot ? 119 : r, 1); s.games = 1;
				const char *n = games[(shot ? 119 : r) % 9]; side.key = n; cov.info = fe_game_info(n, v[4], ""); side.data = rand() % 3 || shot ? &cov : nullptr; if (side.data) side.key += "+";
			}
			else if (scr == 11 || scr == 12)
			{
				fill(s, roots, 10, 10, 0, 0); for (int i = 0; i < 10; i++) s.entry[i].is_dir = 1;
				s.has_last = 1; s.extra = scr == 11 ? FE_CONTINUE : FE_RANDOM;
				const char *n = games[r % 9]; set(s.card.name, n, 256); set(s.card.tag, "SNES", 12); s.card.game = 1; s.card.fav = r & 1;
				side.key = std::string("c") + n; cov.info = fe_game_info(n, v[4], ""); side.data = &cov;
			}
			else if (scr > 12)
			{
				static const char *tags[] = { "SNES", "MegaDrive", "GAMEBOY2P" };
				static const char *names[] = { "Open without a game", "Game Boy", "Game Boy Color" };
				s.search = scr == 13 || scr == 14; s.kb = s.search && r % 3 != 1 ? r * 4 : -1; set(s.query, s.search ? "DRAG" : "", 28);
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
				if (scr == 10) s.letter = shot ? 'D' : r & 1 ? '#' : 0;
				if (scr == 8) { set(s.entry[0].name, "..", 256); s.entry[0].is_dir = s.entry[0].up = 1; s.entry[0].game = 0; set(s.entry[1].name, "Open without a game", 256); s.entry[1].game = 0; s.lead = 2; side.key = "!SNES"; side.data = rand() % 3 || shot ? &con : nullptr; if (side.data) side.key += "+"; }
			}
			if (side.pending) side.data = nullptr;
			if (play != (was == 1) || was < 0)
			{
				if (play) fe_game_background(bg, m[0], m[1], &game, (int)((long long)m[3] * 4 / 3 * m[0] / m[2]), m[1]); else fe_scale(wall, bg, m[0], m[1]);
				id++; was = play;
			}
			std::vector<uint32_t> before = a.img.px;
			a.render(s, scr == 4 ? osd : blank, bg, id, m[2], m[3], side);
			FeView f(charfont); f.render(s, scr == 4 ? osd : blank, bg, id, m[2], m[3], side);
			// scroll position and the previous folder are kept on purpose while moving
			if (!side.pending && scr != 2 && scr != 3 && scr < 11 && !play && a.img.px != f.img.px) { bad++; printf("differs: %s %dx%d\n", names[scr], m[2], m[3]); }
			if (before.size() == a.img.px.size())
			{
				for (const FeRect &q : a.dirty) for (int y = std::max(0, q.y); y < std::min(m[1], q.y + q.h); y++) for (int x = std::max(0, q.x); x < std::min(m[0], q.x + q.w); x++) before[y * m[0] + x] = a.img.px[y * m[0] + x];
				if (before != a.img.px) { bad++; printf("not marked: %s %dx%d\n", names[scr], m[2], m[3]); }
			}
			if (!shot || scr == 6 || scr == 7) continue;
			std::vector<uint32_t> out = a.img.px;
			for (auto &p : out) p = 0xFF000000 | (p & 0xFF00) | (p >> 16 & 255) | (p & 255) << 16;
			stbi_write_png((std::string(v[5]) + names[scr] + "_" + std::to_string(m[2]) + "x" + std::to_string(m[3]) + ".png").c_str(), m[0], m[1], 4, out.data(), m[0] * 4);
		}
	}
	printf("%d failures\n", bad);
	return bad != 0;
}
