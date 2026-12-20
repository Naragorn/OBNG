#pragma once

// Local Linux probe only. No added members or edits in the fork.
#include <atomic>
#include <cstdint>
#include <cstdio>

#include "engine/diagnostics/DetectionLookup.h"

extern "C" char __executable_start;

namespace detection_probe {
namespace d = obng::engine::detection;
using Id = std::uintptr_t;
static_assert(sizeof(Id) == 8);

inline d::Intervals<Id> census;
inline thread_local bool mainThread = false;
inline std::atomic<unsigned> skipped{0};

inline void Step(unsigned long long ms) {
	mainThread = true;
	census.Begin(ms, [](auto start, auto end, auto steps, auto pc, const auto& c) {
		auto log = [](const char* format, auto... fields) {
			std::fprintf(stderr, format, fields...);
			std::fputc('\n', stderr);
		};
		d::Report(log, start, end, steps, pc, c, skipped.load(std::memory_order_relaxed));
	});
}

inline Id Key(const void* ptr) { return reinterpret_cast<Id>(ptr); }

template <class List>
void Observe(const void* caller, const void* owner, const void* target, List* head, const void* result) {
	if (!mainThread) {
		skipped.fetch_add(1, std::memory_order_relaxed);
		return;
	}
	const auto walk = d::Walk(Key(head), Key(target), [](Id id) {
		const auto* node = reinterpret_cast<const List*>(id);
		const auto* state = node->m_item;
		return d::Node<Id>{Key(state), state ? Key(state->pActor) : 0, state ? Key(node->m_pkNext) : 0};
	});
	census.Record(Key(caller) - Key(&__executable_start), Key(owner), Key(target), walk, Key(result));
}

}  // namespace detection_probe
