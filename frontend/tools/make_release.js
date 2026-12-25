// Makes the contents of the "db" branch, which the installer and the MiSTer Downloader read.
// usage: node make_release.js <MiSTer_Frontend> <folder with info/ and systems/> <output folder> <program of the community tab>
const fs = require('fs'), path = require('path'), crypto = require('crypto');
const id = 'thiagonunesdev/Main_MiSTer_Hi', url = `https://raw.githubusercontent.com/${id}/db/`;
const [program, assets, out, community] = process.argv.slice(2);
const dist = path.join(__dirname, '..', 'dist'), root = path.join(out, 'files');
const md5 = b => crypto.createHash('md5').update(b).digest('hex');
const text = f => Buffer.from(fs.readFileSync(f, 'utf8').replace(/\r\n/g, '\n')); // a Windows checkout has CRLF
const put = (name, data) => {
	const f = path.join(out, name);
	fs.mkdirSync(path.dirname(f), { recursive: true });
	fs.writeFileSync(f, data);
};
fs.rmSync(root, { recursive: true, force: true });
put('files/frontend/MiSTer_Frontend', fs.readFileSync(program));
for (const d of ['info', 'systems'])
	for (const f of fs.readdirSync(path.join(assets, d)))
		put(`files/frontend/${d}/${f}`, f.endsWith('.txt') ? text(path.join(assets, d, f)) : fs.readFileSync(path.join(assets, d, f)));
put('files/frontend/info/day.txt', text(path.join(dist, 'day.txt'))); // the game of the day
put('files/frontend/info/day_more.txt', text(path.join(dist, 'day_more.txt'))); // more of them, with the texts about games
for (const f of fs.readdirSync(path.join(dist, 'stories'))) put('files/frontend/stories/' + f, text(path.join(dist, 'stories', f)));
put('files/frontend/core_colour.dat', fs.readFileSync(path.join(dist, 'core_colour.dat'))); // where the colour of the menu is in a core
put('files/frontend/licences.txt', text(path.join(dist, 'licences.txt')));
if (community) put('files/frontend/community/community', fs.readFileSync(community)); // a program of its own, not made from this source
for (const f of ['mister_hi_install_update.sh', 'mister_hi_uninstall.sh']) put('files/Scripts/' + f, text(path.join(dist, f)));
// also under its first name, for links that are already out there
for (const n of ['mister_hi_install_update.sh', 'mister_hi_install.sh']) put(n, text(path.join(dist, 'mister_hi_install_update.sh')));
// what the menu of an older version tells: the version, then what has changed, in English and Portuguese
const version = fs.readFileSync(path.join(__dirname, '..', 'frontend.h'), 'utf8').match(/FE_VERSION "([^"]+)"/)[1];
const news = text(path.join(dist, 'whats_new.txt')).toString();
if (news.split('\n')[0] !== version) throw 'whats_new.txt is not about ' + version;
put('version.txt', news);
put('README.md', text(path.join(dist, 'README.md')));

const list = fs.readdirSync(root, { recursive: true, withFileTypes: true }).filter(e => e.isFile())
	.map(e => path.relative(root, path.join(e.parentPath || e.path, e.name)).replace(/\\/g, '/')).sort();
put('files/frontend/files.txt', list.map(f => md5(fs.readFileSync(path.join(root, f))) + '  ' + f + '\n').join(''));
list.push('frontend/files.txt');
const files = {}, folders = {};
for (const f of list.sort()) {
	const b = fs.readFileSync(path.join(root, f));
	files[f] = { hash: md5(b), size: b.length };
	if (f === 'frontend/MiSTer_Frontend') files[f].reboot = true;
	for (let d = path.posix.dirname(f); d !== '.'; d = path.posix.dirname(d)) folders[d] = {};
}
put('db.json', JSON.stringify({ v: 1, db_id: id, timestamp: Math.floor(Date.now() / 1000), base_files_url: url + 'files/', files, folders }, null, 1) + '\n');
put('.gitattributes', '* -text\n');
console.log(list.length, 'files');
