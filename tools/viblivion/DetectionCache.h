#pragma once

#include <atomic>
#include <cstdint>
#include <cstdio>

#include "engine/world/DetectionCache.h"

// The x64 adapter is compiled only into local fork builds with cache support.
namespace dc64 {
namespace d = obng::engine::detection;
using Id = std::uintptr_t;
static_assert(sizeof(Id) == 8);
inline thread_local d::PassCache<Id> cache;
inline thread_local d::Mode mode = d::Mode::Off;
inline std::atomic<bool> interrupted{false};

inline Id Key(const void* ptr) { return reinterpret_cast<Id>(ptr); }

inline void Step(int setting, bool diagnostic) {
	mode = d::ModeOf(setting);
	cache.End();
	static unsigned steps = 0;
	static unsigned long long reported = 0;
	if (diagnostic && mode != d::Mode::Off && (++steps % 256 == 1 || cache.stats.wrong != reported)) {
		reported = cache.stats.wrong;
		std::fprintf(stderr, "DetectionCache mode=%d searches=%llu reused=%llu wrong=%llu\n",
		             setting, cache.stats.searches, cache.stats.reused, cache.stats.wrong);
	}
}

struct Scope {
	explicit Scope(const void* owner) { cache.Begin(Key(owner), mode); }
	~Scope() { cache.End(); }
};

inline void Invalidate() {
	cache.Clear();
	// A writer outside the main thread must evict the main thread's entries too.
	if (mode == d::Mode::Off) {
		interrupted.store(true, std::memory_order_release);
	}
}

template <class List, class Original>
auto Lookup(const void* owner, const void* target, List* list, Original original) {
	if (!cache.Active()) {
		return original();
	}
	if (interrupted.load(std::memory_order_acquire)) {
		interrupted.exchange(false, std::memory_order_acq_rel);
		cache.Clear();
	}
	const Id found = cache.Lookup(Key(owner), Key(list), list ? Key(list->m_item) : 0, Key(target),
	                              d::Use::Reuse, [&] { return Key(original()); });
	return reinterpret_cast<decltype(original())>(found);
}
}  // namespace dc64
