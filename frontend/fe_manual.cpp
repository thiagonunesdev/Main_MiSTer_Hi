#include "fe_manual.h"

#include <dirent.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <map>
#include <mutex>

#include "fe_info.h"

struct Shelf
{
	time_t read = 0;
	std::map<std::string, std::string> exact, title; // lower case name, title -> file
};

static std::string lower(std::string s) { for (auto &c : s) if (c >= 'A' && c <= 'Z') c += 32; return s; }

static void read_shelf(Shelf &s, const std::string &root, const std::string &dir)
{
	DIR *d = opendir((root + "/" + dir).c_str());
	if (!d) return;
	while (struct dirent *e = readdir(d))
	{
		const std::string n = e->d_name;
		if (n[0] == '.' || n.size() < 5 || strcasecmp(n.c_str() + n.size() - 4, ".pdf")) continue;
		const std::string name = n.substr(0, n.size() - 4), file = dir + "/" + n, key = fe_title_key(name);
		s.exact.insert({ lower(name), file });
		if (key.empty()) continue;
		auto &t = s.title[key];
		if (t.empty() || (t.compare(0, dir.size() + 1, dir + "/") == 0 && file < t)) t = file; // always the same one of several
	}
	closedir(d);
}

std::string fe_manual(const std::string &root, const std::string &folder, const std::string &name)
{
	static std::mutex m;
	static std::map<std::string, Shelf> shelves;
	if (folder.empty() || name.empty()) return "";
	std::lock_guard<std::mutex> l(m);
	Shelf &s = shelves[folder];
	const time_t now = time(0);
	if (!s.read || now - s.read > 10 || now < s.read) // a file copied meanwhile is found
	{
		s = Shelf();
		s.read = now;
		std::string docs[9] = { "docs/" };
		for (int i = 0; i < 6; i++) docs[i + 1] = "../usb" + std::to_string(i) + "/docs/";
		docs[7] = "../network/docs/";
		docs[8] = "cifs/docs/";
		for (auto *in : { "/Manuals", "" }) for (auto &d : docs) read_shelf(s, root, d + folder + in);
	}
	const auto e = s.exact.find(lower(name));
	if (e != s.exact.end()) return e->second;
	const auto t = s.title.find(fe_title_key(name));
	return t == s.title.end() ? "" : t->second;
}
