#pragma once
// [Route] StereoTestOneEye: the second eye's cost by difference - a measurement, never for play. The route keeps
// its two-eye plan (so the culler, the instancing and OBVR do what they do in play), but the switch to the second
// eye is not made and the device draws between it and the switch back are left out: the second eye's half of the
// picture stays empty. What the rebuilds do around those draws for the second eye (a partition's bones, a
// stream) still runs, so the difference is a lower bound of what drawing both eyes at once could save.

#include <cstdint>

namespace obng::plugin::second_eye_skip {

struct State {
	bool on = false;        // the setting
	bool skipping = false;  // between the switch to eye 1 and the switch back
};

// The route's eye switch is asked for eye `e`: true when the switch itself is to be made.
constexpr bool SwitchNow(State& state, std::uint8_t e) {
	if (!state.on) {
		return true;
	}
	state.skipping = e == 1;
	return false;
}

// A device draw of the route: true when it is to be made.
constexpr bool DrawNow(const State& state) {
	return !state.skipping;
}

// What the culler is told of the eyes (StereoEyeData): with the second eye's half empty every test there would
// pass and nothing be left out (measured 2026-12-03: 0 nodes left out, 2333 records a frame for 1094), so in the
// test it tests the drawn eye twice - the same number of rectangles as in play, the same verdicts as eye 0's.
constexpr int EyeTold(const State& state, int eye) {
	return state.on ? 0 : eye;
}
constexpr float OffsetTold(const State& state, float secondEyeOffset) {
	return state.on ? 0.0f : secondEyeOffset;
}

inline State g_state;

}  // namespace obng::plugin::second_eye_skip
