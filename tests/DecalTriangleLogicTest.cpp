#include "Check.h"
#include "engine/render/DecalTriangleLogic.h"

#include <array>
#include <bit>
#include <cstdint>
#include <limits>
#include <random>

namespace {
namespace d = obng::engine::render::decal;
using d::Point;

constexpr Point P(float x, float y, float z) {
	return {std::bit_cast<std::uint32_t>(x), std::bit_cast<std::uint32_t>(y), std::bit_cast<std::uint32_t>(z)};
}

struct Fake {
	std::array<std::uint16_t, 6> ib;
	std::array<std::uint16_t, 4> mapping;
	bool mapped;
	std::uint16_t Index(unsigned i) const { return ib.at(i); }
	bool Mapped() const { return mapped; }
	std::uint16_t Map(std::uint16_t i) const { return mapping.at(i); }
	Point At(std::uint16_t i) const { return P(i == 1 ? .5f : 0.f, .75f, 1.f); }
};

void Topology() {
	Fake data{{0,1,0,0,0,0}, {1,0,2,3}, false};
	Check(d::Triangle(data, 0, 0, false), "first triangle contains the interior vertex");
	Check(!d::Triangle(data, 1, 0, false), "list advances by three");
	Check(d::Triangle(data, 1, 0, true), "strip advances by one");
	data.mapped = true;
	Check(d::Triangle(data, 1, 0, false), "optional vertex map");
	Check(!d::Triangle(data, 1, 1, false), "shift before mapping");
	data.ib = {65535,65535,65535,1,1,1};
	Check(d::Triangle(data, 0, 1, false), "16-bit positive wrap before mapping");
	Check(d::Triangle(data, 1, -1, false), "negative base before mapping");
	Check(d::Shift(0, -1) == 65535 && d::Shift(55, 65536) == 55, "low word only");
}

void Boundaries() {
	constexpr float inf = std::numeric_limits<float>::infinity(), nan = std::numeric_limits<float>::quiet_NaN();
	const Point zero{};
	const Point front = P(0.f, 1.f, .5f);
	const Point left = P(-1.f, .2f, 0.f), right = P(1.1f, 0.f, 0.f);
	Check(!d::Keep(zero, P(.5f, .5f, .1f), zero), "plane is strict");
	Check(d::Keep(zero, Point{d::kOne-1, 1, d::kPlane+1}, zero), "one ULP in, including a subnormal");
	Check(!d::Keep(front, left, P(1.f, 0.f, 0.f)), "touching a boundary does not cross it");
	Check(d::Keep(front, left, right), "the front point need not be an endpoint of a crossing");
	Check(!d::Keep(zero, left, right), "a crossing alone is insufficient");
	Check(d::Keep(front, P(0.f, -inf, 0.f), P(0.f, inf, 0.f)), "unbounded vertical span");
	Check(!d::Keep(front, P(-0.f, nan, 0.f), right), "negative zero and NaN stay unordered or on the edge");
	Check(!d::Keep(front, P(-nan, 1.f, 1.f), right), "negative NaN does not cross");
	Check(!d::Keep(P(.5f, .5f, nan), zero, zero), "NaN cannot face the projector");
}

void Random() {
	std::mt19937 rng(0x2981);
	unsigned errors = 0;
	for (unsigned i = 0; i != 50000; ++i) {
		const auto bits = static_cast<std::uint32_t>(rng());
		const float x = std::bit_cast<float>(bits);
		errors += d::Below(bits) != (x < 0.f);
		errors += d::Above(bits) != (x > 1.f);
		errors += d::Front({0, 0, bits}) != (x > .1f);
		errors += d::Interior({bits, bits, 0}) != (x > 0.f && x < 1.f);
	}
	Check(errors == 0, "all bit classes against native ordered comparisons");
}
}  // namespace

int main() {
	Section("Projected triangle masks, map and strip topology");
	Topology();
	Boundaries();
	Random();
	return Failures();
}
