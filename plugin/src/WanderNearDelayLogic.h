#pragma once
// [Route] WanderNearDelay: an actor whose wander point lies where it stands no longer wanders again every frame.
//
// Read 2026-11-30 in HighProcess::ProcessWander 0x006384B0 (tes4decomp's name; the bytes with tools/re/disasm.py):
// after a true path setup to the outdoor random point (back at 0x00639599) and to the indoor point (0x0063968F) the
// wander sets its delay +0x1D8 to 0 when the actor stands within 50 units of the point (the double 50.0 at
// 0x00A3F3D0: `fcomp; fnstsw ax; test ah,5`, then `jp` / `jnp` to the normal delay or to `fldz`), and to
// AiFormulas::ComputeTimeTillNextWander otherwise. Measured 2026-11-30 in Anvil's harbour (run
// obng-profile-anvil-harbour/20261130-175402): the white horse for sale (HorseSaleWhiteAnvilRef 0004E9A8, base
// HorseWhite 0001F11B) gets a point 0.0 units from where it stands in every frame - 1.00 path setup a frame, 439 - 450
// of 450 a window within 50 units - so it takes the frame's one wander decision (0x00B3B935) in every frame and
// every other wandering actor stands; each setup is a path request to the PathBuilder thread.
//
// The patch: both tests always take the normal delay.
//   outdoor 0x006395B8: `jp 0x006395BE` (7A 04) -> `jmp 0x006395BE` (EB 04)
//   indoor  0x006396AE: `jnp 0x00638DCD` (0F 8B 19 F7 FF FF, to the shared `fldz`) -> six NOPs (fall through to the delay)
//
// Class C: an actor whose point is within 50 units waits the game's normal wander delay before it wanders again,
// where the game let it wander again at once.

#include <cstddef>
#include <cstdint>

namespace obng::plugin::wander_near_delay {

enum class Rule { kOff, kOn };

constexpr Rule RuleFromIni(int value) { return value == 1 ? Rule::kOn : Rule::kOff; }

struct Patch {
	std::uint32_t address;
	std::uint8_t before[6];
	std::uint8_t after[6];
	std::size_t size;
	const char* name;
};

constexpr Patch kPatches[] = {
	{0x006395B8, {0x7A, 0x04}, {0xEB, 0x04}, 2, "outdoor"},
	{0x006396AE, {0x0F, 0x8B, 0x19, 0xF7, 0xFF, 0xFF}, {0x90, 0x90, 0x90, 0x90, 0x90, 0x90}, 6, "indoor"},
};
constexpr std::size_t kPatchCount = sizeof(kPatches) / sizeof(kPatches[0]);

// The rel32 of a near jump at `at` of `size` bytes to `target`.
constexpr std::uint32_t Rel32(std::uint32_t at, std::size_t size, std::uint32_t target) {
	return target - (at + static_cast<std::uint32_t>(size));
}

}  // namespace obng::plugin::wander_near_delay
