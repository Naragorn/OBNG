#pragma once
// [Route] GrassChunkIndex: TallGrassShaderProperty::ContainsChunk 0x007C2EC0 answered from a memo.
//
// Read 2026-12-10 (tes4decomp TallGrassShaderProperty.cpp:896, TESTerrainLODManager.cpp:804; the entries by
// objdump): for every block of land in the grass's reach and every grass kind on it, the grass update asks whether
// that kind already has that block's chunk - a lookup of the kind in the map 0x00B2CBC4, then a walk of the kind's
// list of chunk seeds. Measured 2026-12-09 on the flight round the Imperial City: 9 % of the update time of the
// frames that miss their beat.
//
// The lists change in five functions only (read): AddGrass 0x007C4F50 appends a seed to a kind's list;
// RemoveFromTerrainChunk 0x007C3980 takes one seed out of every kind's; RemoveFromCell 0x007C3AB0, RemoveAllGrass
// 0x007C4CE0 and a kind's destructor 0x007C3850 take out more. So an answer stays true until one of them runs:
// after the first two the memo forgets that seed, after the others everything. What it does not hold is asked of
// the game and kept. Class A: the game's own answers, given again. 64-bit clean: plain values.
#include <cstddef>
#include <cstdint>

namespace obng::engine::render::grass_chunk_index {

enum class Answer : std::uint8_t { Unknown, Yes, No };

class Memo {
public:
	static constexpr std::size_t kBuckets = 2048, kWays = 8;

	constexpr Answer Find(std::uint32_t kind, std::int32_t seed) const {
		const Entry* bucket = entries_[BucketOf(seed)];
		for (std::size_t i = 0; i < kWays; ++i) {
			if (bucket[i].generation == generation_ && bucket[i].seed == seed && bucket[i].kind == kind) {
				return bucket[i].yes ? Answer::Yes : Answer::No;
			}
		}
		return Answer::Unknown;
	}

	// The game's answer, kept: in a free place of the seed's bucket, else in the bucket's next place in turn.
	constexpr void Keep(std::uint32_t kind, std::int32_t seed, bool yes) {
		Entry* bucket = entries_[BucketOf(seed)];
		std::size_t at = kWays;
		for (std::size_t i = 0; i < kWays; ++i) {
			if (bucket[i].generation == generation_ && bucket[i].seed == seed && bucket[i].kind == kind) {
				at = i;
				break;
			}
			if (at == kWays && bucket[i].generation != generation_) {
				at = i;
			}
		}
		if (at == kWays) {
			at = turn_++ % kWays;
		}
		bucket[at] = Entry{kind, seed, generation_, yes};
	}

	// A chunk's lists changed (grass added to it, or the chunk taken out).
	constexpr void ForgetSeed(std::int32_t seed) {
		Entry* bucket = entries_[BucketOf(seed)];
		for (std::size_t i = 0; i < kWays; ++i) {
			if (bucket[i].seed == seed) {
				bucket[i].generation = 0;
			}
		}
	}

	// Lists changed in a way not followed.
	constexpr void ForgetAll() {
		if (++generation_ == 0) {  // wrapped: no old entry may look current
			for (auto& bucket : entries_) {
				for (Entry& entry : bucket) {
					entry.generation = 0;
				}
			}
			generation_ = 1;
		}
	}

private:
	struct Entry {
		std::uint32_t kind = 0;
		std::int32_t seed = 0;
		std::uint32_t generation = 0;  // 0: empty
		bool yes = false;
	};

	static constexpr std::size_t BucketOf(std::int32_t seed) {
		const std::uint32_t s = static_cast<std::uint32_t>(seed);
		return ((s * 2654435761u) >> 16) % kBuckets;
	}

	Entry entries_[kBuckets][kWays] = {};
	std::uint32_t generation_ = 1;
	std::size_t turn_ = 0;
};

}  // namespace obng::engine::render::grass_chunk_index
