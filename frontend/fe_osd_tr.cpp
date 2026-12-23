#include "fe_osd_tr.h"

#include <algorithm>
#include <string.h>
#include <strings.h>
#include <unordered_map>
#include <vector>

#include "fe_osd_pt.h"
#include "fe_text.h"

typedef std::vector<std::string> Words; // the same thing, the best first and shorter ones after it

static const size_t LINE = 28; // columns the pages of the MiSTer use

static bool lower(unsigned char c) { return (c >= 'a' && c <= 'z') || c >= 0xDF; }
static bool upper(unsigned char c) { return (c >= 'A' && c <= 'Z') || (c >= 0xC0 && c < 0xDF); }
static bool digit(unsigned char c) { return c >= '0' && c <= '9'; }
static bool mark(unsigned char c) { return c < 0x20 || (c >= 0x7F && c < 0xC0); } // arrows, frames, icons
static char small(unsigned char c) { return upper(c) ? c + 32 : c; }
static char big(unsigned char c) { return lower(c) && c != 0xDF && c != 0xFF ? c - 32 : c; }

static std::string latin1(const char *s)
{
	std::string o;
	for (; *s; s++)
	{
		const unsigned char c = *s, d = s[1];
		if ((c == 0xC2 || c == 0xC3) && (d & 0xC0) == 0x80) { o += (char)(((c & 3) << 6) | (d & 63)); s++; }
		else o += (char)c;
	}
	return o;
}

static std::string small(std::string s) { for (auto &c : s) c = small((unsigned char)c); return s; }

// "Slot 12" is "slot #"
static std::string numbers(const std::string &s, Words *taken = nullptr)
{
	std::string o;
	for (size_t i = 0; i < s.size();)
	{
		if (!digit(s[i])) { o += s[i++]; continue; }
		size_t e = i;
		while (e < s.size() && (digit(s[e]) || (s[e] == '.' && e + 1 < s.size() && digit(s[e + 1])))) e++;
		if (taken) taken->push_back(s.substr(i, e - i));
		o += '#';
		i = e;
	}
	return o;
}

struct Rule { std::string word; Words to; bool of; };
struct Around { std::string head, tail; Words to; };

static Words choices(const std::string &to, const std::string &same)
{
	Words w;
	for (size_t a = 0;;)
	{
		const size_t b = to.find('|', a);
		const std::string one = to.substr(a, b == std::string::npos ? b : b - a);
		w.push_back(one.empty() ? same : one); // "Original=": the same word
		if (b == std::string::npos) return w;
		a = b + 1;
	}
}

struct Book
{
	std::unordered_map<std::string, Words> words;
	std::vector<Rule> before, after; // "load x", "x volume"
	std::vector<Around> around; // "define x buttons": x may be any name

	explicit Book(const char *text)
	{
		words.reserve(3000);
		for (const char *p = text; *p;)
		{
			const char *e = strchr(p, '\n');
			if (!e) e = p + strlen(p);
			std::string line = latin1(std::string(p, e - p).c_str());
			std::replace(line.begin(), line.end(), '^', (char)0x16);
			p = *e ? e + 1 : e;
			const size_t eq = line.find('=');
			if (eq == std::string::npos || !eq) continue;
			const std::string key = small(line.substr(0, eq)), to = line.substr(eq + 1);
			if (key.size() > 2 && !key.compare(key.size() - 2, 2, " ~")) { before.push_back({ key.substr(0, key.size() - 1), choices(to, ""), false }); continue; }
			Words w = choices(to, line.substr(0, eq));
			if (!key.compare(0, 2, "~ "))
			{
				bool of = false;
				for (auto &x : w) if (x.size() > 3 && !x.compare(x.size() - 3, 3, " de")) { of = true; x.resize(x.size() - 3); }
				after.push_back({ key.substr(1), w, of });
				continue;
			}
			const size_t gap = key.find(" ~ ");
			if (gap != std::string::npos) { around.push_back({ key.substr(0, gap + 1), key.substr(gap + 2), w }); continue; }
			words.emplace(key, w);
		}
	}
};

static const Book *book()
{
	static const Book portuguese(fe_osd_pt);
	return fe_language() == FE_PORTUGUESE ? &portuguese : nullptr;
}

// The case of the English word
static std::string like(const std::string &en, std::string s)
{
	int l = 0, u = 0;
	for (unsigned char c : en) { l += lower(c); u += upper(c); }
	if (!l && u > 1 && !(s.size() > 1 && upper(s[1]))) for (auto &c : s) c = big((unsigned char)c);
	else if (!en.empty() && lower(en[0]) && en.substr(0, en.find(' ')).find_first_of("0123456789") == std::string::npos && s.size() > 1 && !upper(s[1])) s[0] = small((unsigned char)s[0]);
	return s;
}

static Words like(const std::string &en, Words w) { for (auto &x : w) x = like(en, x); return w; }

// Names of chips, ports and such: the same in all languages
static bool name(const std::string &s)
{
	bool any = false;
	for (unsigned char c : s) { if (lower(c)) return false; any |= c > ' '; }
	return any;
}

static Words join(const Words &a, const std::string &between, const Words &b)
{
	Words o;
	for (size_t n = 0; n < a.size() + b.size() - 1 && o.size() < 16; n++) for (size_t i = 0; i <= n; i++) if (i < a.size() && n - i < b.size()) o.push_back(a[i] + between + b[n - i]);
	return o;
}

static Words within(const std::string &en, Words w) // inside a sentence
{
	int l = 0;
	for (unsigned char c : en) l += lower(c);
	if (l) for (auto &s : w) if (s.size() > 1 && !upper(s[1]) && !(s[1] >= '0' && s[1] <= '9') && s[1] != '-') s[0] = small((unsigned char)s[0]);
	return w;
}

// Empty: not known
static Words find(const std::string &s, int depth = 0)
{
	const Book *b = book();
	if (!b || s.empty() || depth > 5) return {};
	const std::string key = small(s);
	auto i = b->words.find(key);
	if (i != b->words.end()) { Words w = i->second; for (auto &x : w) x = like(s, x); return w; }

	Words taken;
	const std::string form = numbers(key, &taken);
	if (!taken.empty() && (i = b->words.find(form)) != b->words.end())
	{
		Words w = i->second;
		for (auto &x : w)
		{
			x = like(s, x);
			size_t n = 0;
			for (size_t p = 0; n < taken.size() && (p = x.find('#', p)) != std::string::npos; n++) { x.replace(p, 1, taken[n]); p += taken[n].size(); }
		}
		return w;
	}

	for (auto &r : b->around)
	{
		const size_t h = r.head.size(), t = r.tail.size();
		if (key.size() <= h + t || key.compare(0, h, r.head) || key.compare(key.size() - t, t, r.tail)) continue;
		Words w = like(s, r.to);
		for (auto &x : w) { const size_t p = x.find('~'); if (p != std::string::npos) x.replace(p, 1, s.substr(h, s.size() - h - t)); }
		return w;
	}

	// what stands around the words
	static const char *edge = " <>*-=:.!?,;()[]\"";
	const size_t from = s.find_first_not_of(edge), to = s.find_last_not_of(edge);
	if (from == std::string::npos) return { s };
	if (from || to + 1 < s.size())
	{
		size_t f = from, t = to;
		if (f && s[f - 1] == '-' && digit(s[f])) return name(s) ? Words{ s } : Words();
		if (t + 1 < s.size() && s[t + 1] == ')' && s.find('(', f) < t) t++; // "Scale (HDMI)"
		if (f || t + 1 < s.size())
		{
			Words w = find(s.substr(f, t + 1 - f), depth + 1);
			for (auto &x : w) x = s.substr(0, f) + x + s.substr(t + 1);
			return w;
		}
	}
	if (name(s)) return { s };

	size_t p = s.find(':');
	if (p != std::string::npos && p > 1 && p + 1 < s.size())
	{
		const Words a = find(s.substr(0, p), depth + 1);
		if (!a.empty())
		{
			const size_t v = s.find_first_not_of(' ', p + 1);
			Words c = find(s.substr(v), depth + 1);
			if (c.empty()) c = { s.substr(v) };
			return join(a, ":" + s.substr(p + 1, v - p - 1), c);
		}
	}
	p = s.find(" *."); // the kinds of files
	if (p != std::string::npos && p)
	{
		Words w = find(s.substr(0, p), depth + 1);
		for (auto &x : w) x += s.substr(p);
		return w;
	}
	p = s.rfind('(');
	if (p != std::string::npos && p > 1 && s.back() == ')')
	{
		size_t e = p;
		while (e && s[e - 1] == ' ') e--;
		const Words a = find(s.substr(0, e), depth + 1);
		const std::string in = s.substr(p + 1, s.size() - p - 2);
		Words c = find(in, depth + 1);
		if (a.empty()) return {};
		if (c.empty()) c = { in };
		Words w = join(a, s.substr(e, p + 1 - e), c);
		for (auto &x : w) x += ')';
		return w;
	}
	for (auto &r : b->before) if (key.size() > r.word.size() && !key.compare(0, r.word.size(), r.word))
	{
		const std::string rest = s.substr(r.word.size());
		const Words w = within(rest, find(rest, depth + 1));
		if (!w.empty()) return join(like(s, r.to), " ", w);
	}
	for (auto &r : b->after) if (key.size() > r.word.size() && !key.compare(key.size() - r.word.size(), r.word.size(), r.word))
	{
		const std::string rest = s.substr(0, s.size() - r.word.size());
		const Words w = find(rest, depth + 1);
		if (!w.empty()) return join(like(s, r.to), r.of && !name(rest) ? " de " : " ", within(rest, w));
	}
	for (const char *sep : { " & ", " and ", " / ", " - ", ", ", " + ", "/" })
	{
		p = s.find(sep);
		if (p == std::string::npos || !p || p + strlen(sep) >= s.size()) continue;
		const std::string l = s.substr(0, p), r = s.substr(p + strlen(sep));
		const Words a = find(l, depth + 1), c = find(r, depth + 1);
		const bool list = sep[1] == '&' || sep[1] == 'a';
		if (!a.empty() && !c.empty()) return join(a, list ? " e " : sep, list ? within(r, c) : c);
	}
	return {};
}

// The menu cuts a long name to the room it has: its beginning is enough when one word begins like that,
// or when the others only go on from it ("bonus life", "bonus life after")
static Words find_cut(const std::string &s)
{
	const Book *b = book();
	const std::string key = small(s);
	const std::pair<const std::string, Words> *hit = nullptr;
	if (!b || key.size() < 9) return {};
	const auto begins = [](const std::string &s, const std::string &with) { return s.size() > with.size() && !s.compare(0, with.size(), with); };
	for (auto &w : b->words) if (begins(w.first, key) && (!hit || w.first.size() < hit->first.size())) hit = &w;
	if (!hit) return {};
	for (auto &w : b->words) if (&w != hit && begins(w.first, key) && !begins(w.first, hit->first)) return {};
	return hit->second;
}

static Words whole(const std::string &s)
{
	if (s.find((char)0x16) == std::string::npos) return {};
	const auto i = book()->words.find(small(s));
	return i == book()->words.end() ? Words() : i->second;
}

struct Part { size_t at, len; Words w; bool right; };

bool fe_osd_line_tr(const char *text, std::string &out)
{
	if (!text || !book()) return false;
	const std::string s = latin1(text);
	if (!s.empty() && s[0] == 0x16) return false; // the name of a file
	const size_t end = s.find_last_not_of(' ') + 1; // 0: only blanks
	for (unsigned char c : s) if (c >= 0x0A && c <= 0x0D) return false; // these have no width
	out = s;
	if (!end) return true;

	const size_t begin = s.find_first_not_of(' ');
	{
		const Words w = whole(s.substr(begin, end - begin)); // with an arrow in the middle
		if (!w.empty() && begin + w[0].size() <= std::max(LINE, end)) { out = s.substr(0, begin) + w[0]; return true; }
	}

	std::vector<Part> parts;
	for (size_t i = 0; i < end;)
	{
		if (s[i] == ' ' || mark(s[i])) { i++; continue; }
		size_t e = i;
		while (e < end && !mark(s[e]) && !(s[e] == ' ' && (e + 1 >= end || s[e + 1] == ' ' || mark(s[e + 1])))) e++;
		Part p = { i, e - i, find(s.substr(i, e - i)), false };
		// "Name:Value" without room between them: two parts
		const size_t colon = s.find(':', i + 2);
		if (end >= LINE && colon < e - 1 && !digit(s[colon - 1]))
		{
			const std::string l = s.substr(i, colon - i);
			Words w = find(l);
			if (w.empty()) w = find_cut(l);
			if (!w.empty())
			{
				for (auto &x : w) x += ':';
				parts.push_back({ i, colon + 1 - i, w, false });
				const size_t v = s.find_first_not_of(' ', colon + 1);
				parts.push_back({ v, e - v, find(s.substr(v, e - v)), false });
				i = e;
				continue;
			}
		}
		parts.push_back(p);
		i = e;
	}
	if (parts.empty()) return true;

	for (size_t n = 0; n < parts.size(); n++)
	{
		Part &p = parts[n];
		const size_t e = p.at + p.len;
		p.w.push_back(s.substr(p.at, p.len)); // the English one has the room it needs
		const size_t m = s.find_first_not_of(' ', e);
		bool own = false; // a mark right before it
		for (size_t k = p.at; n && k-- > parts[n - 1].at + parts[n - 1].len;) own |= mark(s[k]);
		p.right = (n && n + 1 == parts.size() && e == LINE && !own) || (m != std::string::npos && mark(s[m]) && m <= e + 1 && m + 1 < end && p.at);
	}

	const size_t width = std::max(LINE, end);
	std::string o = s;
	for (auto &p : parts) o.replace(p.at, p.len, std::string(p.len, ' '));
	o.resize(std::max(o.size(), width), ' ');
	size_t from = 0; // first free column
	for (size_t n = 0; n < parts.size(); n++)
	{
		Part &p = parts[n];
		const size_t e = p.at + p.len;
		size_t stop = width; // up to the next mark
		for (size_t k = e; k < end; k++) if (mark(s[k])) { stop = k - (k > e); break; }
		size_t begin = from;
		for (size_t k = p.at; k-- > begin;) if (mark(s[k])) { begin = k + 1 + (k + 1 < p.at); break; }
		if (!begin && p.at) begin = 1;
		size_t at = p.at;
		std::string word;
		if (n + 2 == parts.size() && parts[n + 1].right && !p.right) // a name and its value: the pair that fits
		{
			const Part &v = parts[n + 1];
			const size_t last = v.at + v.len;
			const size_t gap = v.at > e ? 1 : 0;
			size_t best = ~(size_t)0, bi = p.w.size() - 1, bj = v.w.size() - 1; // both in English: always fit
			for (size_t i = 0; i < p.w.size(); i++) for (size_t j = 0; j < v.w.size(); j++)
			{
				if (p.at + p.w[i].size() + gap + v.w[j].size() > last) continue;
				// a shorter word is better than an English one
				const size_t cost = i + j + (i && i + 1 == p.w.size() ? 40 : 0) + (j && j + 1 == v.w.size() ? 20 : 0);
				if (cost < best) { best = cost; bi = i; bj = j; }
			}
			o.replace(p.at, p.w[bi].size(), p.w[bi]);
			o.replace(last - v.w[bj].size(), v.w[bj].size(), v.w[bj]);
			break;
		}
		if (n + 1 < parts.size()) stop = std::min(stop, parts[n + 1].at - 1);
		const bool centre = parts.size() == 1 && p.at >= 4 && !p.right && stop == width;
		for (auto &w : p.w)
		{
			const long d = (long)p.len - (long)w.size();
			at = p.right ? (size_t)std::max((long)begin, (long)p.at + d) : centre ? (size_t)std::max(0L, (long)p.at + (d >= 0 ? d / 2 : -((1 - d) / 2))) : p.at;
			if (at >= begin && at + w.size() <= (p.right ? e : stop)) { word = w; break; }
		}
		if (word.empty()) { word = p.w.back(); at = p.at; }
		o.replace(at, word.size(), word);
		from = at + word.size() + 1;
	}
	o.resize(std::max(s.size(), o.find_last_not_of(' ') + 1));
	out = o;
	return true;
}

bool fe_osd_text_tr(const char *text, std::string &out, int width)
{
	if (!text || !book()) return false;
	const std::string s = latin1(text);
	out.clear();
	for (size_t a = 0;;)
	{
		size_t e = s.find('\n', a);
		if (e == std::string::npos) e = s.size();
		const std::string line = s.substr(a, e - a);
		size_t i = 0, k = line.size();
		while (i < k && (line[i] == ' ' || mark(line[i]))) i++;
		while (k > i && (line[k - 1] == ' ' || mark(line[k - 1]))) k--;
		std::string word = line.substr(i, k - i);
		for (auto &w : find(word)) if (i + w.size() + line.size() - k <= (size_t)width) { word = w; break; }
		out += line.substr(0, i) + word + line.substr(k);
		if (e == s.size()) break;
		out += '\n';
		a = e + 1;
	}
	return true;
}

const char *fe_osd_help(const char *text)
{
	static std::string out;
	if (!text || !book()) return text;
	out = text;
	size_t p = out.rfind("        "); // blanks, perhaps with the name of the core before them
	p = p == std::string::npos ? 0 : p + 8;
	const Words w = find(out.substr(p));
	if (!w.empty()) out = out.substr(0, p) + w[0];
	return out.c_str();
}

// Capitals leave no room above them: two rows that repeat the one before are taken out
const unsigned char *fe_glyph(const unsigned char (*font)[8], unsigned char ch)
{
	static const char base[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
	static const char marks[] = "`'^~\"o ,`'^\"`'^\" ~`'^~\" /`'^\"' ";
	static unsigned char c[8];
	if (ch < 0xC0) return font[ch];
	const char b = base[ch - 0xC0], m = marks[(ch - 0xC0) & 31];
	const bool above = !strchr(" ,/", m);
	unsigned char row[8] = {};
	for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) if (font[(unsigned char)b][x] >> y & 1) row[y] |= 1 << x;
	if (b == 'i' && above) for (int y = 1; y < 4; y++) if (!row[y] && (row[0] | row[y - 1])) { while (y) row[--y] = 0; break; } // no dot below another mark
	const bool capital = (b >= 'A' && b <= 'Z') || row[0] || row[1]; // many fonts have small letters as high as capitals
	if (capital && above)
	{
		int last = 7;
		while (last > 5 && !row[last]) last--;
		for (int n = 0; n < 2; n++)
		{
			int out = n ? 2 : 4;
			for (int k = 1; k < last; k++) { const int y = n ? k : last - k; if (row[y] == row[y - 1]) { out = y; break; } }
			for (int y = out; y > 0; y--) row[y] = row[y - 1];
			row[0] = 0;
		}
	}
	int from = 8, to = 0;
	for (int x = 0; x < 8; x++) for (int y = 0; y < 8; y++) if (row[y] >> x & 1) { from = std::min(from, x); to = std::max(to, x); }
	const int mid = (from + to) / 2;
	const auto dot = [&](int x, int y) { if (x >= 0 && x < 8) row[y] |= 1 << x; };
	if (above) row[0] = row[1] = 0;
	switch (m)
	{
	case '`': dot(mid - 1, 0); dot(mid, 0); dot(mid, 1); dot(mid + 1, 1); break;
	case '\'': dot(mid + 2, 0); dot(mid + 1, 0); dot(mid + 1, 1); dot(mid, 1); break;
	case '^': dot(mid, 0); dot(mid + 1, 0); dot(mid - 1, 1); dot(mid + 2, 1); break;
	case '~': dot(mid - 1, 0); dot(mid, 0); dot(mid + 3, 0); dot(mid - 2, 1); dot(mid + 1, 1); dot(mid + 2, 1); break;
	case '"': dot(mid - 1, 0); dot(mid + 2, 0); break;
	case 'o': dot(mid, 0); dot(mid + 1, 0); break;
	case ',':
		if (row[7]) // the letter reaches the last row
		{
			int out = 3;
			for (int k = 6; k > 1; k--) if (row[k] == row[k - 1]) { out = k; break; }
			for (int y = out; y < 7; y++) row[y] = row[y + 1];
			row[7] = 0;
		}
		dot(mid, 7); dot(mid + 1, 7); break;
	}
	for (int x = 0; x < 8; x++) { c[x] = 0; for (int y = 0; y < 8; y++) if (row[y] >> x & 1) c[x] |= 1 << y; }
	return c;
}
