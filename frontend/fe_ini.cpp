#include "fe_ini.h"
#include "fe_library.h"

#include <ctype.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>

#ifndef __linux__ // tests on a PC
#define fsync(fd) 0
#endif
#ifndef O_BINARY
#define O_BINARY 0
#endif

static bool blank(char c) { return c == ' ' || c == '\t'; }

struct Place
{
	size_t from = std::string::npos, to = 0; // of the value
	size_t section = std::string::npos;      // the line below the last [MiSTer]
};

// The same way through the file as ini_parse() in cfg.cpp
static Place find(const std::string &t, const char *key)
{
	Place o;
	bool inside = false;
	const size_t key_n = strlen(key);
	for (size_t p = 0, next; p < t.size(); p = next)
	{
		size_t end = std::min(t.find('\n', p), t.size());
		next = std::min(end + 1, t.size());
		if (next == p) break;
		if (!p && !t.compare(0, 3, "\xEF\xBB\xBF")) p = 3;
		end = std::min(end, t.find(';', p));
		while (p < end && blank(t[p])) p++;
		while (end > p && (blank(t[end - 1]) || t[end - 1] == '\r')) end--;
		if (p == end) continue;
		if (t[p] == '[')
		{
			const size_t close = std::min(t.find(']', p), end);
			inside = close - p == 7 && !strncasecmp(t.c_str() + p + 1, "MiSTer", 6);
			if (inside) o.section = next;
			continue;
		}
		if (!inside || end - p <= key_n || strncasecmp(t.c_str() + p, key, key_n)) continue;
		size_t v = p + key_n;
		if (t[v] != '=' && !blank(t[v])) continue; // a longer name
		while (v < end && (t[v] == '=' || blank(t[v]))) v++;
		o.from = v;
		o.to = end;
	}
	return o;
}

bool fe_ini_get(const std::string &text, const char *key, std::string &value)
{
	const Place p = find(text, key);
	if (p.from == std::string::npos) return false;
	value = text.substr(p.from, p.to - p.from);
	return true;
}

std::string fe_ini_set(const std::string &text, const std::string &key, const std::string &value)
{
	const Place p = find(text, key.c_str());
	if (p.from != std::string::npos)
	{
		// "key" alone, without a "=", cannot take a value behind it
		const size_t line = text.rfind('\n', p.from ? p.from - 1 : 0);
		const bool sign = text.substr(line == std::string::npos ? 0 : line + 1, p.from - (line == std::string::npos ? 0 : line + 1)).find('=') != std::string::npos;
		return text.substr(0, p.from) + (sign ? "" : "=") + value + text.substr(p.to);
	}
	const size_t n = text.find('\n');
	const char *end = n != std::string::npos && n && text[n - 1] == '\r' ? "\r\n" : "\n";
	const std::string line = key + "=" + value + end;
	if (p.section == std::string::npos) return text + (text.empty() || text.back() == '\n' ? "" : end) + "[MiSTer]" + end + line;
	return text.substr(0, p.section) + (text[p.section - 1] == '\n' ? "" : end) + line + text.substr(p.section);
}

static bool put(const std::string &file, const std::string &text)
{
	const int fd = open(file.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_BINARY, 0644);
	if (fd < 0) return false;
	bool ok = true;
	for (size_t at = 0; ok && at < text.size();)
	{
		const ssize_t n = write(fd, text.c_str() + at, text.size() - at);
		if (n <= 0) ok = false; else at += n;
	}
	if (ok && fsync(fd)) ok = false;
	if (close(fd)) ok = false;
	return ok && fe_read_file(file) == text;
}

static int fe_replace(const std::string &from, const std::string &to)
{
#ifdef _WIN32 // tests on a PC
	unlink(to.c_str());
#endif
	return rename(from.c_str(), to.c_str());
}

bool fe_ini_save(const std::string &name, const FeIniChanges &changes)
{
	std::string file = name;
#ifdef __linux__
	char real[PATH_MAX]; // a link stays a link
	if (realpath(name.c_str(), real)) file = real;
#endif
	struct stat st;
	if (stat(file.c_str(), &st) || !S_ISREG(st.st_mode)) return false;
	const std::string was = fe_read_file(file);
	if ((off_t)was.size() != st.st_size) return false; // not all of it could be read
	std::string now = was;
	for (auto &c : changes)
	{
		std::string v;
		if (fe_ini_get(now, c.first.c_str(), v) && v == c.second) continue;
		now = fe_ini_set(now, c.first, c.second);
		if (!fe_ini_get(now, c.first.c_str(), v) || v != c.second) return false;
	}
	if (now == was) return true;
	const std::string fresh = file + ".new", before = file + ".before_settings";
	if (access(before.c_str(), F_OK) && (!put(fresh, was) || rename(fresh.c_str(), before.c_str()))) { unlink(fresh.c_str()); return false; }
	if (!put(fresh, now) || fe_replace(fresh, file)) { unlink(fresh.c_str()); return false; }
	return true;
}
