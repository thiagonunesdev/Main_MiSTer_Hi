// The letters and the logo of the installer's screen into the installer: node make_installer_art.js <folder of make_installer_art> <installer>
const fs = require('fs'), zlib = require('zlib'), [, , dir, to] = process.argv;
const sizes = ['16x32', '16x24', '12x24', '16x16', '8x16', '8x8'], from = '# LETTERS', end = '# END OF LETTERS';
const all = sizes.map(s => `${s}) cat <<'END'\n` + zlib.gzipSync(fs.readFileSync(`${dir}/${s}`), { level: 9 }).toString('base64').replace(/.{1,120}/g, '$&\n') + 'END\n;;\n').join('');
const t = fs.readFileSync(to, 'utf8'), a = t.indexOf(from), b = t.indexOf(end); if (a < 0 || b < 0) throw 'no place for them';
fs.writeFileSync(to, t.slice(0, a) + `${from}: made by frontend/tools/make_installer_art.cpp, the logo and a font for each size of a letter\nart() { case $1 in\n${all}esac; }\n` + t.slice(b));
