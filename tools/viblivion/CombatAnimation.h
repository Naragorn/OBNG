#pragma once

// Native diagnostics only. Never time the shadow or alternate paths with per-call counters.
#include <atomic>
#include <cstdio>
#include <ctime>

namespace animprobe {
using Count = unsigned long long;
inline thread_local bool mainThread = false;
inline thread_local bool localStep = false;
inline std::atomic<Count> otherCalls{0}, otherWrong{0};

struct Stats {
	Count calls{}, hits{}, wrong{}, sampled{}, baseline{}, enter{}, leave{}, slow{}, longest{};
};
inline Stats stats;

inline Count Now() {
	timespec t{};
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000000000ULL + t.tv_nsec;
}

struct Measure {
	bool timed = false;
	Count tick{};

	Measure() {
		if (!mainThread) {
			otherCalls.fetch_add(1, std::memory_order_relaxed);
			return;
		}
		++stats.calls;
		static unsigned seed = 0x246871;
		seed ^= seed << 13;
		seed ^= seed >> 17;
		seed ^= seed << 5;
		timed = (seed & 63) == 0;
		if (timed) {
			++stats.sampled;
			const Count start = Now();
			stats.baseline += Now() - start;
		}
	}

	void Start() {
		if (timed) tick = Now();
	}
	void Entered() {
		if (!timed) return;
		const Count elapsed = Now() - tick;
		stats.enter += elapsed;
		stats.slow += elapsed >= 1000;
		if (elapsed > stats.longest) stats.longest = elapsed;
	}
	void Left(bool hit) {
		if (timed) stats.leave += Now() - tick;
		if (mainThread) stats.hits += hit;
	}
	void Compare(float a, float b) {
		if (__builtin_memcmp(&a, &b, sizeof(a)) == 0) return;
		if (mainThread) ++stats.wrong;
		else otherWrong.fetch_add(1, std::memory_order_relaxed);
	}
};

template <bool Reverse = false>
inline void Step(Count us, bool alternate) {
	mainThread = true;
	static Count start = us;
	static unsigned steps = 0;
	if (alternate) {
		// Record complete shared/local/local/shared groups. Batch the diagnostics.
		static Count base{}, elapsed[4096];
		static unsigned count{};
		if (steps) {
			if (!count) base = start;
			elapsed[count++] = us - start;
			if (count == 4096 || (count % 4 == 0 && us - base >= 1000000)) {
				std::fprintf(stderr, Reverse ? "AnimReverse %u %llu" : "AnimBatch %u %llu", steps - count + 1, base);
				for (unsigned i = 0; i < count; ++i) std::fprintf(stderr, " %llu", elapsed[i]);
				std::fputc('\n', stderr);
				count = 0;
			}
		}
		start = us;
		localStep = (((steps + 1) & 2) != 0) != Reverse;
	} else if (us >= start + 1000000) {
		const auto& s = stats;
		std::fprintf(stderr,
		             "AnimLock %llu %llu %u %llu %llu %llu %llu %llu %llu %llu %llu %llu %llu %llu\n",
		             start, us, steps, s.calls, s.hits, s.wrong, s.sampled, s.baseline, s.enter,
		             s.leave, s.slow, s.longest, otherCalls.exchange(0), otherWrong.exchange(0));
		start = us;
		stats = {};
		steps = 0;
	}
	++steps;
}
}  // namespace animprobe
