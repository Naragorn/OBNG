#pragma once

// What stands at the main loop's call of the update step (StepHooks.cpp). The
// game's own is `call 0x0040D800`. A plugin that loads before OBNG may have
// put a call of its own there, as Oblivion Stutter Remover does (its
// iMainHookPoint 1): that function is called in the step's place then, with
// the step's own convention, and runs the game's step itself.

#include <cstdint>

namespace obng::plugin::step_call {

constexpr std::uint32_t kSite = 0x0040F270;
constexpr std::uint32_t kUpdateStep = 0x0040D800;  // __thiscall(main), ECX = *0x00B33398 at 0x0040F26A (read)
constexpr std::uint32_t kSize = 5;                 // E8 rel32

enum class Kind : std::uint8_t {
	kGames,    // the call of the update step
	kOthers,   // a call of something else: another plugin was first
	kNotACall  // anything else: left alone
};

struct Found {
	Kind kind = Kind::kNotACall;
	std::uint32_t target = 0;
};

// `site`: the five bytes at kSite.
constexpr Found Read(const std::uint8_t (&site)[kSize]) {
	if (site[0] != 0xE8) {
		return {};
	}
	const std::uint32_t rel = static_cast<std::uint32_t>(site[1]) | static_cast<std::uint32_t>(site[2]) << 8 |
	                          static_cast<std::uint32_t>(site[3]) << 16 | static_cast<std::uint32_t>(site[4]) << 24;
	const std::uint32_t target = kSite + kSize + rel;  // wraps, as the processor does
	return {target == kUpdateStep ? Kind::kGames : Kind::kOthers, target};
}

}  // namespace obng::plugin::step_call
