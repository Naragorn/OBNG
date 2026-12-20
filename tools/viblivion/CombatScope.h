#pragma once

// Probe only. Use the same counters as Classic and mark the main thread at
// the start of the first frame. No other thread touches the current sample.
#include <ctime>

#include "../../plugin/src/TimedScope.h"

namespace obscope {
using Tick = unsigned long long;
inline constexpr unsigned detect = 1;
inline thread_local bool mainThread = false;
inline obng::plugin::timed::ScopeCosts<32> costs;
inline const char* names[32] = {"step"};

inline Tick Now() {
	timespec t{};
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000000000ULL + t.tv_nsec;
}

struct Call;
inline Call* top = nullptr;

struct Call {
	unsigned index;
	Call* parent{};
	Tick start{}, children{};

	Call(unsigned id, const char* name) : index(id) {
		if (!mainThread) return;
		names[id] = name;
		parent = top;
		top = this;
		costs.Begin(id, detect);
		start = Now();
	}
	~Call() {
		if (!start) return;
		const Tick elapsed = Now() - start;
		costs.End(index, detect, elapsed, children);
		if (parent) parent->children += elapsed;
		top = parent;
	}
};

inline void Step() {
	mainThread = true;
	static Tick start{};
	const Tick now = Now();
	if (start) {
		if (top) costs.invalid = true;
		costs.End(0, detect, now - start, 0);
		char line[2000];
		const bool ok = costs.Format(line, sizeof(line), now / 100, 1000000, names, 32);
		std::fprintf(stderr, "%s\n", ok ? line : "Scoped overflow");
		costs = {};
	}
	start = now;
}
}  // namespace obscope
