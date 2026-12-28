#pragma once

// Class A. Triangle coverage for projected effects. Pure input bits keep
// comparison semantics independent of host rounding and denormal modes.
#include <cstdint>

namespace obng::engine::render::decal {

struct Point {
	std::uint32_t u;
	std::uint32_t v;
	std::uint32_t facing;
};
static_assert(sizeof(Point) == 12);

constexpr std::uint32_t kOne = 0x3f800000u;
constexpr std::uint32_t kInfinite = 0x7f800000u;
constexpr std::uint32_t kPlane = 0x3dcccccdu;

// Inclusive upper bound, exclusive lower bound. Unsigned subtraction
// excludes both signed zeros and both signs of NaNs in the ranges below.
constexpr unsigned InRange(std::uint32_t bits, std::uint32_t lo, std::uint32_t hi) {
	return bits - (lo + 1u) < hi - lo;
}

constexpr unsigned Front(Point p) {
	return InRange(p.facing, kPlane, kInfinite);
}

constexpr unsigned Interior(Point p) {
	return InRange(p.u, 0, kOne-1) & InRange(p.v, 0, kOne-1);
}

constexpr unsigned Below(std::uint32_t bits) {
	return InRange(bits, 0x80000000u, 0xff800000u);
}

constexpr unsigned Above(std::uint32_t bits) {
	return InRange(bits, kOne, kInfinite);
}

constexpr unsigned Crosses(std::uint32_t a, std::uint32_t b, std::uint32_t c) {
	return (Below(a) | Below(b) | Below(c)) & (Above(a) | Above(b) | Above(c));
}

constexpr bool Keep(Point a, Point b, Point c) {
	const unsigned fa = Front(a), fb = Front(b), fc = Front(c);
	if (!(fa | fb | fc)) return false;
	const unsigned covered = (fa & Interior(a)) | (fb & Interior(b)) | (fc & Interior(c));
	// For a crossing the front-facing vertex can be a third vertex.
	return (covered | Crosses(a.u, b.u, c.u) | Crosses(a.v, b.v, c.v)) != 0;
}

constexpr std::uint16_t Shift(std::uint16_t index, std::int32_t base) {
	return static_cast<std::uint16_t>(index + static_cast<std::uint32_t>(base));
}

// Input owns the handles. The base is added in a 16-bit lane before
// applying an optional vertex map, even for a negative base.
template <class Input>
inline bool Triangle(const Input& data, std::uint32_t triangle, std::int32_t base, bool strip) {
	const std::uint32_t first = strip ? triangle : 3u * triangle;
	auto i = Shift(data.Index(first), base);
	auto j = Shift(data.Index(first+1), base);
	auto k = Shift(data.Index(first+2), base);
	if (data.Mapped()) {
		i = data.Map(i);
		j = data.Map(j);
		k = data.Map(k);
	}
	return Keep(data.At(i), data.At(j), data.At(k));
}

}  // namespace obng::engine::render::decal
