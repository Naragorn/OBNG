#pragma once

// Linux-only timing build. Aggregate on the main thread. A count of calls to
// EnterCriticalSection measures neither time waiting nor lock contention.
#include <cstdint>
#include <cstdio>
#include <ctime>

extern "C" char __executable_start;

namespace obcost {

struct Span {
	const char* name;
	unsigned long long elapsed;
	unsigned calls;
};
struct Site {
	std::uintptr_t pc;
	unsigned long long calls;
};

inline thread_local bool mainThread = false;
inline Span spans[16]{};
inline Site sites[4096]{};
inline unsigned full = 0;

inline unsigned long long Now() {
	timespec ts{};
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * 1000000000ULL + ts.tv_nsec;
}

struct Scope {
	unsigned long long start;
	Span* span;

	Scope(unsigned index, const char* name) : start(mainThread ? Now() : 0), span(&spans[index]) {
		if (start) {
			span->name = name;
		}
	}
	~Scope() {
		if (start) {
			span->elapsed += Now() - start;
			++span->calls;
		}
	}
};

inline void Lock(const void* caller) {
	if (!mainThread) {
		return;
	}
	const auto pc = reinterpret_cast<std::uintptr_t>(caller) - reinterpret_cast<std::uintptr_t>(&__executable_start);
	auto i = (pc ^ (pc >> 12)) & 4095;
	for (unsigned attempt = 0; attempt < 16; ++attempt) {
		auto& site = sites[i];
		if (!site.calls || site.pc == pc) {
			site.pc = pc;
			++site.calls;
			return;
		}
		i = (i + 1) & 4095;
	}
	++full;
}

inline void Step(unsigned long long ms) {
	mainThread = true;
	static unsigned long long start = ms;
	static unsigned steps = 0;
	if (ms >= start + 1000) {
		std::fprintf(stderr, "CombatTiming %llu %llu %u %u", start, ms, steps, full);
		for (auto& s : spans) {
			if (s.calls) {
				std::fprintf(stderr, " %s=%llu/%u", s.name, s.elapsed, s.calls);
				s = {};
			}
		}
		std::fputc('\n', stderr);
		for (auto& s : sites) {
			if (s.calls) {
				std::fprintf(stderr, "CombatLock %llu %llx %llu\n", start, static_cast<unsigned long long>(s.pc), s.calls);
				s = {};
			}
		}
		steps = full = 0;
		start = ms;
	}
	++steps;
}

}  // namespace obcost
