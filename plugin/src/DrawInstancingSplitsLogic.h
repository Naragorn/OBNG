#pragma once
// [Route] DrawInstancing's splits line: what keeps the copies of a mesh in
// several groups. Per flush: the groups by the whole key and by pass and mesh
// alone, and for every key word the records whose group differs in it from the
// first group of their mesh - what each word costs in draws. Per frame (all of
// its flushes taken together): the groups by the whole key, by pass and mesh,
// and by mesh alone - what the flushes cost, and what the pass ids cost.
//
// Counted at every flush of the frames the caller samples (DrawInstancing.cpp: one in SampledTimerLogic.h's kEvery,
// measured 2026-12-01: every frame cost 0.024 ms in the harbour); the sets are emptied by a new generation, not by a
// clear. 64-bit clean: plain values only.
#include "DrawInstancingLogic.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace obng::plugin::draw_instancing {

// A set of (a, b) pairs, each with a value, emptied in O(1) by Clear. It keeps
// at most half its slots (so a probe always ends); a pair that finds it that
// full is reported new, not kept, and counted in `full`.
template <std::uint32_t kSlots>
struct PairSet {
	static_assert(kSlots >= 2 && (kSlots & (kSlots - 1)) == 0, "a power of two");
	static constexpr std::uint32_t kNew = 0xFFFFFFFFu;

	std::uint32_t generation[kSlots] = {};
	std::uint32_t first[kSlots] = {};
	std::uint32_t second[kSlots] = {};
	std::uint32_t value[kSlots] = {};
	std::uint32_t current = 1;
	std::uint32_t used = 0;
	std::uint64_t full = 0;

	void Clear() {
		++current;
		used = 0;
	}

	// kNew when (a, b) was not in the set (it is now, with v); else the value it was kept with.
	std::uint32_t Insert(std::uint32_t a, std::uint32_t b, std::uint32_t v) {
		const std::uint32_t words[2] = {a, b};
		std::uint32_t slot = HashWords(words, 2) & (kSlots - 1);
		while (generation[slot] == current) {
			if (first[slot] == a && second[slot] == b) {
				return value[slot];
			}
			slot = (slot + 1) & (kSlots - 1);
		}
		if (used >= kSlots / 2) {
			++full;
			return kNew;
		}
		generation[slot] = current;
		first[slot] = a;
		second[slot] = b;
		value[slot] = v;
		++used;
		return kNew;
	}
};

struct SplitCounts {
	std::uint64_t records = 0;
	std::uint64_t groups = 0;           // per flush, by the whole key: the draws made
	std::uint64_t meshGroups = 0;       // per flush, by pass and mesh
	std::uint64_t frameGroups = 0;      // per frame, by the whole key: the draws without the flushes
	std::uint64_t frameMeshGroups = 0;  // per frame, by pass and mesh
	std::uint64_t frameDataGroups = 0;  // per frame, by mesh alone: the draws without the pass ids
	std::uint64_t full = 0;             // groups a full set could not keep (the counts above them too high)
	std::uint64_t differs[kKeyWords] = {};
};

class Splits {
public:
	SplitCounts counts;

	// A new frame: the frame's sets start empty.
	void NewFrame() {
		frameKey_.Clear();
		frameMesh_.Clear();
		frameData_.Clear();
	}

	void Add(const Pending& p) {
		flushMesh_.Clear();
		for (std::uint32_t g = 0; g < p.GroupCount(); ++g) {
			AddGroup(p, g);
		}
		counts.full = flushMesh_.full + frameKey_.full + frameMesh_.full + frameData_.full;
	}

private:
	void AddGroup(const Pending& p, std::uint32_t g) {
		const Key& key = p.GroupAt(g).key;
		const std::uint32_t count = p.GroupAt(g).count;
		const std::uint32_t pass = key.w[kWordPass];
		const std::uint32_t data = key.w[kWordData];
		counts.records += count;
		++counts.groups;
		counts.frameGroups += frameKey_.Insert(KeyHash(key), data, 0) == kNewPair ? 1u : 0u;
		counts.frameMeshGroups += frameMesh_.Insert(pass, data, 0) == kNewPair ? 1u : 0u;
		counts.frameDataGroups += frameData_.Insert(data, 0, 0) == kNewPair ? 1u : 0u;
		const std::uint32_t firstGroup = flushMesh_.Insert(pass, data, g);
		if (firstGroup == kNewPair) {
			++counts.meshGroups;
			return;
		}
		const Key& first = p.GroupAt(firstGroup).key;
		for (int w = 0; w < kKeyWords; ++w) {
			counts.differs[w] += first.w[w] != key.w[w] ? count : 0u;
		}
	}

	static constexpr std::uint32_t kNewPair = 0xFFFFFFFFu;
	PairSet<2 * Pending::kMaxGroups> flushMesh_;
	PairSet<8192> frameKey_;
	PairSet<8192> frameMesh_;
	PairSet<8192> frameData_;
};

inline void FormatSplits(const SplitCounts& s, unsigned every, char* out, std::size_t size) {
	int used = std::snprintf(out, size,
	                         "Route: draw instancing splits (counted in one frame of %u) - %llu records waited in %llu groups; by pass and mesh alone %llu groups; over the frame (flushes "
	                         "taken together) %llu groups, by pass and mesh %llu, by mesh alone %llu%s; records in a group apart from their mesh's first by:",
	                         every, static_cast<unsigned long long>(s.records), static_cast<unsigned long long>(s.groups), static_cast<unsigned long long>(s.meshGroups),
	                         static_cast<unsigned long long>(s.frameGroups), static_cast<unsigned long long>(s.frameMeshGroups),
	                         static_cast<unsigned long long>(s.frameDataGroups), s.full != 0 ? " (a set ran full: too high)" : "");
	for (int w = 0; w < kKeyWords && used > 0 && static_cast<std::size_t>(used) < size; ++w) {
		if (s.differs[w] != 0) {
			used += std::snprintf(out + used, size - static_cast<std::size_t>(used), " %s %llu", KeyWordName(w), static_cast<unsigned long long>(s.differs[w]));
		}
	}
}

}  // namespace obng::plugin::draw_instancing
