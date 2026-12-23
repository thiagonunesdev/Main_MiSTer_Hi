#include "fe_info.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <list>
#include <map>

std::string fe_fold(const std::string &s)
{
	static const char *latin = // U+00C0 to U+017F
		"AAAAAAACEEEEIIIIDNOOOOO OUUUUYTsaaaaaaaceeeeiiiidnooooo ouuuuyty"
		"AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlLlLl"
		"NnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
	std::string o;
	for (size_t i = 0; i < s.size(); i++)
	{
		const unsigned char c = s[i], d = i + 1 < s.size() ? s[i + 1] : 0;
		if ((d & 0xC0) != 0x80 || c < 0xC3 || c > 0xCD) { o += (char)c; continue; }
		const int u = (c & 31) << 6 | (d & 63);
		if (u < 0x180) { if (latin[u - 0xC0] != ' ') o += latin[u - 0xC0]; }
		else if (u < 0x300 || u > 0x36F) { o += (char)c; o += (char)d; } // an accent of its own, after the letter, goes
		i++;
	}
	return o;
}

std::string fe_title_of(const std::string &s)
{
	std::string o;
	int depth = 0;
	for (unsigned char c : fe_fold(s))
	{
		if (c == '(' || c == '[') depth++;
		else if (c == ')' || c == ']') depth--;
		else if (depth <= 0 && (c >= 128 || isalnum(c))) o += (char)tolower(c);
	}
	return o;
}

// "Lion King, The" and "The Lion King" are the same
std::string fe_title_key(std::string s)
{
	size_t c = s.find(", The");
	if (c != std::string::npos && (c + 5 == s.size() || !isalnum((unsigned char)s[c + 5]))) s = "The " + s.substr(0, c) + s.substr(c + 5);
	return fe_title_of(s);
}

static std::string lower(std::string s) { for (auto &c : s) c = tolower((unsigned char)c); return s; }

enum { YEAR, PUBLISHER, DEVELOPER, GENRE, PLAYERS, FIELDS };
struct Facts { std::string f[FIELDS]; };
static const size_t BOOKS = 5;

static bool lookup(const std::string &name, const std::string &db, Facts &out)
{
	// The last ones are kept: a list may mix the games of several consoles
	struct Book { std::string of; std::map<std::string, Facts> exact, title; };
	static thread_local std::list<Book> books;
	auto b = books.begin();
	while (b != books.end() && b->of != db) ++b;
	if (b != books.end()) books.splice(books.begin(), books, b);
	else
	{
		if (books.size() >= BOOKS) books.pop_back();
		books.emplace_front();
	}
	std::map<std::string, Facts> &exact = books.front().exact, &title = books.front().title;
	if (books.front().of != db)
	{
		books.front().of = db;
		if (FILE *f = fopen(db.c_str(), "r"))
		{
			char line[1024];
			while (fgets(line, sizeof(line), f))
			{
				line[strcspn(line, "\r\n")] = 0;
				std::string part[FIELDS + 1];
				int n = 0;
				for (const char *p = line; *p; p++) { if (*p == '|') { if (++n > FIELDS) break; } else part[n] += *p; }
				if (n < FIELDS) continue;
				Facts v;
				for (int i = 0; i < FIELDS; i++) v.f[i] = part[i + 1];
				Facts &t = title[fe_title_key(part[0])]; // what one release lacks another may have
				for (int i = 0; i < FIELDS; i++) if (t.f[i].empty()) t.f[i] = v.f[i];
				exact[lower(part[0])] = v;
			}
			fclose(f);
		}
	}
	auto e = exact.find(lower(name)), t = title.find(fe_title_key(name));
	if (e == exact.end() && t == title.end()) return false;
	if (e != exact.end()) out = e->second;
	if (t != title.end()) for (int i = 0; i < FIELDS; i++) if (out.f[i].empty()) out.f[i] = t->second.f[i];
	return true;
}

static std::string tag(const std::string &xml, const char *name)
{
	std::string a = std::string("<") + name + ">";
	size_t i = xml.find(a);
	if (i == std::string::npos) return "";
	i += a.size();
	size_t e = xml.find('<', i);
	std::string v = e == std::string::npos ? "" : xml.substr(i, e - i);
	for (size_t p; (p = v.find("&amp;")) != std::string::npos;) v.replace(p, 5, "&");
	for (size_t p; (p = v.find("&apos;")) != std::string::npos;) v.replace(p, 6, "'");
	return v;
}

static void add(std::vector<std::string> &o, const char *label, const std::string &v)
{
	if (v.empty()) return;
	std::string l = label;
	l.resize(8, ' ');
	o.push_back(l + v);
}

static std::string read_mra(const std::string &mra)
{
	std::string x;
	if (FILE *f = fopen(mra.c_str(), "r"))
	{
		char buf[32768];
		x.assign(buf, fread(buf, 1, sizeof(buf), f));
		fclose(f);
	}
	return x;
}

std::string fe_mra_setname(const std::string &mra)
{
	return tag(read_mra(mra), "setname");
}

FeRaw fe_raw_info(const std::string &name, const std::string &db, const std::string &mra)
{
	FeRaw r;
	if (!mra.empty())
	{
		const std::string x = read_mra(mra);
		r.year = tag(x, "year"); r.genre = tag(x, "category"); r.players = tag(x, "players"); r.set = tag(x, "setname");
		return r;
	}
	Facts v;
	if (lookup(name, db, v)) { r.year = v.f[YEAR]; r.genre = v.f[GENRE]; r.players = v.f[PLAYERS]; }
	return r;
}

std::vector<std::string> fe_game_info(const std::string &name, const std::string &db, const std::string &mra)
{
	Facts v;
	std::string region, version, langs;
	if (!mra.empty())
	{
		const std::string x = read_mra(mra);
		v.f[YEAR] = tag(x, "year"); v.f[PUBLISHER] = tag(x, "manufacturer"); v.f[GENRE] = tag(x, "category"); v.f[PLAYERS] = tag(x, "players");
		region = tag(x, "region");
	}
	else lookup(name, db, v);

	// Tags of the file name: No-Intro "(USA, Europe) (Rev 1) (En,Fr)", GoodTools "(U) [!]"
	static const char *regions[] = { "USA", "Europe", "Japan", "World", "Brazil", "Korea", "Asia", "China", "Taiwan", "Australia", "Canada", "France", "Germany", "Spain", "Italy", "Netherlands", "Sweden", "UK", "Hong Kong", "Russia" };
	static const struct { const char *code, *name; } codes[] = { {"U","USA"}, {"E","Europe"}, {"J","Japan"}, {"W","World"}, {"B","Brazil"}, {"K","Korea"}, {"UE","USA, Europe"}, {"JU","Japan, USA"}, {"JUE","World"}, {"JE","Japan, Europe"}, {"F","France"}, {"G","Germany"}, {"S","Spain"}, {"I","Italy"}, {"A","Australia"}, {"Ch","China"} };
	static const char *tosec[][2] = { {"US","USA"}, {"EU","Europe"}, {"JP","Japan"}, {"EU-US","USA, Europe"}, {"JP-US","Japan, USA"}, {"CA-US","USA, Canada"} };
	static const char *versions[] = { "Rev", "Beta", "Proto", "Demo", "Sample", "Hack", "Unl", "Pirate", "Aftermarket", "Translat", "v1", "v2", "v0", "Alt" };
	for (size_t i = 0; i < name.size(); i++)
	{
		char close = name[i] == '(' ? ')' : name[i] == '[' ? ']' : 0;
		if (!close) continue;
		size_t e = name.find(close, i);
		if (e == std::string::npos) break;
		std::string t = name.substr(i + 1, e - i - 1), first = t.substr(0, t.find(','));
		i = e;
		if (close == ')' && t.size() >= 4 && (t.size() == 4 || t[4] == '-') && isdigit((unsigned char)t[2]) && isdigit((unsigned char)t[3]) && (!t.compare(0, 2, "19") || !t.compare(0, 2, "20")))
		{
			v.f[YEAR] = t.substr(0, 4); // TOSEC: "Title (1994)(Publisher)(EU-US)", of this very release
			if (e + 1 < name.size() && name[e + 1] == '(')
			{
				const size_t to = name.find(')', e + 1);
				const std::string p = to == std::string::npos ? "" : name.substr(e + 2, to - e - 2);
				if (p.size() > 1 && p != "-") { v.f[PUBLISHER] = p; i = to; }
			}
			continue;
		}
		if (region.empty())
		{
			for (auto *r : regions) if (first == r) region = t;
			for (auto &c : codes) if (t == c.code) region = c.name;
			for (auto &c : tosec) if (t == c[0]) region = c[1];
			if (!region.empty()) continue;
		}
		if (langs.empty() && t.size() >= 2 && isupper((unsigned char)t[0]) && islower((unsigned char)t[1]) && (t.size() == 2 || t[2] == ',' || t[2] == '-') && t != "Ch") { langs = t; continue; }
		if (t.compare(0, 2, "T+") == 0 || t.compare(0, 2, "T-") == 0) { version = "Translation"; continue; }
		for (auto *s : versions) if (!strncasecmp(t.c_str(), s, strlen(s))) { version += (version.empty() ? "" : ", ") + (t == "Unl" ? std::string("Unlicensed") : t); break; }
	}

	std::vector<std::string> o;
	add(o, "Year", v.f[YEAR]);
	add(o, "Maker", v.f[PUBLISHER].empty() ? v.f[DEVELOPER] : v.f[PUBLISHER]);
	if (v.f[DEVELOPER] != v.f[PUBLISHER] && !v.f[PUBLISHER].empty()) add(o, "Studio", v.f[DEVELOPER]);
	add(o, "Genre", v.f[GENRE]);
	add(o, "Players", v.f[PLAYERS]);
	add(o, "Region", region);
	add(o, "Version", version);
	add(o, "Lang.", langs);
	return o;
}
