// Downloads photos of the consoles, named after their folder in games/.
// usage: node make_systems.js <output folder>
// Source: Wikimedia Commons, photos by Evan-Amos. The licence of each one goes to LICENSE.txt.
const fs = require('fs'), path = require('path');
const API = 'https://commons.wikimedia.org/w/api.php?', HEAD = { 'User-Agent': 'console-photo-fetch/1.0' }, WIDTH = 960;
const PHOTOS = {
	'SNES-Mod1-Console-Set': ['SNES'], 'NES-Console-Set': ['NES'], 'N64-Console-Set': ['N64'], 'Virtual-Boy-Set': ['VirtualBoy'],
	'Game-Boy-FL': ['GAMEBOY', 'GAMEBOY2P', 'SGB'], 'Nintendo-Game-Boy-Color-FL': ['GBC'], 'Nintendo-Game-Boy-Advance-Purple-FL': ['GBA', 'GBA2P'],
	'Sega-Mega-Drive-JP-Mk1-Console-Set': ['MegaDrive'], 'Sega-Genesis-NA-Mk2-Console-Set': ['Genesis'], 'Sega-CD-Model2-Set': ['MegaCD'], 'Sega-Genesis-Model2-32X': ['S32X'],
	'Sega-Master-System-Set': ['SMS'], 'Sega-Game-Gear-WB': ['GameGear', 'GameGear2P'], 'Sega-Saturn-Console-Set-Mk1': ['Saturn'], 'PSX-Console-wController': ['PSX'],
	'Neo-Geo-AES-Console-Set': ['NEOGEO'], 'Neo-Geo-CD-TL-FL': ['NeoGeo-CD'], 'TurboGrafx16-Console-Set': ['TGFX16'], 'NEC-TurboGrafx-16-CD-FL': ['TGFX16-CD'],
	'Atari-2600-Wood-4Sw-Set': ['Atari2600'], 'Atari-5200-Console-Set': ['ATARI5200'], 'Atari-7800-Console-Set': ['ATARI7800'], 'Atari-130XE': ['ATARI800'], 'Atari-Lynx-I-Handheld': ['AtariLynx'], 'Atari-Jaguar-Console-Set': ['Jaguar'],
	'3DO-FZ1-Console-Set': ['3DO'], 'CD-i-910-Console-Set': ['CD-i'], 'Casio-PV1000-Console-Set': ['Casio_PV-1000'], 'Fairchild-Channel-F': ['ChannelF'], 'Vectrex-Console-Set': ['VECTREX'],
	'Intellivision-Console-Set': ['Intellivision'], 'Emerson-Arcadia-2001': ['Arcadia'], 'Magnavox-Odyssey-2-Console-Set': ['ODYSSEY2'], 'Commodore-64-Computer-FL': ['C64'], 'Commodore-128': ['C128'], 'ColecoVision-wController-L.jpg': ['Coleco'],
};
const wait = ms => new Promise(r => setTimeout(r, ms));
async function get(url)
{
	for (let n = 0; n < 4; n++)
	{
		const r = await fetch(url, { headers: HEAD });
		if (r.ok) return r;
		if (r.status !== 429) throw new Error(r.status + ' ' + url);
		await wait(1000 * Math.min(20, +r.headers.get('retry-after') || 5));
	}
	throw new Error('too many requests');
}
(async () => {
	const out = process.argv[2]; fs.mkdirSync(out, { recursive: true });
	const d = await (await get(API + new URLSearchParams({ action: 'query', format: 'json', titles: Object.keys(PHOTOS).map(n => 'File:' + n + (n.includes('.') ? '' : '.png')).join('|'), prop: 'imageinfo', iiprop: 'url|extmetadata', iiurlwidth: WIDTH, iiextmetadatafilter: 'LicenseShortName|LicenseUrl|Artist' }))).json();
	const credits = [];
	for (const p of Object.values(d.query.pages))
	{
		const file = p.title.slice(5), names = PHOTOS[file.replace(/ /g, '-').replace('.png', '')], i = p.imageinfo && p.imageinfo[0]; // a .jpg keeps its contents under the name .png
		if (!i || !names) { console.log('missing:', file); continue; }
		const m = i.extmetadata, by = (m.Artist ? m.Artist.value : '').replace(/<[^>]*>/g, '').trim();
		try {
			const b = Buffer.from(await (await get(i.thumburl)).arrayBuffer());
			for (const n of names) fs.writeFileSync(path.join(out, n + '.png'), b);
			credits.push(`${names.join(', ')}: ${by}, ${m.LicenseShortName.value}${m.LicenseUrl ? ' (' + m.LicenseUrl.value + ')' : ''}, ${i.descriptionurl}`);
			console.log(names.join(','), Math.round(b.length / 1024) + ' KB', 'colour type', b[25], m.LicenseShortName.value);
		} catch (e) { console.log('failed:', file, e.message); }
		await wait(300);
	}
	fs.writeFileSync(path.join(out, 'LICENSE.txt'), 'Photos from Wikimedia Commons, reduced in size, otherwise unchanged.\n\n' + credits.sort().join('\n') + '\n');
	console.log(credits.length, 'photos');
})();
