#include "fe_news.h"

#include <ctype.h>
#include <pthread.h>
#include <sched.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef __linux__
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <atomic>
#include <mutex>
#include <thread>

#include "fe_covers.h"
#include "fe_day.h"
#include "fe_info.h"

#ifndef FE_NEWS_WAIT
#define FE_NEWS_WAIT 30 // seconds after power on: the start of the menu and the network come first
#endif
#ifndef FE_NEWS_STAMP
#define FE_NEWS_STAMP "/tmp/frontend_news" // when it was read, in seconds since power on: in memory, the card is left alone
#endif
#define FE_NEWS_EVERY (4 * 3600)
#define FE_NEWS_AGAIN (6 * 60) // the second time: GitHub goes on giving the old file for five minutes after a new version
#define FE_NEWS_LINES 8

bool fe_newer(const std::string &a, const std::string &b)
{
	// numbers one by one, first those before the "-", then those behind it. Without a "-" it is the final one
	const auto numbers = [](const std::string &s)
	{
		std::vector<long> o;
		for (size_t p = 0; p < s.size();)
		{
			if (!isdigit((unsigned char)s[p])) { p++; continue; }
			o.push_back(strtol(s.c_str() + p, nullptr, 10));
			while (p < s.size() && isdigit((unsigned char)s[p])) p++;
		}
		while (!o.empty() && !o.back()) o.pop_back();
		return o;
	};
	const size_t x = a.find('-'), y = b.find('-');
	const auto m = numbers(a.substr(0, x)), n = numbers(b.substr(0, y));
	if (m != n) return m > n;
	if (x == std::string::npos || y == std::string::npos) return x == std::string::npos && y != std::string::npos;
	return numbers(a.substr(x)) > numbers(b.substr(y));
}

FeNews fe_news_read(const std::string &text, const std::string &have)
{
	FeNews o;
	std::string version;
	for (size_t p = 0, e; p < text.size(); p = e + 1)
	{
		e = std::min(text.find('\n', p), text.size());
		std::string l = text.substr(p, e - p);
		while (!l.empty() && isspace((unsigned char)l.back())) l.pop_back();
		if (version.empty())
		{
			// anything else is not from us: the page of a hotel, half a file
			if (l.empty() || l.size() > 20 || !isdigit((unsigned char)l[0])) return FeNews();
			for (unsigned char c : l) if (!isalnum(c) && c != '.' && c != '-') return FeNews();
			version = l;
			continue;
		}
		const int at = !l.compare(0, 3, "en ") ? 0 : !l.compare(0, 3, "pt ") ? 1 : -1;
		if (at >= 0 && l.size() > 3 && l.size() < 120 && o.text[at].size() < FE_NEWS_LINES) o.text[at].push_back(l.substr(3));
	}
	if (!version.empty() && fe_newer(version, have)) o.version = version;
	else o = FeNews();
	return o;
}

static std::mutex lock;
static FeNews news;
static std::atomic<bool> busy{false}, fresh{false};
static std::atomic<bool> looked{false};          // at what is kept
static std::atomic<long> read_at{-FE_NEWS_EVERY}; // the last answer
static std::atomic<int> failed{0};
static std::atomic<bool> once{false}, second{false};         // has been read once since the menu started

static void look(std::string have, long now)
{
#ifdef __linux__
	cpu_set_t set; CPU_ZERO(&set); CPU_SET(0, &set); // the main loop has core 1
	pthread_setaffinity_np(pthread_self(), sizeof(set), &set);
	setpriority(PRIO_PROCESS, syscall(SYS_gettid), 10);
#endif
	const std::string kept = fe_read_file(FE_NEWS_FILE, 8192); // the day it came, then what it said
	const size_t e = kept.find('\n');
	const std::string before = e == std::string::npos ? "" : kept.substr(e + 1);
	std::string text;
	if (!looked)
	{
		const std::string at = fe_read_file(FE_NEWS_STAMP, 32);
		if (!at.empty()) read_at = std::min(now, atol(at.c_str()));
		text = before;
		looked = true;
	}
	else
	{
		const int code = fe_fetch(FE_NEWS_URL, "news", text, 8192);
		const bool good = code == 200 && !text.empty() && isdigit((unsigned char)text[0]);
		if (!good && code != 404) { failed++; busy = false; return; }
		if (!good) text.clear();
		failed = 0;
		second = !once.exchange(true);
		read_at = now;
		fe_write_file(FE_NEWS_STAMP, std::to_string(now));
		if (text != before) fe_write_file(FE_NEWS_FILE, std::to_string(fe_today()) + "\n" + text); // only what is new
	}
	{ std::lock_guard<std::mutex> l(lock); news = fe_news_read(text, have); }
	fresh = true;
	busy = false;
}

// Seconds until the next try after so many without an answer: the wireless network may come up later than we
// ask, and the player is waiting then. Without a network at all: seldom
static int again(int failed) { return failed < 24 ? 5 : failed < 34 ? 60 : 600; }

bool fe_news_poll(const char *have)
{
	static time_t next = 0;
	struct timespec up;
	if (fresh.exchange(false)) return true;
	clock_gettime(CLOCK_MONOTONIC, &up);
	if (up.tv_sec < next || busy) return false;
	next = up.tv_sec + 2;
	if (looked)
	{
		if (up.tv_sec < FE_NEWS_WAIT || up.tv_sec - read_at < (second ? FE_NEWS_AGAIN : FE_NEWS_EVERY)) return false;
		next = up.tv_sec + again(failed); // the Wi-Fi may come late; without a network: seldom
	}
	busy = true;
	std::thread(look, std::string(have), (long)up.tv_sec).detach();
	return false;
}

FeNews fe_news() { std::lock_guard<std::mutex> l(lock); return news; }
