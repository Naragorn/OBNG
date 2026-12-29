// Check the square root used by NiBound::Merge against nearest-mode
// binary32 sqrt. All mantissas in [1,4) cover both exponent parities.
// Powers of four scale the input and root exactly. Include subnormals
// and samples at every exponent boundary separately.
#include "Check.h"
#include "engine/scene/SceneUpdateLogic.h"

#include <array>
#include <bit>
#include <cstdint>
#include <cstdio>

namespace {
using obng::engine::scene::scene_update::SqrtAsCrt;
using Bits = std::uint32_t;
constexpr Bits kBlock = 4096;

[[gnu::noinline]] Bits Nearest(Bits value) {
	return std::bit_cast<Bits>(_mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(std::bit_cast<float>(value)))));
}

[[gnu::noinline]] Bits Actual(Bits value) {
	return std::bit_cast<Bits>(SqrtAsCrt(std::bit_cast<float>(value)));
}

bool Equal(Bits start, Bits count, unsigned base) {
	std::array<Bits,kBlock> expected;
	_mm_setcsr(base);
	for (Bits i = 0; i < count; ++i) expected[i] = Nearest(start+i);
	for (unsigned r = 1; r <= 3; ++r) {
		_mm_setcsr(base | (r << 13));
		for (Bits i = 0; i < count; ++i) {
			const auto answer = Actual(start+i);
			if (expected[i] != answer) {
				std::printf("  mode %u input %08x expected %08x got %08x\n", r, start+i, expected[i], answer);
				return false;
			}
		}
	}
	return true;
}

bool Boundaries(unsigned base) {
	for (Bits e = 1; e < 255; ++e) {
		if (!Equal((e << 23) - 32, 64, base)) return false;
	}
	return Equal(0, 64, base) && Equal(0x7f7fffc0, 65, base) && Equal(0x80000000, 1, base);
}

bool Mantissas(unsigned base) {
	for (Bits i = 0; i < (1u << 24); i += kBlock) {
		if (!Equal(0x3f800000u+i, kBlock, base)) return false;
	}
	return true;
}
}  // namespace

int main() {
	Section("Nearest bound root under directed rounding");
	const unsigned saved = _mm_getcsr();
	const unsigned base = (saved | 0x1f80u) & ~(0x6000u | 0x8040u);
	const bool edges = Boundaries(base);
	const bool all = edges && Mantissas(base);
	_mm_setcsr(saved);
	Check(edges, "all exponent boundaries, signed zeros, subnormals and infinity");
	Check(all, "all 16,777,216 mantissas of two adjacent binades under down, up and toward zero");
	return Failures();
}
