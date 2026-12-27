#pragma once

// The second eye through a twin program ([Route] StereoTwin): the device
// side of StereoTwinSwitch.h, which the stereo draw route puts around its
// eye switch (RouteStereoDraw.cpp). StereoTwinPatchLogic.h makes the twins,
// StereoTwinLogic.h has the eye register's value and the check.
//
// [Route] StereoTwin: 0 off (today's switch alone), 1 check (today's switch;
// per switched draw the re-apply's ModelViewProj against the first eye's
// plus D), 2 on (the second eye through the twin, which then stays bound
// with a zero eye register), 3 clone (today's switch, the second eye drawn
// by a copy of the program and the program bound back - the cost of a
// change of program for each eye). Off in play until measured.

#include <cstdint>

#include "ShadowTimeInfo.h"
#include "StereoTwinSwitch.h"

namespace obng::plugin {

// The port StereoTwinSwitch.h drives; programs are 32-bit handles of the
// device's vertex shader objects. Render thread only.
struct StereoTwinDevice {
	std::uint32_t Bound();
	stereo_twin::TwinInfo Twin(std::uint32_t program, bool copy);
	void Bind(std::uint32_t program);
	void EnterSecondEye(const float d[4]);
	void LeaveSecondEye();
	void Projection(float out[16]);
};

extern StereoTwinDevice g_stereoTwinDevice;

// alternate ([Route] StereoTwinAlternate=1): the mode in every second summary
// window only, for a measurement within one run.
void InstallStereoTwin(int mode, bool alternate, LogFn log);
stereo_twin::Mode StereoTwinMode();
stereo_twin::Counters* StereoTwinCounters();

// Render thread: true while a draw's second eye goes through the twin, with
// its shift D - for the draws inside that bind programs of their own (the
// instanced draws: D added to the matrix they upload, StereoTwinLogic.h
// AddShift).
bool StereoTwinSecondEye(stereo_twin::Shift* shift);

// Render thread: the program a twin (or in the clone mode a copy) was made
// from; any other program itself. For code that classifies the bound vertex
// program (the instancing's ProgramKindOf, ProgramKindMemoLogic.h): the twin
// stays bound after the second eye, where the engine bound the original.
std::uint32_t StereoTwinOriginalOf(std::uint32_t program);

// The twin's line, written by the render thread beside the route's; nothing
// when the mode is off.
void FlushStereoTwinSummary(LogFn log);

// The switch for one routed draw around the route's eye switch.
template <class Inner>
stereo_twin::TwinSwitch<Inner, StereoTwinDevice> StereoTwinOver(Inner* inner) {
	return stereo_twin::TwinSwitch<Inner, StereoTwinDevice>{inner, &g_stereoTwinDevice, StereoTwinMode(), StereoTwinCounters()};
}

}  // namespace obng::plugin
