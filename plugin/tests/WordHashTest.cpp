// The word hash (plugin/src/WordHash.h): MurmurHash3's reference values, every input bit counts, the spread over a
// table's slots and the collisions on keys shaped like the draw instancing's, and its time against the FNV-1a a
// byte at a time it replaces.

#include <algorithm>
#include <chrono>
#include <cstring>
#include <random>
#include <vector>

#include "Check.h"
#include "WordHash.h"

using namespace obng::plugin::word_hash;
using namespace obng::test;

namespace {

// The hash before 2026-12-03, for the time comparison.
std::uint32_t Fnv1aBytes(const std::uint32_t* words, std::size_t count) {
	std::uint32_t h = 2166136261u;
	for (std::size_t i = 0; i < count; ++i) {
		for (int b = 0; b < 4; ++b) {
			h ^= (words[i] >> (8 * b)) & 0xFFu;
			h *= 16777619u;
		}
	}
	return h;
}

// MurmurHash3_x86_32 written from its description, a byte string in, for the reference check.
std::uint32_t Murmur3Bytes(const unsigned char* data, std::size_t length, std::uint32_t seed) {
	std::uint32_t h = seed;
	for (std::size_t i = 0; i + 4 <= length; i += 4) {
		std::uint32_t k;
		std::memcpy(&k, data + i, 4);
		k *= 0xCC9E2D51u;
		k = (k << 15) | (k >> 17);
		k *= 0x1B873593u;
		h ^= k;
		h = (h << 13) | (h >> 19);
		h = h * 5u + 0xE6546B64u;
	}
	h ^= static_cast<std::uint32_t>(length);
	h ^= h >> 16;
	h *= 0x85EBCA6Bu;
	h ^= h >> 13;
	h *= 0xC2B2AE35u;
	h ^= h >> 16;
	return h;
}

constexpr std::size_t kKeyWords = 20;  // the draw instancing's key

void KeyLike(std::mt19937& random, std::uint32_t* w) {
	// Heap pointers 8 or 16 bytes apart, small enums and flags, some zero words: what a record's key holds.
	for (std::size_t i = 0; i < kKeyWords; ++i) {
		const std::uint32_t kind = random() % 4;
		w[i] = kind == 0 ? 0u : kind == 1 ? 0x0A000000u + 8u * (random() % 4096) : kind == 2 ? random() % 64 : 0x80000000u | (random() % 8192);
	}
}

void TestValues() {
	Section("The values");
	Check(Finish(0) == 0 && Finish(1) == 0x514E28B7u, "the finish is MurmurHash3's fmix32 (0 -> 0, 1 -> 0x514E28B7)");
	Check(Murmur3Bytes(nullptr, 0, 0) == 0 && Murmur3Bytes(nullptr, 0, 1) == 0x514E28B7u &&
	          Murmur3Bytes(reinterpret_cast<const unsigned char*>("test"), 4, 0) == 0xBA6BD213u,
	      "the reference written here gives MurmurHash3's known values (\"\" seed 0 and 1, \"test\")");
	std::mt19937 random(1);
	int same = 0;
	for (int round = 0; round < 2000; ++round) {
		std::uint32_t words[24];
		const std::size_t count = random() % 25;
		for (std::uint32_t& w : words) {
			w = random();
		}
		same += Hash(words, count) == Murmur3Bytes(reinterpret_cast<const unsigned char*>(words), count * 4, kSeed) ? 1 : 0;
	}
	Check(same == 2000, "over 0 to 24 words it is MurmurHash3 of the words' bytes with the seed");
	constexpr std::uint32_t kOne[1] = {7};
	static_assert(Hash(kOne, 1) != Hash(kOne, 0), "usable in a constant expression");
	const std::uint32_t a[3] = {1, 2, 3};
	const std::uint32_t b[3] = {1, 2, 3};
	const std::uint32_t swapped[3] = {2, 1, 3};
	Check(Hash(a, 3) == Hash(b, 3) && Hash(a, 3) != Hash(swapped, 3) && Hash(a, 2) != Hash(a, 3), "equal words hash the same; the order and the count matter");
	const std::uint32_t zeros[4] = {};
	Check(Hash(zeros, 1) != Hash(zeros, 2) && Hash(zeros, 2) != Hash(zeros, 4), "words of zero still count");
}

void TestSpread() {
	Section("Every bit counts; the spread; collisions");
	std::mt19937 random(2);
	std::uint32_t key[kKeyWords];
	KeyLike(random, key);
	const std::uint32_t base = Hash(key, kKeyWords);
	int changed = 0;
	std::uint64_t flipped = 0;
	for (std::size_t bit = 0; bit < kKeyWords * 32; ++bit) {
		key[bit / 32] ^= 1u << (bit % 32);
		const std::uint32_t h = Hash(key, kKeyWords);
		changed += h != base ? 1 : 0;
		flipped += static_cast<std::uint64_t>(std::popcount(h ^ base));
		key[bit / 32] ^= 1u << (bit % 32);
	}
	const double meanFlipped = static_cast<double>(flipped) / (kKeyWords * 32);
	std::printf("    one input bit flips %.1f of the 32 output bits in the mean\n", meanFlipped);
	Check(changed == kKeyWords * 32, "each of the key's 640 bits changes the hash");
	Check(meanFlipped > 14.0 && meanFlipped < 18.0, "about half the output bits flip for one input bit");

	// 1 024 keys into 2 048 slots (the waiting records' table at its fullest): the longest run of taken slots bounds a probe.
	std::vector<unsigned char> taken(2048, 0);
	std::vector<std::uint32_t> hashes;
	for (int i = 0; i < 20000; ++i) {
		KeyLike(random, key);
		const std::uint32_t h = Hash(key, kKeyWords);
		hashes.push_back(h);
		if (i < 1024) {
			std::uint32_t slot = h & 2047u;
			while (taken[slot] != 0) {
				slot = (slot + 1) & 2047u;
			}
			taken[slot] = 1;
		}
	}
	int longest = 0;
	int run = 0;
	for (int i = 0; i < 4096; ++i) {
		run = taken[i & 2047] != 0 ? run + 1 : 0;
		longest = std::max(longest, run);
	}
	std::printf("    1 024 keys in 2 048 slots: the longest run of taken slots is %d\n", longest);
	Check(longest < 40, "no long run of taken slots at half load");
	std::sort(hashes.begin(), hashes.end());
	const int collisions = static_cast<int>(hashes.size() - static_cast<std::size_t>(std::unique(hashes.begin(), hashes.end()) - hashes.begin()));
	Check(collisions <= 1, "20 000 keys shaped like the instancing's: no more than one pair with the same hash (0.05 expected)");
}

void TestTime() {
	Section("The time against FNV-1a a byte at a time (this machine, this build)");
	std::mt19937 random(3);
	std::vector<std::uint32_t> keys(4096 * kKeyWords);
	for (std::size_t i = 0; i < 4096; ++i) {
		KeyLike(random, &keys[i * kKeyWords]);
	}
	double ns[2] = {1e9, 1e9};
	std::uint32_t sink = 0;
	for (int which = 0; which < 2; ++which) {
		for (int round = 0; round < 15; ++round) {
			const auto t0 = std::chrono::steady_clock::now();
			for (int pass = 0; pass < 20; ++pass) {
				for (std::size_t i = 0; i < 4096; ++i) {
					sink += which == 0 ? Fnv1aBytes(&keys[i * kKeyWords], kKeyWords) : Hash(&keys[i * kKeyWords], kKeyWords);
				}
			}
			const double each = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / (20.0 * 4096.0);
			ns[which] = std::min(ns[which], each);
		}
	}
	std::printf("    a key of 20 words: FNV-1a by bytes %.1f ns, the word hash %.1f ns (%.1fx), the best of 15 rounds (%u)\n", ns[0], ns[1], ns[0] / ns[1], sink);
	Check(ns[1] < ns[0], "the word hash is the faster one");
}

}  // namespace

int main() {
	TestValues();
	TestSpread();
	TestTime();
	return Failures();
}
