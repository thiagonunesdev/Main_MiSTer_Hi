// Builds the game information files of the frontend from the libretro database (CC BY-SA 4.0).
// usage: node make_info.js <copy of libretro-database> <output folder>
// metadat/<field>/<system>.dat -> <output>/<folder in games>.txt, lines: name|year|publisher|developer|genre|players
const fs = require('fs'), path = require('path');
const systems = {
	Arcadia: ['Emerson - Arcadia 2001'],
	Atari2600: ['Atari - 2600'],
	ATARI5200: ['Atari - 5200'],
	ATARI7800: ['Atari - 7800'],
	AtariLynx: ['Atari - Lynx'],
	AVision: ['Entex - Adventure Vision'],
	ChannelF: ['Fairchild - Channel F'],
	Coleco: ['Coleco - ColecoVision'],
	GAMEBOY: ['Nintendo - Game Boy', 'Nintendo - Game Boy Color'],
	GameGear: ['Sega - Game Gear'],
	GBA: ['Nintendo - Game Boy Advance'],
	GBC: ['Nintendo - Game Boy Color'],
	Intellivision: ['Mattel - Intellivision'],
	Jaguar: ['Atari - Jaguar'],
	MegaDrive: ['Sega - Mega Drive - Genesis'],
	N64: ['Nintendo - Nintendo 64'],
	NES: ['Nintendo - Nintendo Entertainment System'],
	ODYSSEY2: ['Magnavox - Odyssey 2', 'Magnavox - Odyssey2'],
	S32X: ['Sega - 32X'],
	SMS: ['Sega - Master System - Mark III'],
	SNES: ['Nintendo - Super Nintendo Entertainment System'],
	SuperVision: ['Watara - Supervision'],
	TGFX16: ['NEC - PC Engine - TurboGrafx 16', 'NEC - PC Engine SuperGrafx'],
	'TGFX16-CD': ['NEC - PC Engine CD - TurboGrafx-CD'],
	VECTREX: ['GCE - Vectrex'],
	WonderSwan: ['Bandai - WonderSwan'],
	WonderSwanColor: ['Bandai - WonderSwan Color'],
};
const same = { GAMEBOY2P: 'GAMEBOY', SGB: 'GAMEBOY', GBA2P: 'GBA', Genesis: 'MegaDrive' }; // other folders with the same games
const fields = { releaseyear: 'releaseyear', publisher: 'publisher', developer: 'developer', genre: 'genre', maxusers: 'users' };
const [src, out] = process.argv.slice(2);
fs.mkdirSync(out, { recursive: true });
const clean = s => (s || '').replace(/\|/g, '/').trim();

function write(folder, games)
{
	const lines = [...games].filter(([, v]) => v.some(x => x)).map(([k, v]) => [clean(k), ...v.map(clean)].join('|')).sort();
	if (!lines.length) return console.log(folder, 'NOTHING FOUND');
	fs.writeFileSync(path.join(out, folder + '.txt'), lines.join('\n') + '\n');
	console.log(folder, lines.length);
}

// One file for each field
for (const [folder, names] of Object.entries(systems)) {
	const games = new Map();
	for (const system of names) Object.entries(fields).forEach(([dir, key], n) => {
		const file = path.join(src, 'metadat', dir, system + '.dat');
		if (!fs.existsSync(file)) return;
		const re = new RegExp('comment "([^\\n]*)"\\s+' + key + ' "?([^"\\n]*)"?', 'g');
		for (const m of fs.readFileSync(file, 'utf8').matchAll(re)) {
			if (!games.has(m[1])) games.set(m[1], ['', '', '', '', '']);
			if (!games.get(m[1])[n]) games.get(m[1])[n] = m[2];
		}
	});
	write(folder, games);
}

// One file with everything
const blocks = file => fs.readFileSync(path.join(src, file), 'utf8').split(/^game \(/m).slice(1);
const get = (b, key) => (b.match(new RegExp('^\\s*' + key + ' "?([^"\\n]*)"?', 'm')) || [])[1] || '';
{
	const games = new Map();
	for (const b of blocks('metadat/Sony - PlayStation.dat')) {
		const file = b.match(/name "([^"\n]*)\.(cue|bin|chd|iso)"/);
		games.set(file ? file[1] : get(b, 'name'), Object.values(fields).map(k => get(b, k)));
	}
	write('PSX', games);
}
{ // games/NEOGEO has the short names of the arcade games, "mslug2"
	const neo = new Set([...fs.readFileSync(path.join(src, 'dat/SNK - Neo Geo.dat'), 'utf8').matchAll(/name "(\w+)\.neo"/g)].map(m => m[1])), games = new Map();
	for (const b of blocks('metadat/mame/MAME.dat')) {
		const set = (b.match(/rom \( name (\w+)\.zip/) || [])[1];
		if (!neo.has(set)) continue;
		const v = [get(b, 'year'), get(b, 'developer'), '', '', ''];
		games.set(set, v);
		if (!games.has(get(b, 'name'))) games.set(get(b, 'name'), v);
	}
	write('NEOGEO', games);
}
for (const [to, from] of Object.entries(same)) fs.copyFileSync(path.join(out, from + '.txt'), path.join(out, to + '.txt'));
