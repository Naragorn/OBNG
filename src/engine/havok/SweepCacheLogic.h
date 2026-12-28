#pragma once
// The broad phase's end points inside one box, in order, without a sort - the
// decisions, over plain values ([Route] SweepCache in the plugin's
// SweepCache.cpp).
//
// hk3AxisSweep::calcAabbCache 0x008E5950 (read 0x008E5950-0x008E61D1; vtable
// call of Actor::LineOfSight 0x005F2820 and of the grouped ray cast) collects
// the bodies whose boxes overlap a query box and writes, for each axis, their
// two end points in the order of their values between two sentinels, so that
// the rays cast next walk these few instead of the whole world's. It
//   1. turns the box into 16-bit values (offset, scale, clip, bias; the lower
//      corner's bit 0 cleared, the upper one's set),
//   2. walks the x axis' end points up to the box and flips one bit a point,
//      then tests y and z for every bit set,
//   3. copies the end points and runs a quicksort (0x008E1200) an axis.
// In a fight of fifty with Better Cities: 30 calls a frame, 18-21 us each
// (measured on the Steam Deck, 2026-12-28).
//
// The rebuild: a body carries the positions of its end points in the sorted
// axes, so
//   - "overlaps" is six comparisons of positions, done for four bodies at a
//     time (no walk of the axis),
//   - the order is the order of the positions: one bit a position is set, and
//     the set bits are read from the lowest up (no sort).
// The same bodies, the same values at the same places. The one freedom: points
// with the same value stand in the axis' own order, where the quicksort leaves
// them in an order of its own; a cast without the cache meets them in the
// axis' order too. The check compares runs of equal values as sets, and asks
// every sight check three times: twice with the original's cache, the third
// time in turn with the rebuild's and with the original's. The game's own
// answer changes now and then when it is asked again (measured), so what
// counts is that the third answer changes no more often with the rebuild's.
//
// Refused (the original runs): an axis with more end points than a signed
// 16-bit position holds, and a box past the last sentinel's value.
//
// 64-bit clean: the handle of a body is a std::uint32_t, never followed.

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#include <emmintrin.h>

namespace obng::engine::havok::sweep_cache {

struct EndPoint {
	std::uint16_t value;  // bit 0: the upper end
	std::uint16_t node;
};
static_assert(sizeof(EndPoint) == 4);

// Positions into the three axes' end points (hkBpNode, read from the tests at 0x008E5E12-0x008E5ED6 and the copies at
// 0x008E6026-0x008E60F1).
struct Node {
	std::uint16_t minY, minZ, maxY, maxZ, minX, maxX;
	std::uint32_t handle;  // bit 0: a marker, no body
};
static_assert(sizeof(Node) == 16 && offsetof(Node, minX) == 8 && offsetof(Node, handle) == 12);

struct Axis {
	const EndPoint* points = nullptr;  // sorted by value; the first and the last are sentinels
	std::uint32_t count = 0;
};

struct Sweep {
	const Node* nodes = nullptr;  // the first is the sentinels'
	std::uint32_t nodeCount = 0;
	Axis axes[3];  // x, y, z
};

struct Box {
	std::uint32_t low[3];
	std::uint32_t high[3];
};

struct Result {
	bool done = false;
	std::uint32_t bodies = 0;
};

constexpr std::uint32_t kPointsAtMost = 0x7FFF;
constexpr EndPoint kFirst{0, 0};
constexpr EndPoint kLast{0xFFFC, 0};

// The end points an axis of the cache holds.
constexpr std::uint32_t PointsFor(std::uint32_t bodies) { return bodies * 2 + 2; }

// One corner in the axes' 16-bit values, as the original computes it: the four constants are the EXE's (65532 at
// 0x00B2FC70, 0 at 0x00A9A660, 65536 at 0x00A9A650, the shift by 7 leaves the sum's whole part).
inline void ToValues(const float* corner, const float* offset, const float* scale, std::uint32_t out[3]) {
	__m128 v = _mm_mul_ps(_mm_add_ps(_mm_loadu_ps(corner), _mm_loadu_ps(offset)), _mm_loadu_ps(scale));
	v = _mm_max_ps(_mm_min_ps(v, _mm_set1_ps(65532.0f)), _mm_setzero_ps());
	const __m128i bits = _mm_srli_epi32(_mm_castps_si128(_mm_add_ps(v, _mm_set1_ps(65536.0f))), 7);
	alignas(16) std::uint32_t whole[4];
	_mm_store_si128(reinterpret_cast<__m128i*>(whole), bits);
	for (int a = 0; a < 3; ++a) {
		out[a] = whole[a] & 0xFFFFu;
	}
}

inline Box ToBox(const float* low, const float* high, const float* offsetLow, const float* offsetHigh, const float* scale) {
	Box box;
	ToValues(low, offsetLow, scale, box.low);
	ToValues(high, offsetHigh, scale, box.high);
	for (int a = 0; a < 3; ++a) {
		box.low[a] &= 0xFFFEu;
		box.high[a] |= 1u;
	}
	return box;
}

// The first position behind the first sentinel whose value is not below `value`; `count` when there is none.
inline std::uint32_t FirstNotBelow(const Axis& axis, std::uint32_t value) {
	const EndPoint* end = axis.points + axis.count;
	return static_cast<std::uint32_t>(std::lower_bound(axis.points + 1, end, value, [](const EndPoint& p, std::uint32_t v) { return p.value < v; }) -
	                                  axis.points);
}

// Positions noted in any order, read from the lowest up. Only the 32 summary words are cleared; a word is written when
// its first bit comes.
class Positions {
public:
	void Set(std::uint32_t position) {
		const std::uint32_t word = position >> 5;
		const std::uint32_t bit = 1u << (position & 31);
		std::uint32_t& summary = summary_[word >> 5];
		const std::uint32_t mark = 1u << (word & 31);
		words_[word] = (summary & mark) != 0 ? words_[word] | bit : bit;
		summary |= mark;
	}

	template <class Visit>
	void ForEach(Visit visit) const {
		for (std::uint32_t s = 0; s < 32; ++s) {
			for (std::uint32_t marks = summary_[s]; marks != 0; marks &= marks - 1) {
				const std::uint32_t word = s * 32 + static_cast<std::uint32_t>(std::countr_zero(marks));
				for (std::uint32_t bits = words_[word]; bits != 0; bits &= bits - 1) {
					visit(word * 32 + static_cast<std::uint32_t>(std::countr_zero(bits)));
				}
			}
		}
	}

private:
	std::uint32_t summary_[32] = {};
	std::uint32_t words_[1024];  // written before it is read, see Set
};

// Which of four bodies overlap: bit i for nodes[i]. `top` holds the highest lower-end position that still overlaps,
// `bottom` the lowest upper-end position; the lanes that are not asked hold the signed limits.
inline unsigned OverlapOfFour(const Node* nodes, __m128i top, __m128i bottom) {
	__m128i out[4];
	for (int i = 0; i < 4; ++i) {
		const __m128i node = _mm_loadu_si128(reinterpret_cast<const __m128i*>(nodes + i));
		out[i] = _mm_or_si128(_mm_cmpgt_epi16(node, top), _mm_cmpgt_epi16(bottom, node));
	}
	const __m128i any = _mm_packs_epi16(_mm_packs_epi16(out[0], out[1]), _mm_packs_epi16(out[2], out[3]));
	return static_cast<unsigned>(_mm_movemask_ps(_mm_castsi128_ps(_mm_cmpeq_epi32(any, _mm_setzero_si128()))));
}

// Writes the three axes of the cache: axis a's points from out + a * PointsFor(bodies), as the original lays them out.
// `out` has room for every body (hk3AxisSweep::getAabbCacheSize 0x008E1040).
inline Result Build(const Sweep& sweep, const Box& box, EndPoint* out) {
	std::uint32_t from[3];
	std::uint32_t to[3];
	for (int a = 0; a < 3; ++a) {
		const Axis& axis = sweep.axes[a];
		if (axis.count < 2 || axis.count > kPointsAtMost) {
			return {};
		}
		from[a] = FirstNotBelow(axis, box.low[a]);
		to[a] = FirstNotBelow(axis, box.high[a]);
		if (to[a] >= axis.count) {
			return {};
		}
	}
	constexpr short kAny = 0x7FFF;
	constexpr short kNone = -0x8000;
	const auto lane = [](std::uint32_t v) { return static_cast<short>(v); };
	const __m128i top = _mm_setr_epi16(lane(to[1] - 1), lane(to[2] - 1), kAny, kAny, lane(to[0] - 1), kAny, kAny, kAny);
	const __m128i bottom = _mm_setr_epi16(kNone, kNone, lane(from[1]), lane(from[2]), kNone, lane(from[0]), kNone, kNone);

	Positions positions[3];
	std::uint32_t bodies = 0;
	const auto note = [&](const Node& n) {
		if ((n.handle & 1u) != 0) {
			return;
		}
		++bodies;
		positions[0].Set(n.minX);
		positions[0].Set(n.maxX);
		positions[1].Set(n.minY);
		positions[1].Set(n.maxY);
		positions[2].Set(n.minZ);
		positions[2].Set(n.maxZ);
	};
	std::uint32_t i = 1;  // the first node holds the sentinels
	for (; i + 4 <= sweep.nodeCount; i += 4) {
		for (unsigned hits = OverlapOfFour(sweep.nodes + i, top, bottom); hits != 0; hits &= hits - 1) {
			note(sweep.nodes[i + static_cast<unsigned>(std::countr_zero(hits))]);
		}
	}
	for (; i < sweep.nodeCount; ++i) {
		const Node& n = sweep.nodes[i];
		if (n.minX < to[0] && n.maxX >= from[0] && n.minY < to[1] && n.maxY >= from[1] && n.minZ < to[2] && n.maxZ >= from[2]) {
			note(n);
		}
	}
	for (int a = 0; a < 3; ++a) {
		const EndPoint* points = sweep.axes[a].points;
		*out++ = kFirst;
		positions[a].ForEach([&](std::uint32_t position) { *out++ = points[position]; });
		*out++ = kLast;
	}
	return {true, bodies};
}

enum class Same { kBits, kUpToTies, kNo };

// Two axes of a cache: the same values at the same places, and in every run of one value the same bodies.
inline Same Compare(const EndPoint* a, const EndPoint* b, std::uint32_t count) {
	Same same = Same::kBits;
	for (std::uint32_t i = 0; i < count;) {
		std::uint32_t end = i + 1;
		while (end < count && a[end].value == a[i].value) {
			++end;
		}
		for (std::uint32_t j = i; j < end; ++j) {
			if (b[j].value != a[i].value) {
				return Same::kNo;
			}
			if (b[j].node == a[j].node) {
				continue;
			}
			same = Same::kUpToTies;
			const auto of = [&](const EndPoint* p) { return std::count_if(p + i, p + end, [&](const EndPoint& e) { return e.node == a[j].node; }); };
			if (of(a) != of(b)) {
				return Same::kNo;
			}
		}
		i = end;
	}
	return same;
}

struct Counts {
	std::uint64_t calls = 0;
	std::uint64_t nodes = 0;
	std::uint64_t bodies = 0;
	std::uint64_t refused = 0;
	std::uint64_t compared = 0;
	std::uint64_t ties = 0;
	std::uint64_t mismatches = 0;
	std::uint64_t sights = 0;  // sight checks asked three times
	std::uint64_t originalChanged = 0;  // the original's second answer is not its first
	std::uint64_t thirdRebuilt = 0;  // of them the third time with the rebuild's cache
	std::uint64_t otherRebuilt = 0;  // its answer is not the second one
	std::uint64_t otherOriginal = 0;  // the same with the original's cache the third time
};

inline void FormatSummary(const Counts& c, bool check, char* line, std::size_t size) {
	const double calls = c.calls != 0 ? static_cast<double>(c.calls) : 1.0;
	const int used = std::snprintf(line, size, "Route: sweep cache 0x008E5950%s - %llu caches, %.0f nodes and %.1f bodies inside a cache; %llu left to the original",
	                               check ? " (check)" : "", static_cast<unsigned long long>(c.calls), static_cast<double>(c.nodes) / calls,
	                               static_cast<double>(c.bodies) / calls, static_cast<unsigned long long>(c.refused));
	if (check && used > 0 && static_cast<std::size_t>(used) < size) {
		std::snprintf(line + used, size - static_cast<std::size_t>(used), "; compared %llu, %llu with equal values in another order, %llu mismatches; %llu sight checks asked again: the second answer another in %llu; the third in %llu of %llu with the rebuild's cache, in %llu of %llu with the original's",
		              static_cast<unsigned long long>(c.compared), static_cast<unsigned long long>(c.ties), static_cast<unsigned long long>(c.mismatches),
		              static_cast<unsigned long long>(c.sights), static_cast<unsigned long long>(c.originalChanged), static_cast<unsigned long long>(c.otherRebuilt),
		              static_cast<unsigned long long>(c.thirdRebuilt), static_cast<unsigned long long>(c.otherOriginal), static_cast<unsigned long long>(c.sights - c.thirdRebuilt));
	}
}

}  // namespace obng::engine::havok::sweep_cache
