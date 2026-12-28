// Differential test against the shipped x87 function, run from the
// locally mapped image. The test only supplies input arrays and a cookie.
#include "Check.h"
#include "ExeImage.h"
#include "engine/render/DecalTriangle.h"

#include <array>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>

namespace {
namespace d = obng::engine::render::decal;
namespace eng = d::engine;
namespace image = obng::tests::exe_image;

using Original = std::uint8_t(__thiscall*)(void*, std::uint32_t, std::int32_t, std::uint32_t, eng::Handle, eng::Handle, eng::Handle);

constexpr std::array<std::uint32_t, 17> kEdges{
	0, 0x80000000u, 1, 0x80000001u, 0x800000u, d::kOne-1, d::kOne, d::kOne+1, 0xbf800000u,
	d::kPlane-1, d::kPlane, d::kPlane+1, d::kInfinite, 0xff800000u, 0x7fc00003u, 0xff800001u, 0x7f7fffffu};

std::array<d::Point, 65536> points;
std::array<std::uint16_t, 65536> mapping;
std::array<std::uint16_t, 3*17> indices;

std::uint32_t Handle(const void* p) {
	static_assert(sizeof(std::uintptr_t) == sizeof(eng::Handle));
	return static_cast<eng::Handle>(reinterpret_cast<std::uintptr_t>(p));
}

std::uint32_t Coordinate(std::mt19937& rng) {
	return rng()%3 == 0 ? static_cast<std::uint32_t>(rng()) : kEdges[rng()%kEdges.size()];
}

bool MatchesImage() {
	constexpr std::uint8_t threshold[]{0x00,0x00,0x00,0xa0,0x99,0x99,0xb9,0x3f};
	constexpr std::uint8_t epilogue[]{0x83,0xc4,0x10,0xc2,0x18,0x00};
	return image::BytesAre(eng::kAddress, eng::kEntry, sizeof(eng::kEntry)) &&
	       image::BytesAre(0x00A2FC80, threshold, sizeof(threshold)) &&
	       image::BytesAre(0x0056CCCC, epilogue, sizeof(epilogue));
}

void Compare(std::uint16_t cw) {
	std::mt19937 rng(cw);
	for (auto& i : mapping) i = static_cast<std::uint16_t>(rng());
	for (auto& p : points) p = {Coordinate(rng), Coordinate(rng), Coordinate(rng)};
	const auto original = reinterpret_cast<Original>(eng::kAddress);
	std::uint16_t saved;
	asm volatile("fnstcw %0" : "=m"(saved));
	asm volatile("fldcw %0" : : "m"(cw));
	unsigned mismatches = 0, accepted = 0;
	constexpr unsigned count = 150000;
	for (unsigned i = 0; i != count; ++i) {
		const std::uint32_t triangle = rng()%17;
		const std::int32_t base = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(rng()));
		const std::uint32_t strip = (i&1) ? 0x7fu : 0x100u;
		const auto first = (strip&255) ? triangle : triangle*3;
		for (unsigned j = 0; j < 3; ++j) indices[first+j] = static_cast<std::uint16_t>(rng());
		eng::Input input{Handle(indices.data()), Handle(points.data()), i&2 ? Handle(mapping.data()) : 0};
		const auto expected = original(&input, triangle, base, strip, input.indices, input.coordinates, input.vertexMap);
		const bool result = d::Triangle(input, triangle, base, (strip&255) != 0);
		mismatches += expected != result;
		accepted += expected;
	}
	asm volatile("fnclex; fldcw %0" : : "m"(saved));
	std::printf("  CW %04X, %u of %u accepted, %u different\n", cw, accepted, count, mismatches);
	Check(accepted && accepted < count && !mismatches, "original and rebuild agree on both outcomes");
}
}  // namespace

int main() {
	std::string where;
	if (!image::Map(&where) || !MatchesImage()) {
		std::printf("SKIPPED: expected the Steam 1.2.0416 reference at %s\n", where.c_str());
		return 77;
	}
	Section("Projected effect triangles against 0x0056CB70");
	std::array<std::uint8_t, eng::kCodeSize> code;
	std::memcpy(code.data(), reinterpret_cast<const void*>(eng::kAddress), code.size());
	Check(eng::OriginalBody(code.data()), "accept the original function");
	code[code.size()/2] ^= 1;
	Check(!eng::OriginalBody(code.data()), "refuse a changed instruction past the entry");
	Compare(0x007f);
	Compare(0x0c7f);
	return Failures();
}
