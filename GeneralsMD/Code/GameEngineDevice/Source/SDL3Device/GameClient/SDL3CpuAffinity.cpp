/*
**	Command & Conquer Generals(tm)
**	Copyright 2026 The Generals Ubuntu Touch port contributors
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// TheSuperHackers @performance ubuntu-touch 05/12/2026 Fast-core preference, see SDL3CpuAffinity.h.

#include "SDL3Device/GameClient/SDL3CpuAffinity.h"

#if defined(__linux__)

#include <dirent.h>
#include <sched.h>
#include <time.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

namespace
{
	struct ThreadState
	{
		unsigned long long ticks;   ///< utime + stime at the last scan
		bool boosted;               ///< currently restricted to the fast cores by us
		bool alive;                 ///< seen in the current scan
	};

	const long long kScanIntervalMs = 2000;

	bool s_detected = false;
	bool s_enabled = false;
	bool s_helperAllowed = false;           ///< at least two fast cores: room for a second busy thread
	cpu_set_t s_fastMask;
	cpu_set_t s_startMask;                  ///< CPUs the process was allowed to use at start
	std::map<pid_t, ThreadState> s_threads;
	pid_t s_helperTid = 0;                  ///< the busiest other thread (the renderer), kept on the fast cores
	long long s_lastScanMs = -1;

	long long NowMs()
	{
		timespec ts;
		clock_gettime(CLOCK_MONOTONIC, &ts);
		return static_cast<long long>(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
	}

	bool ReadCpuCapacity(int cpu, long &capacity)
	{
		char path[96];
		std::snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%d/cpu_capacity", cpu);
		FILE *file = std::fopen(path, "r");
		if (file == nullptr)
		{
			return false;
		}
		const bool ok = std::fscanf(file, "%ld", &capacity) == 1;
		std::fclose(file);
		return ok;
	}

	void Detect()
	{
		s_detected = true;
		const char *flag = std::getenv("GGC_BIG_CORES");
		if (flag != nullptr && std::atoi(flag) == 0)
		{
			return;
		}
		CPU_ZERO(&s_startMask);
		if (sched_getaffinity(0, sizeof(s_startMask), &s_startMask) != 0)
		{
			return;
		}

		static long capacities[CPU_SETSIZE];
		long maxCapacity = -1;
		long minCapacity = -1;
		int total = 0;
		for (int cpu = 0; cpu < CPU_SETSIZE; ++cpu)
		{
			capacities[cpu] = -1;
			if (!CPU_ISSET(cpu, &s_startMask))
			{
				continue;
			}
			long capacity = 0;
			if (!ReadCpuCapacity(cpu, capacity) || capacity <= 0)
			{
				return; // no capacity information (most desktops): leave scheduling alone
			}
			capacities[cpu] = capacity;
			++total;
			if (maxCapacity < 0 || capacity > maxCapacity) { maxCapacity = capacity; }
			if (minCapacity < 0 || capacity < minCapacity) { minCapacity = capacity; }
		}
		// Only act on clearly asymmetric CPUs: the fastest core at least 25% faster than the slowest.
		if (total < 2 || maxCapacity * 4 < minCapacity * 5)
		{
			return;
		}
		// Fast cores: within 25% of the fastest (covers 2+6, 4+4 and 1+3+4 layouts).
		CPU_ZERO(&s_fastMask);
		int fast = 0;
		for (int cpu = 0; cpu < CPU_SETSIZE; ++cpu)
		{
			if (capacities[cpu] > 0 && capacities[cpu] * 4 >= maxCapacity * 3)
			{
				CPU_SET(cpu, &s_fastMask);
				++fast;
			}
		}
		if (fast == 0 || fast == total)
		{
			return;
		}
		s_helperAllowed = (fast >= 2);
		s_enabled = true;
		std::fprintf(stderr, "[ggc] cpu affinity: %d fast core(s) of %d (capacity %ld vs %ld); the main and render threads prefer them\n",
			fast, total, maxCapacity, minCapacity);
	}

	bool ReadThreadTicks(pid_t tid, unsigned long long &ticks)
	{
		char path[64];
		std::snprintf(path, sizeof(path), "/proc/self/task/%d/stat", static_cast<int>(tid));
		FILE *file = std::fopen(path, "r");
		if (file == nullptr)
		{
			return false;
		}
		char line[512];
		const bool got = std::fgets(line, sizeof(line), file) != nullptr;
		std::fclose(file);
		if (!got)
		{
			return false;
		}
		// The thread name (field 2) may contain spaces and parentheses: parse after the last ')'.
		// Fields from there: state ppid pgrp session tty_nr tpgid flags minflt cminflt majflt cmajflt utime stime.
		const char *rest = std::strrchr(line, ')');
		if (rest == nullptr)
		{
			return false;
		}
		unsigned long long userTicks = 0;
		unsigned long long systemTicks = 0;
		if (std::sscanf(rest + 1, " %*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %llu %llu", &userTicks, &systemTicks) != 2)
		{
			return false;
		}
		ticks = userTicks + systemTicks;
		return true;
	}

	void Scan(long long elapsedMs)
	{
		const pid_t mainTid = getpid();
		for (std::map<pid_t, ThreadState>::iterator it = s_threads.begin(); it != s_threads.end(); ++it)
		{
			it->second.alive = false;
		}

		pid_t busiestTid = 0;
		unsigned long long busiestDelta = 0;
		unsigned long long helperDelta = 0;
		DIR *dir = opendir("/proc/self/task");
		if (dir == nullptr)
		{
			return;
		}
		while (dirent *entry = readdir(dir))
		{
			const pid_t tid = static_cast<pid_t>(std::atoi(entry->d_name));
			unsigned long long ticks = 0;
			if (tid <= 0 || !ReadThreadTicks(tid, ticks))
			{
				continue;
			}
			unsigned long long delta = 0;
			std::map<pid_t, ThreadState>::iterator it = s_threads.find(tid);
			if (it == s_threads.end())
			{
				ThreadState state;
				state.ticks = ticks;
				state.boosted = false;
				state.alive = true;
				s_threads[tid] = state;
			}
			else
			{
				delta = (ticks >= it->second.ticks) ? ticks - it->second.ticks : 0;
				it->second.ticks = ticks;
				it->second.alive = true;
			}
			if (tid != mainTid)
			{
				if (delta > busiestDelta)
				{
					busiestDelta = delta;
					busiestTid = tid;
				}
				if (tid == s_helperTid)
				{
					helperDelta = delta;
				}
			}
		}
		closedir(dir);

		for (std::map<pid_t, ThreadState>::iterator it = s_threads.begin(); it != s_threads.end(); )
		{
			if (!it->second.alive)
			{
				if (it->first == s_helperTid)
				{
					s_helperTid = 0;
					helperDelta = 0;
				}
				s_threads.erase(it++);
			}
			else
			{
				++it;
			}
		}

		// The busiest other thread joins the main thread on the fast cores while it uses at least 15% of
		// a core; it keeps its place until it drops below 5% or another thread is twice as busy.
		if (s_helperAllowed && elapsedMs > 0)
		{
			const unsigned long long fullCoreTicks =
				static_cast<unsigned long long>(sysconf(_SC_CLK_TCK)) * static_cast<unsigned long long>(elapsedMs) / 1000ULL;
			if (s_helperTid != 0 && helperDelta * 100 < fullCoreTicks * 5)
			{
				s_helperTid = 0;
				helperDelta = 0;
			}
			if (busiestTid != 0 && busiestTid != s_helperTid && busiestDelta * 100 >= fullCoreTicks * 15
				&& (s_helperTid == 0 || busiestDelta > helperDelta * 2))
			{
				s_helperTid = busiestTid;
			}
		}

		for (std::map<pid_t, ThreadState>::iterator it = s_threads.begin(); it != s_threads.end(); ++it)
		{
			const pid_t tid = it->first;
			if (tid == mainTid || tid == s_helperTid)
			{
				// Re-applied on every scan: the kernel widens the mask again when the fast cores go
				// offline for a while (thermal limits) and never narrows it back by itself.
				sched_setaffinity(tid, sizeof(s_fastMask), &s_fastMask);
				it->second.boosted = true;
				continue;
			}
			// Everything else may use every core. Undo our own restriction on a former helper, and the
			// mask a thread inherited by being created from a boosted thread.
			cpu_set_t current;
			CPU_ZERO(&current);
			if (it->second.boosted
				|| (sched_getaffinity(tid, sizeof(current), &current) == 0 && CPU_EQUAL(&current, &s_fastMask)))
			{
				sched_setaffinity(tid, sizeof(s_startMask), &s_startMask);
			}
			it->second.boosted = false;
		}
	}
}

void GgcCpuAffinity::Update()
{
	if (!s_detected)
	{
		Detect();
	}
	if (!s_enabled)
	{
		return;
	}
	const long long now = NowMs();
	if (s_lastScanMs >= 0 && now - s_lastScanMs < kScanIntervalMs)
	{
		return;
	}
	const long long elapsedMs = (s_lastScanMs < 0) ? 0 : now - s_lastScanMs;
	s_lastScanMs = now;
	Scan(elapsedMs);
}

#else // __linux__

void GgcCpuAffinity::Update()
{
}

#endif // __linux__
