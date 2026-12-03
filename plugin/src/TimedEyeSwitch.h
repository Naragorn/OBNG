#pragma once
// The stereo draw route's eye switch as the rebuilds call it: the engine's switch, timed as a whole when the draw
// timer is on, traced when a trace is taken, and left out for the one-eye measurement (SecondEyeSkipLogic.h).

#include <cstdint>

#include <intrin.h>

#include "SecondEyeSkipLogic.h"
#include "StereoDrawTimer.h"

namespace obng::plugin {

template <class Inner, class Ticks, class Trace>
struct TimedEyeSwitchOf {
	Inner* inner;
	Ticks* ticks;
	Trace* trace = nullptr;
	void Switch(std::uint8_t e) {
		if (!second_eye_skip::SwitchNow(second_eye_skip::g_state, e)) {
			return;
		}
		if (trace != nullptr && e == 1) {
			trace->Take(0);
		}
		// Timed only for the measurement: two reads of the clock a call are about
		// 4 % of the switch (2026-11-12).
		if (!draw_timer::g_timers.on) {
			inner->Switch(e);
		} else {
			const std::uint64_t t0 = __rdtsc();
			inner->Switch(e);
			ticks->all += __rdtsc() - t0;
		}
		if (trace != nullptr) {
			trace->Take(e == 1 ? 1 : 2);
		}
	}
};

}  // namespace obng::plugin
