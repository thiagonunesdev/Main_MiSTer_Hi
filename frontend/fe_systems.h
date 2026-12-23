// How to start a game of each console: folder in games/, core, and the slot of the core that
// takes it. List from mrext (https://github.com/wizzomafizzo/mrext, GPL-3.0), slots as in the
// cores of December 2026. When a core has another slot, fe_slot() finds it by the kind of file.
#ifndef FE_SYSTEMS_H
#define FE_SYSTEMS_H

struct FeSystem
{
	const char *folder, *rbf, *setname;
	const char *ext;  // three letters each, at most four
	char type;        // f: file, s: disc or cartridge image
	int  index, delay;
};

static const FeSystem fe_systems[] =
{
	{ "3DO", "3DO", "", "CUECHD", 's', 0, 1 },
	{ "AVision", "AdventureVision", "", "BIN", 'f', 1, 1 },
	{ "Arcadia", "Arcadia", "", "BIN", 'f', 1, 1 },
	{ "Astrocade", "Astrocade", "", "BIN", 'f', 0, 1 },
	{ "Atari2600", "Atari7800", "Atari2600", "A26BIN", 'f', 1, 1 },
	{ "ATARI5200", "Atari5200", "", "CARA52BINROM", 'f', 1, 1 },
	{ "ATARI7800", "Atari7800", "", "A78BIN", 'f', 1, 1 },
	{ "AtariLynx", "AtariLynx", "", "LNX", 'f', 0, 1 },
	{ "Casio_PV-1000", "Casio_PV-1000", "", "BIN", 'f', 1, 1 },
	{ "CD-i", "CDi", "", "CUECHD", 's', 0, 1 },
	{ "ChannelF", "ChannelF", "", "ROMBIN", 'f', 0, 1 },
	{ "Coleco", "ColecoVision", "", "COLBINROM", 'f', 0, 1 },
	{ "CreatiVision", "CreatiVision", "", "ROMBIN", 'f', 1, 1 },
	{ "Gamate", "Gamate", "", "BIN", 'f', 1, 1 },
	{ "GAMEBOY", "Gameboy", "", "GB GBC", 'f', 1, 2 },
	{ "GBC", "Gameboy", "GBC", "GBC", 'f', 1, 2 },
	{ "GAMEBOY2P", "Gameboy2P", "", "GB GBC", 'f', 1, 2 },
	{ "MegaDuck", "Gameboy", "MegaDuck", "BIN", 'f', 1, 2 },
	{ "GameGear", "SMS", "GameGear", "GG ", 'f', 2, 1 },
	{ "GameNWatch", "GnW", "", "BIN", 'f', 1, 1 },
	{ "GBA", "GBA", "", "GBA", 'f', 0, 2 },
	{ "GBA2P", "GBA2P", "", "GBA", 'f', 0, 2 },
	{ "MegaDrive", "MegaDrive", "", "BINGENMD ", 'f', 1, 1 },
	{ "Genesis", "MegaDrive", "", "BINGENMD ", 'f', 1, 1 },
	{ "Intellivision", "Intellivision", "", "ROMINTBIN", 'f', 1, 1 },
	{ "Jaguar", "Jaguar", "", "JAGJ64ROMBIN", 'f', 1, 1 },
	{ "SMS", "SMS", "", "SMS", 'f', 1, 1 },
	{ "MegaCD", "MegaCD", "", "CUECHD", 's', 0, 1 },
	{ "NEOGEO", "NeoGeo", "", "NEO", 'f', 1, 1 },
	{ "NeoGeo-CD", "NeoGeo", "", "CUECHD", 's', 1, 1 },
	{ "NES", "NES", "", "NES", 'f', 0, 2 },
	{ "N64", "N64", "", "N64Z64", 'f', 1, 1 },
	{ "ODYSSEY2", "Odyssey2", "", "BIN", 'f', 1, 1 },
	{ "PocketChallengeV2", "WonderSwan", "PocketChallengeV2", "PC2", 'f', 1, 1 },
	{ "PokemonMini", "PokemonMini", "", "MIN", 'f', 1, 1 },
	{ "PSX", "PSX", "", "CUECHD", 's', 1, 1 },
	{ "S32X", "S32X", "", "32X", 'f', 0, 1 },
	{ "SGB", "SGB", "", "GB GBC", 'f', 1, 1 },
	{ "SuperVision", "SuperVision", "", "BINSV ", 'f', 1, 1 },
	{ "Saturn", "Saturn", "", "CUECHD", 's', 0, 1 },
	{ "SNES", "SNES", "", "SFCSMCBINBS ", 'f', 1, 2 },
	{ "TGFX16", "TurboGrafx16", "", "PCEBIN", 'f', 0, 1 },
	{ "TGFX16-CD", "TurboGrafx16", "", "CUECHD", 's', 0, 1 },
	{ "VC4000", "VC4000", "", "BIN", 'f', 0, 1 },
	{ "VECTREX", "Vectrex", "", "VECBINROM", 'f', 1, 1 },
	{ "WonderSwan", "WonderSwan", "", "WS ", 'f', 1, 1 },
	{ "WonderSwanColor", "WonderSwan", "WonderSwanColor", "WSC", 'f', 1, 1 },
};

#endif
