// Builds the game information files of the frontend. One rule for all consoles: the libretro
// database (CC BY-SA 4.0) first; games and fields it lacks come from Wikidata (CC0).
// usage: node make_info.js <copy of libretro-database> <output folder> <d_neogeo.cpp of FBNeo> <output of wikidata.sh>
// Neo Geo: genre and players of each set are read from the driver list of FBNeo.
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
const same = { GAMEBOY2P: 'GAMEBOY', SGB: 'GAMEBOY', GBA2P: 'GBA', GameGear2P: 'GameGear', Genesis: 'MegaDrive' }; // other folders with the same games
const fields = { releaseyear: 'releaseyear', publisher: 'publisher', developer: 'developer', genre: 'genre', maxusers: 'users' };
const [src, out, fbneo, wikidata] = process.argv.slice(2);
fs.mkdirSync(out, { recursive: true });
const clean = s => (s || '').replace(/\|/g, '/').replace(/\s*\?{3,}/g, '').trim(); // "Sega ???": the team is not known

const all = new Map(); // folder -> games
function write(folder, games)
{
	const lines = [...games].filter(([, v]) => v.some(x => x)).map(([k, v]) => [clean(k), ...v.map(clean)].join('|')).sort();
	if (!lines.length) return console.log(folder, 'NOTHING FOUND');
	fs.writeFileSync(path.join(out, folder + '.txt'), lines.join('\n') + '\n');
}

// The same as title_key() of fe_info.cpp
function title(s)
{
	s = s.normalize('NFD').replace(/[\u0300-\u036f]/g, '').replace(/^(.*?), The(?![A-Za-z0-9])/, 'The $1');
	for (let last; last !== s;) { last = s; s = s.replace(/\([^()]*\)|\[[^[\]]*\]/g, ''); }
	return s.toLowerCase().replace(/[\x00-\x7f]/g, c => /[a-z0-9]/.test(c) ? c : '');
}

// Titles, and how many of them have each field
function count(games)
{
	const titles = new Map();
	for (const [name, v] of games) { const k = title(name), o = titles.get(k) || ['', '', '', '', '']; titles.set(k, o.map((x, i) => x || v[i])); }
	return titles;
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
	all.set(folder, games);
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
	all.set('PSX', games);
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
	const genres = [['RUNGUN', 'Shooter'], ['SCRFIGHT', "Beat'em up"], ['VSFIGHT', 'Fighting'], ['SHOOT', 'Shooter'], ['PLATFORM', 'Platform'], ['SPORTS', 'Sports'], ['RACING', 'Racing'],
		['CASINO|QUIZ|MAHJONG|CARD|BOARD', 'Board and cards'], ['BREAKOUT|BALLPADDLE|MAZE|PUZZLE', 'Puzzle'], ['PINBALL', 'Pinball'], ['STRATEGY', 'Strategy'], ['RPG', 'Role-playing'],
		['SIM', 'Simulation'], ['ADV', 'Adventure'], ['ACTION', 'Action'], ['MISC|MINIGAMES', 'Other']];
	for (const b of fs.readFileSync(fbneo, 'utf8').split(/^struct BurnDriver\w* BurnDrv\w+ = \{/m).slice(1)) {
		const s = [...b.slice(0, 900).matchAll(/"((?:[^"\\]|\\.)*)"|\bNULL\b/g)].map(m => (m[1] || '').replace(/\\0.*/, '')), g = b.match(/,\s*(\d+),\s*HARDWARE[^,]*,\s*(GBF_[A-Z_| ]+)/);
		if (!s[0] || !g || /GBF_BIOS/.test(g[2])) continue;
		const genre = (genres.find(([w]) => new RegExp(w).test(g[2])) || [])[1] || '', year = (s[4].match(/^(19|20)\d\d/) || [''])[0];
		for (const name of [s[0], s[5]]) {
			const v = games.get(name) || [year, s[7] || '', '', '', ''];
			games.set(name, [v[0], v[1], v[2], genre, g[1]]);
		}
	}
	// Names of older or other collections
	const also = { brningfh: 'burningf', brningfp: 'burningf', brnngfpa: 'burningf', fghtfeva: 'fightfev', ftfurspa: 'fatfursp', irnclado: 'ironclad', lstbladh: 'lastblad', pbbblenb: 'pbobblen', rbffspck: 'rbffspec', roboarma: 'roboarmy',
		scbrawlh: 'socbrawl', shcktroa: 'shocktro', smsh5sph: 'samsh5sp', smsho2k2: 'samsho2', tphuntrh: 'tophuntr', tws96: 'twsoc96', 'Fatal Fury HBMame': 'fatfury1', 'King of Fighters 94 HBHame': 'kof94',
		'King of Fighters 95 HBHame': 'kof95', 'King of Fighters 96 HBHame': 'kof96', 'Metal Slug HBMame': 'mslug', 'Metal Slug 2 HBMame': 'mslug2', 'Samurai Shodown I-IV HBMame': 'samsho' };
	for (const [name, set] of Object.entries(also)) if (games.has(set) && !(games.get(name) || [])[3]) games.set(name, games.get(set));
	all.set('NEOGEO', games);
}
// What is missing. The year is that of the version for the console; without it, the first one of
// the game, unless the console did not exist yet
const first = { '3DO': 1993, ATARI5200: 1982, ATARI7800: 1986, AVision: 1982, Arcadia: 1982, Astrocade: 1977, Atari2600: 1977, AtariLynx: 1989, 'CD-i': 1990, 'Casio_PV-1000': 1983, ChannelF: 1976, Coleco: 1982, CreatiVision: 1981,
	GAMEBOY: 1989, GBA: 2001, GBC: 1998, Gamate: 1990, GameGear: 1990, GameNWatch: 1980, Intellivision: 1979, Jaguar: 1993, MegaCD: 1991, MegaDrive: 1988, MegaDuck: 1993, N64: 1996, NEOGEO: 1990, NES: 1983, 'NeoGeo-CD': 1994, ODYSSEY2: 1978, PSX: 1994,
	PokemonMini: 2001, S32X: 1994, SMS: 1985, SNES: 1990, Saturn: 1994, SuperVision: 1992, TGFX16: 1987, 'TGFX16-CD': 1988, VC4000: 1978, VECTREX: 1982, WonderSwan: 1999, WonderSwanColor: 2000 };
const kinds = [[/shoot|run and gun/, 'Shooter'], [/fighting/, 'Fighting'], [/beat/, "Beat'em up"], [/racing|driving/, 'Racing'], [/role-playing/, 'Role-playing'], [/platform/, 'Platform'], [/puzzle/, 'Puzzle'],
	[/pinball/, 'Pinball'], [/sport|football|soccer|golf|baseball|basketball|hockey|tennis|wrestling|boxing/, 'Sports'], [/strategy|tactic/, 'Strategy'], [/simulat/, 'Simulation'], [/adventure|visual novel|horror|interactive|full motion/, 'Adventure'], [/action|hack and slash|maze/, 'Action']];
const kind = list => (list.map(g => kinds.find(([k]) => k.test(g.toLowerCase()))).find(k => k) || [])[1] || '';
for (const folder of wikidata ? Object.keys(first) : []) {
	const file = path.join(wikidata, folder + '.csv'), items = new Map(), games = all.get(folder) || new Map(), had = count(games);
	if (!fs.existsSync(file)) { console.log(folder, 'no answer of Wikidata'); process.exitCode = 1; all.set(folder, games); continue; }
	for (const line of fs.readFileSync(file, 'utf8').split(/\r?\n/).slice(1)) {
		const m = line.match(/^([^,]*),([^,]*),(?:"((?:[^"]|"")*)"|(.*))$/);
		if (!m) continue;
		if (!items.has(m[1])) items.set(m[1], {});
		const of = items.get(m[1]);
		(of[m[2]] = of[m[2]] || new Set()).add(m[3] === undefined ? m[4] : m[3].replace(/""/g, '"'));
	}
	const rows = [...items].map(([, i]) => {
		const list = k => [...(i[k] || [])], least = l => l.length ? Math.min(...l.map(Number)) : 0;
		const one = l => l.length && l.length < 4 ? l[0] : ''; // more: those of all releases on all systems
		const here = least(list('year_here')), year = here || least(list('year')), most = Math.max(0, ...list('players').map(Number));
		return { names: list('name'), also: list('also'), v: [year && (here || year >= first[folder]) ? String(year) : '', one(list('publisher_here')) || one(list('publisher')), one(list('developer')), kind(list('genre')), most > 0 ? String(most) : ''] };
	}).sort((a, b) => b.v.filter(x => x).length - a.v.filter(x => x).length); // the one that knows most of two with the same name
	const known = count(games);
	for (const also of [false, true]) for (const { names, also: others, v } of rows) for (const n of also ? others : names) {
		const k = title(n), has = known.get(k);
		if (!k || (also && (has || k.length < 4))) continue; // another name may be the name of another game
		const add = v.map((x, i) => has && has[i] ? '' : x);
		if (!add.some(x => x)) continue;
		known.set(k, add.map((x, i) => x || (has ? has[i] : '')));
		const name = games.has(n) ? n + ' ()' : n; // the lines of libretro stay as they are
		if (!games.has(name)) games.set(name, add);
	}
	const share = t => [0, 1, 2, 3, 4].map(i => [...t.values()].filter(v => i === 1 ? v[1] || v[2] : v[i]).length);
	const a = share(had), b = share(known);
	console.log([folder, had.size + ' > ' + known.size, 'year ' + a[0] + ' > ' + b[0], 'maker ' + a[1] + ' > ' + b[1], 'genre ' + a[3] + ' > ' + b[3], 'players ' + a[4] + ' > ' + b[4]].join('\t'));
	all.set(folder, games);
}
// Games of an add-on are often listed under its console only
for (const [folder, from] of Object.entries({ 'NeoGeo-CD': 'NEOGEO', 'TGFX16-CD': 'TGFX16' })) {
	const games = all.get(folder) || new Map(), known = count(games);
	all.set(folder, games);
	for (const [n, v] of all.get(from) || []) if (!known.has(title(n)) && !games.has(n)) games.set(n, v);
}
for (const [folder, games] of all) write(folder, games);
for (const [to, from] of Object.entries(same)) fs.copyFileSync(path.join(out, from + '.txt'), path.join(out, to + '.txt'));
