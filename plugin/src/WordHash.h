#pragma once
// A hash over 32-bit words for OBNG's own tables and keys (the draw instancing's key, its lights, material and
// effects words, the prediction slots): MurmurHash3's 32-bit form (Austin Appleby, public domain) with a word a
// step. It replaces FNV-1a taken a byte at a time (2026-12-03): that is one multiply a byte in one chain - 80
// multiplies for the instancing's key of 20 words, four hashes a record, a thousand records a frame. Here a word's
// own mixing does not wait for the words before it; only a rotate and an add do.
//
// Nothing the game sees depends on the values: a hash picks a table slot or stands for a set of words inside a
// key, and equal words give equal hashes with either function.

#include <bit>
#include <cstddef>
#include <cstdint>

namespace obng::plugin::word_hash {

inline constexpr std::uint32_t kSeed = 2166136261u;

constexpr std::uint32_t Finish(std::uint32_t h) {
	h ^= h >> 16;
	h *= 0x85EBCA6Bu;
	h ^= h >> 13;
	h *= 0xC2B2AE35u;
	h ^= h >> 16;
	return h;
}

constexpr std::uint32_t Hash(const std::uint32_t* words, std::size_t count) {
	std::uint32_t h = kSeed;
	for (std::size_t i = 0; i < count; ++i) {
		std::uint32_t k = words[i] * 0xCC9E2D51u;
		k = std::rotl(k, 15) * 0x1B873593u;
		h = std::rotl(h ^ k, 13) * 5u + 0xE6546B64u;
	}
	return Finish(h ^ static_cast<std::uint32_t>(count * 4));
}

}  // namespace obng::plugin::word_hash
