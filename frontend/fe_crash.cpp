#include "fe_crash.h"

#ifdef __arm__
#include <atomic>
#include <initializer_list>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>
#include "../fpga_io.h"

static char exe[256], args[2048], *argv_copy[8];
static pthread_t main_thread;
static std::atomic<unsigned> beats{0};
static std::atomic<bool> crashed{false};
static char alt_stack[32768];

static void put(int fd, const char *s) { if (write(fd, s, strlen(s)) < 0) return; }

static void put_hex(int fd, const char *name, unsigned long v)
{
	char b[12] = "0x00000000 ";
	for (int i = 0; i < 8; i++) b[9 - i] = "0123456789abcdef"[v >> (i * 4) & 15];
	put(fd, name);
	put(fd, b);
}

// Only calls that are allowed in a signal handler
static void report(const char *what, int sig, siginfo_t *si, void *ctx)
{
	int fd = open(FE_CRASH_LOG, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
	if (fd < 0) return;
	struct stat st;
	if (!fstat(fd, &st) && st.st_size > 200000 && ftruncate(fd, 0)) {}
	const mcontext_t &m = ((ucontext_t*)ctx)->uc_mcontext;
	struct timespec up;
	clock_gettime(CLOCK_MONOTONIC, &up);
	put(fd, "\n== "); put(fd, what); put(fd, " build " VDATE " ");
	put(fd, argv_copy[1] ? argv_copy[1] : ""); put(fd, "\n");
	put_hex(fd, "signal ", sig); put_hex(fd, "address ", (unsigned long)si->si_addr); put_hex(fd, "uptime ", up.tv_sec);
	put(fd, pthread_equal(pthread_self(), main_thread) ? "main thread\n" : "other thread\n");
	put_hex(fd, "pc ", m.arm_pc); put_hex(fd, "lr ", m.arm_lr); put_hex(fd, "sp ", m.arm_sp); put(fd, "\n");
	// Return addresses are among these. write() refuses unreadable memory instead of crashing.
	unsigned long words[8];
	int p[2];
	if (!pipe(p))
	{
		for (int i = 0; i < 48; i++)
		{
			if (write(p[1], (void*)(m.arm_sp + i * sizeof(words)), sizeof(words)) != sizeof(words) || read(p[0], words, sizeof(words)) != sizeof(words)) break;
			for (unsigned long w : words) put_hex(fd, "", w);
			put(fd, "\n");
		}
		close(p[0]); close(p[1]);
	}
	int maps = open("/proc/self/maps", O_RDONLY | O_CLOEXEC);
	char b[1024];
	for (int n; maps >= 0 && (n = read(maps, b, sizeof(b))) > 0;) if (write(fd, b, n) < 0) break;
	fsync(fd);
	close(fd);
}

static void on_crash(int sig, siginfo_t *si, void *ctx)
{
	if (crashed.exchange(true)) while (true) pause(); // another thread is at it
	report("crash", sig, si, ctx);
	struct stat st;
	struct timespec now;
	clock_gettime(CLOCK_REALTIME, &now);
	if (!stat(FE_CRASH_STAMP, &st) && now.tv_sec - st.st_mtime < 60) close(open(FE_CRASH_OFF, O_WRONLY | O_CREAT, 0644));
	int fd = open(FE_CRASH_STAMP, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	put(fd, "1");
	fpga_core_reset(1);
	for (int i = 3; i < 1024; i++) close(i); // also removes our virtual input devices
	sigset_t none;
	sigemptyset(&none);
	pthread_sigmask(SIG_SETMASK, &none, nullptr);
	setpriority(PRIO_PROCESS, 0, 0); // it may be the thread of the covers that fell, and the menu goes on in it
	execv(exe, argv_copy);
	_exit(1);
}

static void on_hang(int sig, siginfo_t *si, void *ctx) { report("main loop stopped", sig, si, ctx); }

static void *watch(void*)
{
	unsigned last = beats;
	for (int quiet = 0;; sleep(5))
	{
		const unsigned now = beats;
		quiet = now == last ? quiet + 1 : 0;
		last = now;
		if (quiet == 4) pthread_kill(main_thread, SIGUSR2); // once each time
	}
	return nullptr;
}

void fe_crash_beat() { beats++; }

void fe_crash_init()
{
	main_thread = pthread_self();
	ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
	int fd = open("/proc/self/cmdline", O_RDONLY | O_CLOEXEC);
	const int len = fd < 0 ? 0 : (int)read(fd, args, sizeof(args) - 1);
	if (fd >= 0) close(fd);
	if (n <= 0 || len <= 0) return;
	int argc = 0;
	for (int i = 0; i < len && argc < 7; i += strlen(args + i) + 1) argv_copy[argc++] = args + i;

	stack_t ss = {};
	ss.ss_sp = alt_stack;
	ss.ss_size = sizeof(alt_stack);
	sigaltstack(&ss, nullptr);
	struct sigaction sa = {};
	sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
	sa.sa_sigaction = on_crash;
	for (int s : { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT }) sigaction(s, &sa, nullptr);
	sa.sa_flags |= SA_RESTART;
	sa.sa_sigaction = on_hang;
	sigaction(SIGUSR2, &sa, nullptr);
	pthread_t t;
	if (!pthread_create(&t, nullptr, watch, nullptr)) pthread_detach(t);
}

#else // tests on a PC
void fe_crash_init() {}
void fe_crash_beat() {}
#endif
