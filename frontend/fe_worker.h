// Work that the main loop hands over while a game runs. A new thread for each piece would hold the
// loop for a millisecond, and the controllers with it: here one thread waits for all of them.
#ifndef FE_WORKER_H
#define FE_WORKER_H

#include <pthread.h>
#include <sched.h>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>

class FeWorker // never goes away: make it static
{
public:
	void start() // at a time when nobody plays, or with the first piece of work
	{
		if (started) return;
		started = true;
		std::thread([this]
		{
			cpu_set_t set; CPU_ZERO(&set); CPU_SET(0, &set); // the main loop has core 1
			pthread_setaffinity_np(pthread_self(), sizeof(set), &set);
			while (true)
			{
				std::function<void()> f;
				{
					std::unique_lock<std::mutex> l(s->lock);
					s->wake.wait(l, [this] { return !s->all.empty(); });
					f = std::move(s->all.front());
					s->all.pop_front();
				}
				f();
			}
		}).detach();
	}
	void run(std::function<void()> f)
	{
		start();
		{ std::lock_guard<std::mutex> l(s->lock); s->all.push_back(std::move(f)); }
		s->wake.notify_one();
	}

private:
	struct State { std::mutex lock; std::condition_variable wake; std::deque<std::function<void()>> all; };
	State *s = new State; // still there when the program ends
	bool started = false;
};

#endif
