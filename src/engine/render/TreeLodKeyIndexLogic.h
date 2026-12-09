#pragma once
// [Route] TreeLodKeyIndex: the cells that have distant trees are kept in a set, so that a cell leaving the far grid
// is not searched for in every tree kind's list when it has none (the plugin's TreeLodKeyIndex.cpp).
//
// Read 2026-12-09 (tes4decomp DistantLODShaderProperty.cpp:521, :613; Oblivion.exe 1.2.416): the cached distant
// LOD map [0x00B2C33C] has one entry a tree kind; an entry keeps the keys of the cells it has trees in (a list, at
// +0x20). The function at 0x007B3A40 (tes4decomp calls it RemoveCachedTerrainChunk; __cdecl(cell key)) walks every
// entry, searches its list for the key, takes the cell's trees out of the entry's groups when it is there, and
// removes the key from the list. The only place that adds a key is DistantLODShaderProperty::AddDistantLOD
// 0x007B4010 (__cdecl, the cell's key its second argument). The far grid's shift calls the removal for every cell
// that leaves it.
// Measured ([Timed], the flight round the Imperial City, 2026-12-09): 115 or 204 calls a grid's move, 1.6 - 3.6 ms
// of the move's frame (13 - 17 us a call), at every one of the 55 moves of a flight.
//
// What the route does (class A: the same result, the walk left out where it would find nothing): a key is put into
// the set before AddDistantLOD adds it to a list; the removal of a key that is not in the set returns at once -
// no list holds it, so the walk would change nothing -, any other runs the game's function and takes the key out
// of the set. A set that says "there" for a key no list holds any more (an entry destroyed elsewhere) only costs
// the walk. Mode 1 checks: every removal walks the lists itself first and compares with the set's answer.
#include <cstdint>
#include <unordered_set>

namespace obng::engine::render::tree_lod_key_index {

struct Counts {
	std::uint64_t added = 0, skipped = 0, walked = 0, checked = 0, mismatches = 0;
};

class Index {
public:
	// AddDistantLOD is about to add the key.
	void Adding(std::uint32_t key) {
		keys_.insert(key);
		++counts_.added;
	}

	// The removal of a key: true when the game's walk has to run (the key may be in a list); the key is out of the
	// set after it. False: no list holds it.
	bool Removing(std::uint32_t key) {
		if (keys_.erase(key) == 0) {
			++counts_.skipped;
			return false;
		}
		++counts_.walked;
		return true;
	}

	bool Has(std::uint32_t key) const { return keys_.count(key) != 0; }

	// The check's verdict: the set must say "there" whenever a list holds the key.
	void Checked(bool setSaysThere, bool aListHoldsIt) {
		++counts_.checked;
		if (aListHoldsIt && !setSaysThere) {
			++counts_.mismatches;
		}
	}

	const Counts& Totals() const { return counts_; }

private:
	std::unordered_set<std::uint32_t> keys_;
	Counts counts_;
};

}  // namespace obng::engine::render::tree_lod_key_index
