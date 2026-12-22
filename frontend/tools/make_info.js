// Builds the game information files of the frontend from the libretro database (CC BY-SA 4.0).
// usage: node make_info.js <folder with metadat/> <output folder>
// <folder>/<field>/<system>.dat -> <output>/<core>.txt, lines: name|year|publisher|developer|genre|players
const fs = require('fs'), path = require('path');
const systems = {
	SNES: 'Nintendo - Super Nintendo Entertainment System',
	MegaDrive: 'Sega - Mega Drive - Genesis',
	NES: 'Nintendo - Nintendo Entertainment System',
};
const fields = { releaseyear: 'releaseyear', publisher: 'publisher', developer: 'developer', genre: 'genre', maxusers: 'users' };
const [src, out] = process.argv.slice(2);
fs.mkdirSync(out, { recursive: true });
for (const [core, system] of Object.entries(systems)) {
	const games = new Map();
	Object.entries(fields).forEach(([dir, key], n) => {
		const file = path.join(src, dir, system + '.dat');
		if (!fs.existsSync(file)) return;
		const re = new RegExp('comment "([^\\n]*)"\\s+' + key + ' "?([^"\\n]*)"?', 'g');
		for (const m of fs.readFileSync(file, 'utf8').matchAll(re)) {
			if (!games.has(m[1])) games.set(m[1], ['', '', '', '', '']);
			games.get(m[1])[n] = m[2].replace(/\|/g, '/').trim();
		}
	});
	const lines = [...games].map(([k, v]) => [k.replace(/\|/g, '/'), ...v].join('|')).sort();
	fs.writeFileSync(path.join(out, core + '.txt'), lines.join('\n') + '\n');
	console.log(core, lines.length);
}
