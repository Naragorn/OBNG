#pragma once

#include "VolatilePackLogic.h"

#include <cstddef>
#include <cstring>

namespace obng::engine::render::volatile_pack {

// 0x0076FE20 iterates entries at +0x1C intervals. 0x0076F590 reads the
// selector and type. Include the rest of the declaration in the comparison.
struct Element {
	std::uint32_t reg, offset, selector, type, method, usage, index;
};
static_assert(sizeof(Element) == 0x1C);
static_assert(offsetof(Element, offset) == 4 && offsetof(Element, selector) == 8 && offsetof(Element, type) == 12);

inline constexpr std::uint32_t kLayoutLimit = 8;

struct Layout {
	std::uint32_t stride = 0;
	std::uint32_t count = 0;
	std::uint32_t software = 0;
	Element entries[kLayoutLimit]{};

	bool Matches(const Layout& other) const {
		return count && count <= kLayoutLimit && count == other.count && stride && stride == other.stride &&
		       software == other.software && std::memcmp(entries, other.entries, count * sizeof(Element)) == 0;
	}
};

// Both declarations measured in the Gold Road capture 20261221-122218.
// The saved binding exists only for this exact layout. No other pair of
// declarations has been proved equivalent, even if the stride matches.
inline constexpr Layout kHead{
    88, 8, 0,
    {{0, 0, 0, 2, 0, 0, 0}, {0, 12, 1, 2, 0, 1, 0}, {0, 24, 2, 4, 0, 2, 0}, {0, 28, 3, 2, 0, 3, 0},
     {0, 40, 4, 3, 0, 10, 0}, {0, 56, 5, 1, 0, 5, 0}, {0, 64, 0x80000000u, 2, 0, 6, 0}, {0, 76, 0x80000001u, 2, 0, 7, 0}}};

inline bool EquivalentPack(const Inputs& in, const Layout& next) {
	return in.declaration && in.packedDeclaration && in.buffersOwned && Decide(in) == Verdict::DeclarationChanged && kHead.Matches(next);
}

// Never dereference a remembered handle. Compare against the live partition,
// record and source arrays on every proposed change of declaration.
struct Binding {
	Handle chip, buffer, owner, skin, partition, indexBuffer, device;
	Handle textures, extra, weights, map, indices, triangles, colours;
	std::uint32_t vertices, stride, bones;

	bool operator==(const Binding&) const = default;

	bool Matches(const Binding& next) const {
		return chip && buffer && owner && skin && partition && indexBuffer && device && vertices && stride && *this == next;
	}
};

}  // namespace obng::engine::render::volatile_pack
