#pragma once

// The kind of a program object, asked once per object (DrawInstancingDevice.cpp
// ProgramKindOf): a small open-addressing table by the object's identity, a
// 32-bit handle. The engine makes its programs once, from the shader packages.
//
// A stereo twin ([Route] StereoTwin, StereoTwin.h) is classified by its
// original's code: the twin is the original plus the second eye's shift, and
// it stays bound after the second eye (stage 1b), so the instancing's learner
// and its emission check find it where the engine bound the original. Taken by
// its own code, every twin was "none": on 2026-12-03 every pass went "not
// predicted" and no group was drawn instanced while the twin was on
// (docs/decomp-audit-2026-12-03.md, block 5).

#include <cstdint>

namespace obng::plugin::draw_instancing {

struct ProgramMemo {
	std::uint32_t object = 0;  // 0: a free slot
	std::uint8_t kind = 0;
};

// A power of two: the programs the engine binds in the eye passes and their
// twins (54 - 58 twins in the Anvil harbour).
constexpr std::uint32_t kProgramMemos = 256;

// The memoised kind of object: originalOf(object) -> the object whose code
// decides (a twin's original, else the object itself), classify(that) -> the
// kind. Asked once per object; when the table is full, asked every time.
// The zero object (no program bound) is kind 0.
template <class OriginalOf, class Classify>
std::uint8_t MemoisedKind(ProgramMemo (&memo)[kProgramMemos], std::uint32_t object, OriginalOf originalOf, Classify classify) {
	if (object == 0) {
		return 0;
	}
	const std::uint32_t start = (object >> 4) & (kProgramMemos - 1);  // heap blocks: the low bits are alignment
	for (std::uint32_t probe = 0; probe < kProgramMemos; ++probe) {
		ProgramMemo& m = memo[(start + probe) & (kProgramMemos - 1)];
		if (m.object == object) {
			return m.kind;
		}
		if (m.object == 0) {
			m.object = object;
			m.kind = classify(originalOf(object));
			return m.kind;
		}
	}
	return classify(originalOf(object));
}

}  // namespace obng::plugin::draw_instancing
