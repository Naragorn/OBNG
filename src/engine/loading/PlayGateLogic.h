#pragma once
// Whether the game is in play, told from the update steps' rhythm alone: a load (a save, the start, a cell's
// loading screen) holds a step for a long time or stops the steps, play begins one every few milliseconds. The keep
// routes ([Route] EquipModelKeep, MenuTextureKeep) learn only in play - what the main thread reads during a load is
// read at the same place of the next session anyway, and would only fill their lists.
#include <cstdint>

namespace obng::engine::loading::play_gate {

constexpr double kLongestStepMs = 250.0;   // a step that began later than this after the one before: not play
constexpr std::uint32_t kStepsToPlay = 180;  // so many steps in a row at play's rhythm (two seconds at 90 Hz)

class Gate {
public:
	// A step begins, `ms` on any steady clock.
	constexpr void Step(double ms) {
		steps_ = (seen_ && ms - last_ >= 0.0 && ms - last_ <= kLongestStepMs) ? (steps_ < kStepsToPlay ? steps_ + 1 : steps_) : 0;
		last_ = ms;
		seen_ = true;
	}
	// In play at `ms`: enough steps in rhythm, and the running one not long yet.
	constexpr bool InPlay(double ms) const { return seen_ && steps_ >= kStepsToPlay && ms - last_ <= kLongestStepMs; }

private:
	double last_ = 0.0;
	std::uint32_t steps_ = 0;
	bool seen_ = false;
};

}  // namespace obng::engine::loading::play_gate
