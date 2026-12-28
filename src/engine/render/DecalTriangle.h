#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "DecalTriangleLogic.h"

namespace obng::engine::render::decal::engine {

// Steam 1.2.0416, BSTempEffectGeometryDecal::ShouldAddTriangle.
// The call from InitializeUsingADG at 0x0056E2D5 and the separate
// InitializeUsingData call at 0x0056F36E both resolve here. The NiPoint3
// layout and argument order also agree with the PC1.2.1 declarations.
inline constexpr std::uint32_t kAddress = 0x0056CB70;
inline constexpr std::uint8_t kEntry[] = {0x83,0xec,0x10,0xa1,0xac,0x0a,0xb3,0x00};

// Refuse a modification anywhere inside the function, even when both
// callers and its first instructions still match. Checked once at install.
inline constexpr std::size_t kCodeSize = 0x0056CCD2 - kAddress;
static_assert(kCodeSize == 354);
inline bool OriginalBody(const std::uint8_t* bytes) {
	std::uint32_t hash = 2166136261u;
	for (std::size_t i = 0; i != kCodeSize; ++i) {
		hash = (hash ^ bytes[i]) * 16777619u;
	}
	return hash == 0x4e92180eu;
}

using Handle = std::uint32_t;
struct Input {
	Handle indices, coordinates, vertexMap;

	std::uint16_t Index(std::uint32_t i) const {
		return reinterpret_cast<const std::uint16_t*>(static_cast<std::uintptr_t>(indices))[i];
	}
	bool Mapped() const { return vertexMap != 0; }
	std::uint16_t Map(std::uint16_t i) const {
		return reinterpret_cast<const std::uint16_t*>(static_cast<std::uintptr_t>(vertexMap))[i];
	}
	Point At(std::uint16_t i) const {
		Point p;
		const auto address = static_cast<std::uintptr_t>(coordinates) + sizeof(Point) * i;
		std::memcpy(&p, reinterpret_cast<const void*>(address), sizeof(p));
		return p;
	}
};
static_assert(sizeof(Input) == 12 && sizeof(Handle) == 4);
static_assert(offsetof(Point, u) == 0 && offsetof(Point, v) == 4 && offsetof(Point, facing) == 8);

}  // namespace obng::engine::render::decal::engine
