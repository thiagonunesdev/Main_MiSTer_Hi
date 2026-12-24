// The logo of the bar on top, from the cat in fe_signs.h: node make_logo.js > ../fe_logo.h
// The mascot is MiSTer-kun by HeWhoisRed. Two sizes, so that a pixel of the drawing is a pixel of the usual screens
const fs = require('fs'), path = require('path');
const src = fs.readFileSync(path.join(__dirname, '../fe_signs.h'), 'utf8'), from = src.indexOf('// CAT');
const nib = src.slice(from + 6, src.indexOf('}', from)).match(/\d+/g).map(Number);
const N = 128, line = (x, y) => (x & 1 ? nib[(y * N + x) >> 1] & 15 : nib[(y * N + x) >> 1] >> 4) / 15;
// what is outside of the cat
const out = new Uint8Array(N * N), todo = [];
const visit = (x, y) => { if (x >= 0 && y >= 0 && x < N && y < N && !out[y * N + x] && line(x, y) < .5) { out[y * N + x] = 1; todo.push([x, y]); } };
for (let i = 0; i < N; i++) { visit(i, 0); visit(i, N - 1); visit(0, i); visit(N - 1, i); }
while (todo.length) { const [x, y] = todo.pop(); visit(x + 1, y); visit(x - 1, y); visit(x, y + 1); visit(x, y - 1); }
// and its outline: the lines that touch the outside
const rim = new Uint8Array(N * N);
for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) if (out[y * N + x] || !x || !y || x == N - 1 || y == N - 1) { if (line(x, y) >= .5 || out[y * N + x]) todo.push([x, y]); }
while (todo.length) { const [x, y] = todo.pop(); for (const [a, b] of [[x + 1, y], [x - 1, y], [x, y + 1], [x, y - 1]]) if (a >= 0 && b >= 0 && a < N && b < N && !out[b * N + a] && !rim[b * N + a] && line(a, b) >= .5) { rim[b * N + a] = 1; todo.push([a, b]); } }
const dark = (x, y) => out[y * N + x] ? 1 : rim[y * N + x] ? 0 : line(x, y);

const GLYPHS = { M: 'aa....aa aaa..aaa aaaaaaaa aa.aa.aa aa.aa.aa aa....aa aa....aa aa....aa aa....aa', i: 'aa aa .. aa aa aa aa aa aa', S: '.aaaaa. aa...aa aa..... aa..... .aaaaa. .....aa .....aa aa...aa .aaaaa.',
	T: 'aaaaaaaa aaaaaaaa ...aa... ...aa... ...aa... ...aa... ...aa... ...aa... ...aa...', e: '...... ...... ...... .aaaa. aa..aa aaaaaa aa.... aa..aa .aaaa.', r: '..... ..... ..... aa.aa aaaaa aaa.. aa... aa... aa...',
	H: 'aa...aa aa...aa aa...aa aa...aa aaaaaaa aaaaaaa aa...aa aa...aa aa...aa' };

function logo(W, H, draw)
{
	const px = new Float32Array(W * H);
	const box = (x, y, w, h, v = 1) => { for (let j = y; j < y + h; j++) for (let i = x; i < x + w; i++) px[j * W + i] = v; };
	const word = (t, x, y, k, v) => { for (const ch of t) { const g = GLYPHS[ch].split(' '); g.forEach((r, j) => [...r].forEach((c, i) => { if (c == 'a') box(x + i * k, y + j * k, k, k, v); })); x += (g[0].length + 1) * k; } return x; };
	const cat = (x, y, size, sharp) => { for (let j = 0; j < size; j++) for (let i = 0; i < size; i++) {
		let s = 0, n = 0; const f = N / size;
		for (let b = Math.floor(j * f); b < Math.min(N, (j + 1) * f); b++) for (let a = Math.floor(i * f); a < Math.min(N, (i + 1) * f); a++) { s += dark(a, b); n++; }
		px[(y + j) * W + x + i] = Math.max(0, Math.min(1, (s / n - .5) * sharp + .5)); } };
	draw(box, word, cat);
	let t = '';
	for (let y = 0; y < H; y++) { t += '\t'; for (let x = 0; x < W; x += 2) t += (Math.round(px[y * W + x] * 15) << 4 | (x + 1 < W ? Math.round(px[y * W + x + 1] * 15) : 0)) + ','; t += '\n'; }
	return t;
}
const large = [240, 48, (box, word, cat) => {
	for (let i = 0; i < 9; i++) { box(17 + i, i, 3, 1); box(37 - i, i, 3, 1); }
	box(0, 9, 56, 36); box(40, 12, 13, 30, 0); box(7, 45, 8, 3); box(41, 45, 8, 3); cat(5, 12, 30, 1.5);
	box(44, 16, 5, 5); box(44, 24, 5, 5); for (let i = 0; i < 3; i++) box(43, 32 + i * 3, 7, 1);
	const e = word('MiSTer', 66, 14, 3, 1); box(e + 5, 8, 42, 39); word('Hi', e + 11, 14, 3, 0); }];
const small = [156, 30, (box, word, cat) => {
	for (let i = 0; i < 6; i++) { box(11 + i, i, 2, 1); box(23 - i, i, 2, 1); }
	box(0, 6, 36, 22); box(26, 8, 8, 18, 0); box(5, 28, 5, 2); box(26, 28, 5, 2); cat(3, 7, 19, 1.6);
	box(28, 10, 4, 3); box(28, 15, 4, 3); for (let i = 0; i < 3; i++) box(28, 20 + i * 2, 4, 1);
	const e = word('MiSTer', 43, 8, 2, 1); box(e + 3, 4, 28, 26); word('Hi', e + 7, 8, 2, 0); }];
process.stdout.write('// Made by tools/make_logo.js: half a byte for each pixel, the darkest is 15\n#pragma once\n' + [['large', large], ['small', small]].map(([name, [w, h, f]]) =>
	`enum { LOGO_${name.toUpperCase()}_W = ${w}, LOGO_${name.toUpperCase()}_H = ${h} };\nstatic const unsigned char fe_logo_${name}[] =\n{\n${logo(w, h, f)}};\n`).join(''));
