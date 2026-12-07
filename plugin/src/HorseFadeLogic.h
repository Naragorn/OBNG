#pragma once
// [Fix] HorseFade=0|1|2 (CrashFixLogic.h has the modes): the horse fade pointer left on a destroyed horse.
//
// Read 2026-12-07 in Oblivion.exe 1.2.0.416 (llvm-objdump of the original) and tes4decomp-public
// (Oblivion/AI/PlayerCharacter.cpp:8590-8655 and 10675-10682, Oblivion/AI/Actor.cpp:13137):
// - pHorseAlpha 0x00B3BB00 (an Actor*) is set to the ridden horse while the chase camera fades the player out or in
//   (PlayerCharacter::UpdateChaseCamera 0x0065F080: the writes at 0x0065F53D and 0x0065F5A9) and cleared only at
//   0x0065F61B (the dismounted horse's fade back in reached 1) and at 0x0066BA71 (PlayerCharacter::UpdateCamera's
//   caster removal while mounted). The address occurs 6 times in the binary: these four writes and two reads.
// - After a dismount, UpdateChaseCamera calls Actor::UpdateAlpha 0x005EE1B0 through it every frame (0x0065F5CC:
//   mov ecx,[0x00B3BB00]; test; je; ... call 0x005EE1B0 at 0x0065F607) until the fade is back at 1 (0.25 s at
//   4 a second), and UpdateAlpha compares every actor with it (0x005EE368, no read through it).
// - Nothing clears it when the horse is freed. So a horse destroyed while the pointer is on it - during that fade,
//   or while the fade waits because the chase camera is not running (first person) - leaves the pointer dangling,
//   and the next third-person chase camera update calls UpdateAlpha on freed memory (derived).
//
// The fix, where the pointer would outlive its horse: after every reference's destructor ~TESObjectREFR 0x004E2920
// (every reference passes it, ReferenceTeardown.h), a pointer still on the destroyed reference is cleared - what
// the game itself does when the fade ends. Mode 1 only logs that case. Class: a fix (no rebuild).

#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "CrashFixLogic.h"

namespace obng::plugin::horse_fade {

enum class Action { kNone, kLog, kClear };

// `horseAlpha`: the pointer's value now; `gone`: the reference whose destructor just ran.
constexpr Action Decide(crash_fix::Mode mode, std::uint32_t horseAlpha, std::uint32_t gone) {
	if (mode == crash_fix::Mode::kOff || gone == 0 || horseAlpha != gone) {
		return Action::kNone;
	}
	return mode == crash_fix::Mode::kFix ? Action::kClear : Action::kLog;
}

struct Counts {
	std::uint64_t references = 0;  // reference destructors seen
	std::uint64_t cases = 0;       // of them the horse the pointer was on
	std::uint64_t cleared = 0;     // pointers cleared (mode 2)
};

inline int FormatSummary(const Counts& c, crash_fix::Mode mode, char* out, std::size_t size) {
	return std::snprintf(out, size, "Fix: horse fade (%s) - %llu references destroyed, %llu was the fading horse, %llu pointer cleared",
	                     crash_fix::ModeName(mode), static_cast<unsigned long long>(c.references), static_cast<unsigned long long>(c.cases),
	                     static_cast<unsigned long long>(c.cleared));
}

}  // namespace obng::plugin::horse_fade
