// Compare the Steam 1.2.0416 triangle function with the class A rebuild.
// clang++ -m32 -std=c++20 -O3 -msse2 -mfpmath=sse -ffp-contract=off -Isrc -Itests
//         tools/bench/decal-bench.cpp -o build-tests/decal-bench
// Set OBNG_ORACLE_EXE to the reference Oblivion.exe. No game process required.
// This times batches of synthetic triangles. A worst batch is not a worst frame.

#include "ExeImage.h"
#include "engine/render/DecalTriangle.h"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <random>
#include <string>

namespace {
namespace d = obng::engine::render::decal;
namespace eng = d::engine;
using Clock = std::chrono::steady_clock;
using Function = std::uint8_t(__thiscall*)(void*, std::uint32_t, std::int32_t, std::uint32_t,
                                           eng::Handle, eng::Handle, eng::Handle);

constexpr unsigned kCount = 65536;
constexpr int kRounds = 40;
std::array<d::Point, kCount> points;
std::array<std::uint16_t, kCount> mapping;
std::array<std::uint16_t, 3 * kCount> indices;

eng::Handle Handle(const void* p) {
	static_assert(sizeof(std::uintptr_t) == sizeof(eng::Handle));
	return static_cast<eng::Handle>(reinterpret_cast<std::uintptr_t>(p));
}

[[gnu::noinline]] std::uint8_t __thiscall Candidate(void*, std::uint32_t t, std::int32_t base, std::uint32_t strip,
                                                    eng::Handle idx, eng::Handle pos, eng::Handle map) {
	return d::Triangle(eng::Input{idx, pos, map}, t, base, (strip & 255) != 0);
}

std::uint32_t Bits(float value) {
	return std::bit_cast<std::uint32_t>(value);
}

// 0 a grid with contiguous front and back strips, 1 the grid with mixed
// facing, 2 scattered coordinates and shuffled map. Edges wrap at 16 bits.
void Prepare(int scene) {
	std::mt19937 rng(31 + scene);
	std::uniform_real_distribution<float> f(-1, 1);
	for (unsigned i = 0; i < kCount; ++i) {
		float u = f(rng), v = f(rng), z = f(rng);
		if (scene < 2) {
			u = float(i % 256) / 255.f * 10 - 4.5f;
			v = float(i / 256) / 255.f * 10 - 4.5f;
			if (scene == 0) z = (i & 4096) ? .6f : -.6f;
		}
		points[i] = {Bits(u), Bits(v), Bits(z)};
		indices[3*i] = i;
		indices[3*i+1] = i + 1;
		indices[3*i+2] = i + 256;
		mapping[i] = scene == 2 ? rng() % kCount : i;
	}
}

[[gnu::noinline]] double Cost(Function fn, bool mappedStrip, unsigned* sum) {
	const auto idx = Handle(indices.data()), pos = Handle(points.data());
	const auto lut = mappedStrip ? Handle(mapping.data()) : 0;
	unsigned hit = 0;
	const auto start = Clock::now();
	for (unsigned i = 0; i < kCount; ++i) hit += fn(nullptr, i, 0, mappedStrip, idx, pos, lut);
	const auto stop = Clock::now();
	*sum = hit;
	return std::chrono::duration<double, std::nano>(stop - start).count() / kCount;
}

bool Bench(int scene, bool mappedStrip) {
	const Function functions[2] = {reinterpret_cast<Function>(eng::kAddress), Candidate};
	double total[2]{}, peak[2]{};
	unsigned hits[2]{};
	for (int round = -2; round != kRounds; ++round) {
		for (int p = 0; p != 2; ++p) {
			const auto k = (round & 1) ^ p;
			const double v = Cost(functions[k], mappedStrip, &hits[k]);
			if (round >= 0) {
				total[k] += v;
				peak[k] = std::max(peak[k], v);
			}
		}
		if (hits[0] != hits[1]) {
			std::fprintf(stderr, "scene %d accepted %u vs %u triangles\n", scene, hits[0], hits[1]);
			return false;
		}
	}
	std::printf("scene %d %s hits %u original mean %.3f worst %.3f new mean %.3f worst %.3f ns/triangle\n",
	            scene, mappedStrip ? "mapped strip" : "list", hits[0], total[0]/kRounds, peak[0], total[1]/kRounds, peak[1]);
	return true;
}
}  // namespace

int main() {
	std::string where;
	if (!obng::tests::exe_image::Map(&where) || !eng::OriginalBody(reinterpret_cast<const std::uint8_t*>(eng::kAddress))) {
		std::fprintf(stderr, "Expected the reference triangle function in %s\n", where.c_str());
		return 77;
	}
	for (int scene = 0; scene != 3; ++scene) {
		Prepare(scene);
		if (!Bench(scene, false) || !Bench(scene, true)) return 1;
	}
	return 0;
}
