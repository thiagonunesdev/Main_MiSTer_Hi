// The logo of the bar on top, from the cat in fe_signs.h: node make_logo.js > ../fe_logo.h
// The mascot is MiSTer-kun by HeWhoisRed. Six sizes, so that a pixel of the drawing is always a pixel of the page
const fs = require('fs'), path = require('path'), { fit } = require('./fit.js');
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
	let cat;
	draw(box, word, (x, y, n) => { cat = [x, y, n]; });
	return { w: W, h: H, cat, p: (x, y) => x < 0 || y < 0 || x >= W || y >= H ? 0 : Math.round(px[y * W + x] * 15) };
}
// The small one again with two thirds of its pixels, for dots of 1.4 pixels. Its letters by hand: lines of three pixels, two where they lie
const TWENTY = {
	M: '###.....### ###.....### ####...#### ########### ########### ###.###.### ###.###.### ###.###.### ###.....### ###.....### ###.....### ###.....###',
	i: '### ### ### ... ### ### ### ### ### ### ### ###',
	S: '.#######. ######### ###...### ###...... ########. .######## ......### ......### ......### ###...### ######### .#######.',
	T: '########### ########### ########### ....###.... ....###.... ....###.... ....###.... ....###.... ....###.... ....###.... ....###.... ....###....',
	e: '........ ........ ........ ........ .######. ######## ###..### ######## ######## ###..... ######## .######.',
	r: '....... ....... ....... ....... ###.### ####### #####.. ###.... ###.... ###.... ###.... ###....',
	H: '###...### ###...### ###...### ###...### ###...### ######### ######### ###...### ###...### ###...### ###...### ###...###' };
const TWENTYTHREE = { // and the one for dots of 1.6 pixels
	M: '###.......### ###.......### #####...##### ############# ############# ###..###..### ###..###..### ###..###..### ###.......### ###.......### ###.......### ###.......### ###.......### ###.......###',
	i: '### ### ### ... ### ### ### ### ### ### ### ### ### ###',
	S: '.##########. .##########. ###......### ###......... ###......... ###......... .##########. .##########. .........### .........### .........### ###......### .##########. .##########.',
	T: '############# ############# ############# .....###..... .....###..... .....###..... .....###..... .....###..... .....###..... .....###..... .....###..... .....###..... .....###..... .....###.....',
	e: '.......... .......... .......... .......... .########. .########. ###....### ########## ########## ###....... ###....... ###....### .########. .########.',
	r: '........ ........ ........ ........ ###..### ###..### ######## ######## #####... ###..... ###..... ###..... ###..... ###.....',
	H: '###.....### ###.....### ###.....### ###.....### ###.....### ###.....### ########### ########### ########### ########### ###.....### ###.....### ###.....### ###.....###' };
function by_hand(glyphs, gap, tall, w, h, tw, x0, y0, box_x, box_y)
{
	const o = Array.from({ length: h }, () => Array(w).fill(0));
	const word = (t, x, v) => { for (const c of t) { const g = glyphs[c].split(' '); if (g.length != tall) throw c + g.length; g.forEach((r, j) => [...r].forEach((d, i) => { if (d == '#') o[y0 + j][x + i] = v; })); x += g[0].length + gap; } };
	word('MiSTer', x0, 15);
	for (let j = box_y; j < h; j++) for (let i = box_x; i < w; i++) o[j][i] = 15;
	word('Hi', box_x + 3, 0);
	return { w, h, o, tw };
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
	const e = word('MiSTer', 43, 8, 2, 1); box(e + 3, 4, 28, 26); word('Hi', e + 7, 8, 2, 0); box(0, 5, 2, 1, 0); box(0, 28, 2, 2, 0); }];
// The three sizes between are the small one, its cells made 1, 1.5 and 2.5 pixels wide by hand
const L = logo(...large), M = logo(...small), X0 = 42, cw = 57;
const cell = (x, y) => M.p(X0 + x * 2, y * 2) > 7 ? 1 : 0;
const cols={1:Array(cw).fill(1),1.5:[0, 2,1,1,2,1,1,2,1, 2, 2,1, 2, 1,2,1,2,1,2,1, 2, 1,2,1,2,1,1,2,1, 2, 1,2,2,1,2,1, 2, 2,1,1,2,1, 1,2, 2,1,2,1,1,2,1,2,1,2,2,1,2],
 2.5:[0, 3,2,3,3,2,3,3,2, 3, 3,2, 3, 2,3,3,2,3,3,2, 3, 3,2,3,3,2,3,2,3, 3, 2,3,3,2,3,2, 3, 3,2,2,3,2, 2,3, 3,2,3,2,3,2,3,3,2,3,3,2,3]};
const rows={1:Array(13).fill(1),1.5:[2,1,2,1,1,2,2,2,1,1,2,1,2],2.5:[3,2,3,2,2,3,3,3,2,2,3,2,3]};
const sum=a=>a.reduce((x,y)=>x+y,0);
function make(u){const cs=cols[u].slice();cs[0]=0;const top2=Math.round(2*u),rs=rows[u],H=top2+sum(rs),s=H/48,TW=Math.round(57*s),gap=Math.round(4*u),W0=TW+gap+sum(cs),W1=W0+(W0&1);
 if(cs.length!=cw)throw u+' has '+cs.length+' columns, not '+cw;
 const o=Array.from({length:H},()=>Array(W1).fill(0)); let yy=top2;for(let r=0;r<13;r++)for(let q=0;q<rs[r];q++,yy++){let xx=TW+gap;for(let x=0;x<cw;x++)for(let z=0;z<cs[x];z++)o[yy][xx++]=cell(x,r+2)*15}
 return{w:W1,h:H,o,tw:TW}}
const whole = (m, tw) => ({ w: m.w, h: m.h, tw, o: Array.from({ length: m.h }, (_, y) => Array.from({ length: m.w }, (_, x) => m.p(x, y))) });
// The television with the cat is one drawing for all sizes: 56 x 48, each part put on whole pixels. On a page whose
// pixels are twice as wide as high it gets twice the lines, so nothing of it is lost
const whole_cat = Float64Array.from({ length: N * N }, (_, i) => dark(i % N, Math.floor(i / N)));
function lines(m, tall)
{
	const o = Array.from({ length: m.h * tall }, (_, y) => m.o[Math.floor(y / tall)].slice()), W = m.tw, H = m.h * tall;
	const X = v => Math.round(v * W / 56), Y = v => Math.round(v * H / 48), thick = v => Math.max(1, v);
	const box = (x, y, w, h, v) => { for (let j = Math.max(0, y); j < Math.min(H, y + h); j++) for (let i = Math.max(0, x); i < Math.min(W, x + w); i++) o[j][i] = v; };
	box(0, 0, W, H, 0);
	const top = Math.max(3 * tall, Y(9)), low = H - Math.max(tall, Y(3)), fx = thick(X(3)), fy = Math.max(tall, Y(3)), panel = W - fx - Math.max(4, X(13));
	const leg = thick(X(3)), reach = Math.round(top / tall), mid = X(28);
	for (let y = 0; y < top; y++) { const d = reach - 1 - Math.floor(y / tall); box(mid - leg + 1 - d - (leg > 1), y, leg, 1, 15); box(mid + d + (leg > 1), y, leg, 1, 15); }
	box(0, top, W, low - top, 15); box(panel, top + fy, W - fx - panel, low - top - 2 * fy, 0);
	const foot = Math.max(2, X(8)); box(X(7), low, foot, H - low, 15); box(W - X(7) - foot, low, foot, H - low, 15);
	// two knobs and the slits of the loudspeaker
	const pw = W - fx - panel, k = Math.max(2, X(5)) + ((pw - Math.max(2, X(5))) & 1 && X(5) < 4 ? (pw > 3 ? 1 : 0) : 0), kx = panel + Math.floor((pw - k) / 2), room = low - top - 2 * fy;
	const kn = Math.max(2 * tall, Y(5)), gap = thick(Y(3)), slit = tall > 1 ? 2 : 1, air = tall > 1 ? 2 : 1;
	let slits = 3; while (slits > 1 && 2 * kn + 2 * gap + slits * slit + (slits - 1) * air > room - 2) slits--;
	let y = top + fy + Math.floor((room - (2 * kn + 2 * gap + slits * slit + (slits - 1) * air)) / 2);
	for (let i = 0; i < 2; i++, y += kn + gap) box(kx, y, k, kn, 15);
	for (let i = 0; i < slits; i++, y += slit + air) box(kx, y, k, slit, 15);
	const n = Math.min(Math.floor(room / tall), panel - fx), cy = low - fy - n * tall, cx = Math.floor((panel - n + (fx > 1)) / 2);
	fit(whole_cat, N, n, n * tall, 3.2).forEach((r, j) => r.forEach((v, i) => { o[cy + j][cx + i] = Math.round(v * 15); }));
	return o;
}
const all = [make(1), by_hand(TWENTY, 1, 12, 106, 20, 24, 29, 5, 87, 2), by_hand(TWENTYTHREE, 2, 14, 128, 23, 27, 34, 6, 106, 3), whole(M, 36), make(2.5), whole(L, 56)];
let text = '// Made by tools/make_logo.js: half a byte for each pixel, the darkest is 15. The same logo in six sizes, each on whole pixels\n#pragma once\n';
for (const m of all) for (const tall of [1, 2]) text += `static const unsigned char fe_logo_${m.h}${tall > 1 ? '_tall' : ''}[] =\n{\n` + lines(m, tall).map(l => { let s = '\t'; for (let x = 0; x < m.w; x += 2) s += '0x' + (l[x] << 4 | l[x + 1]).toString(16).padStart(2, '0') + ','; return s + '\n'; }).join('') + '};\n';
process.stdout.write(text + `enum { FE_LOGOS = ${all.length} };\nstatic const struct { int w, h; const unsigned char *ink, *tall; } fe_logos[FE_LOGOS] = { ${all.map(m => `{ ${m.w}, ${m.h}, fe_logo_${m.h}, fe_logo_${m.h}_tall }`).join(', ')} };\n`);
