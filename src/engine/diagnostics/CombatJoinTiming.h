#pragma once

namespace obng::engine::events {
// Only for isolated test runs. Order 1 uses ABBA, order 2 uses BAAB.
struct JoinTiming {
	using Tick = unsigned long long;
	unsigned order{}, serial{}, calls{};
	Tick ticks{}, start{};

	bool Fast() const { return (((serial + 1) & 2) != 0) != (order == 2); }
	void Start(Tick now) {
		if (start) ++serial;
		start = now;
		calls = 0;
		ticks = 0;
	}
	void Add(Tick duration) {
		ticks += duration;
		++calls;
	}
};
}  // namespace obng::engine::events
