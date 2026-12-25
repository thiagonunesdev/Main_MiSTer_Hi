#include "fe_box.h"

#ifdef FE_BOX
#include <atomic>
#include <fcntl.h>
#include <stdint.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

struct Entry { uint64_t us; uint16_t kind; int16_t a; int32_t b, c, d; }; // us: since the machine was switched on; written last
struct FeBoxFile
{
	enum { MARK = 0x31784269, ROOM = 8192 };
	uint32_t mark, room;
	std::atomic<uint32_t> next; // counts on; the oldest entries make room
	uint32_t none;
	Entry all[ROOM];
};
static_assert(sizeof(Entry) == 24, "the reader counts on it");

FeBoxFile *fe_box_file = nullptr;

long long fe_box_us()
{
	timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000000LL + t.tv_nsec / 1000;
}

void fe_box_open(bool menu)
{
	if (!menu || fe_box_file) return;
	const int f = open("/tmp/hi_box", O_RDWR | O_CREAT | O_CLOEXEC, 0644); // goes on in the one of the program before: it may have crashed
	if (f < 0) return;
	void *m = ftruncate(f, sizeof(FeBoxFile)) ? MAP_FAILED : mmap(nullptr, sizeof(FeBoxFile), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_POPULATE, f, 0);
	close(f);
	if (m == MAP_FAILED) return; // without it, as ever
	FeBoxFile *b = (FeBoxFile*)m;
	if (b->mark != FeBoxFile::MARK || b->room != FeBoxFile::ROOM) { b->next = 0; b->room = FeBoxFile::ROOM; b->mark = FeBoxFile::MARK; }
	fe_box_file = b;
	fe_box(BOX_START, 0, getpid());
}

void fe_box_write(int kind, int a, int b, int c, int d)
{
	Entry &e = fe_box_file->all[fe_box_file->next.fetch_add(1, std::memory_order_relaxed) % FeBoxFile::ROOM];
	e.kind = (uint16_t)kind; e.a = (int16_t)a; e.b = b; e.c = c; e.d = d;
	e.us = fe_box_us();
}

void fe_box_beat()
{
	if (!fe_box_file) return;
	static long long last = 0;
	const long long now = fe_box_us();
	if (last && now - last > 25000) fe_box_write(BOX_STALL, 0, (int)(now - last), 0, 0);
	last = now;
}
#endif
