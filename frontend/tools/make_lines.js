// The signs of the menu as lines: node make_lines.js > ../fe_lines.h
// signs.html is the only place where they are drawn. A new sign: add it there and to NAMES, in the same order.
// fe_draw.cpp draws them in any size, for any screen
const fs = require('fs'), path = require('path');
const NAMES = 'CONTINUE SEARCH FILTER RANDOM LISTS RECENT SHOTS SCRIPTS SETTINGS ARCADE COMPUTER CONSOLE FAVORITES FOLDER UTILITY DOCS RESTART SOUND LOOK TOP PICTURE'.split(' ');
const signs = [...fs.readFileSync(path.join(__dirname, 'signs.html'), 'utf8').matchAll(/^'(.*)', \/\//gm)].map(m => m[1]);
if (signs.length != NAMES.length) throw signs.length + ' signs, ' + NAMES.length + ' names';

// An arc of an ellipse with equal radii from one point to another, as SVG describes it
function arc(x0, y0, r, large, sweep, x1, y1)
{
	const dx = (x0 - x1) / 2, dy = (y0 - y1) / 2, d2 = dx * dx + dy * dy;
	r = Math.max(r, Math.sqrt(d2));
	const k = Math.sqrt(Math.max(0, r * r / d2 - 1)) * (large == sweep ? -1 : 1), cx = k * dy + (x0 + x1) / 2, cy = -k * dx + (y0 + y1) / 2;
	const a = Math.atan2(y0 - cy, x0 - cx); let b = Math.atan2(y1 - cy, x1 - cx) - a;
	if (sweep && b < 0) b += 2 * Math.PI;
	if (!sweep && b > 0) b -= 2 * Math.PI;
	const n = Math.max(2, Math.ceil(Math.abs(b) / .3)), o = [];
	for (let i = 1; i <= n; i++) o.push([cx + r * Math.cos(a + b * i / n), cy + r * Math.sin(a + b * i / n)]);
	return o;
}

function lines(d)
{
	const t = d.match(/[a-zA-Z]|-?(?:\d+\.\d+|\d+|\.\d+)/g), out = []; let i = 0, c = '', x = 0, y = 0, now = null;
	const num = () => +t[i++], add = p => { now.p.push(p); [x, y] = p; };
	while (i < t.length)
	{
		if (/[a-zA-Z]/.test(t[i])) c = t[i++];
		const r = c == c.toLowerCase(), bx = r ? x : 0, by = r ? y : 0;
		switch (c.toLowerCase())
		{
		case 'm': x = bx + num(); y = by + num(); now = { p: [[x, y]], closed: false }; out.push(now); c = r ? 'l' : 'L'; break;
		case 'l': add([bx + num(), by + num()]); break;
		case 'h': add([bx + num(), y]); break;
		case 'v': add([x, by + num()]); break;
		case 'a': { const R = num(); num(); num(); const [l, s] = [num(), num()]; for (const p of arc(x, y, R, l, s, bx + num(), by + num())) add(p); break; }
		case 'c': { const q = [[x, y]]; for (let k = 0; k < 3; k++) q.push([bx + num(), by + num()]); for (let k = 1; k <= 6; k++) { const u = k / 6, v = 1 - u; add([0, 1].map(e => v * v * v * q[0][e] + 3 * v * v * u * q[1][e] + 3 * v * u * u * q[2][e] + u * u * u * q[3][e])); } break; }
		case 'z': now.closed = true; [x, y] = now.p[0]; break;
		default: throw 'path command ' + c;
		}
	}
	return out;
}

const KIND = { null: 'LINE', b: 'THICK', f: 'AREA', s: 'SOLID', c: 'CUT_LINE', h: 'CUT_AREA' }; // the classes of signs.html
let shapes = [], points = [], first = [];
for (const s of signs)
{
	first.push(shapes.length); let group = null;
	for (const m of s.matchAll(/<(\/?)(\w+)([^>]*)>/g))
	{
		if (m[2] == 'g') { group = m[1] ? null : /class="(\w)"/.exec(m[3])[1]; continue; }
		const at = n => { const v = new RegExp(' ' + n + '="([^"]*)"').exec(m[3]); return v ? v[1] : null; }, v = n => +(at(n) || 0), kind = KIND[group || at('class')];
		let l;
		if (m[2] == 'path') l = lines(at('d'));
		else if (m[2] == 'circle') { const [x, y, r] = [v('cx'), v('cy'), v('r')]; l = [{ closed: true, p: Array.from({ length: 24 }, (_, i) => [x + r * Math.cos(i * Math.PI / 12), y + r * Math.sin(i * Math.PI / 12)]) }]; }
		else if (m[2] == 'rect') { const [x, y, w, h, r] = ['x', 'y', 'width', 'height', 'rx'].map(v); l = lines(`M${x + r} ${y}h${w - 2 * r}a${r} ${r} 0 0 1 ${r} ${r}v${h - 2 * r}a${r} ${r} 0 0 1 ${-r} ${r}h${2 * r - w}a${r} ${r} 0 0 1 ${-r} ${-r}v${2 * r - h}a${r} ${r} 0 0 1 ${r} ${-r}z`); }
		else throw 'what is ' + m[2];
		for (const k of l) { shapes.push(`{ ${points.length}, ${k.p.length}, FE_${kind}, ${+k.closed} }`); points.push(...k.p); }
	}
}
first.push(shapes.length);
const wrap = (a, n) => a.map((v, i) => (i % n ? ' ' : '\n\t') + v + ',').join('');
process.stdout.write(`// Made by tools/make_lines.js from tools/signs.html
#pragma once
enum { ${NAMES.map(n => 'SIGN_' + n).join(', ')}, SIGN_CAT }; // and the cat of fe_signs.h
enum { FE_FIELD = 2500 }; // the drawings are this wide and high, in hundredths
enum { FE_LINE, FE_THICK, FE_AREA, FE_SOLID, FE_CUT_LINE, FE_CUT_AREA }; // SOLID: an area and its outline; CUT: taken away from what is there
static const struct { short from, count; unsigned char kind, closed; } fe_shapes[] =\n{${wrap(shapes, 8)}\n};
static const short fe_shape_of[] = { ${first.join(', ')} }; // of each sign, and the end
static const short fe_points[][2] =\n{${wrap(points.map(p => `{ ${Math.round(p[0] * 100 + 50)}, ${Math.round(p[1] * 100 + 50)} }`), 10)}\n};
`);
