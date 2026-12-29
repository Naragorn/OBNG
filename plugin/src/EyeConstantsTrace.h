#pragma once

// The eye constants trace ([Route] StereoTraceConstants, off in play): in
// every sixteenth single-pass frame, for every routed draw with a view
// shift, the device's vertex registers c0..c47 read back before the second
// eye's switch, after it and after the switch back
// (GetVertexShaderConstantF, device vtable +0x17C - slot 95 of
// IDirect3DDevice9 in d3d9.h; the device answers it under DXVK), and a line
// per shader class and pass index saying which registers the second eye's
// draw has of its own (EyeConstantsTraceLogic.h). A class and pass with none
// is drawn in the second eye with the first eye's view. The stereo draw
// route (RouteStereoDraw.cpp) takes it around its eye switch.
//
// It judges the route's own switch: a draw whose second eye goes through a
// twin program ([Route] StereoTwin=2) changes no register below c48 and
// reads as one without a register of its own.

#include <cstdint>

#include "EyeConstantsTraceLogic.h"
#include "ShadowTimeInfo.h"

namespace obng::plugin {

bool IsEyeConstantsTraceFrame();

struct EyeConstantsTrace {
	EyeConstantsTrace(void* device, bool enabled, bool eyesKnown, bool viewportOnly)
	    : renderer(reinterpret_cast<std::uintptr_t>(device)),
	      on(eye_trace::Active(enabled, eyesKnown, viewportOnly, &IsEyeConstantsTraceFrame)) {}

	bool Complete() const { return eye_trace::Complete(on, taken); }

	std::uintptr_t renderer;
	bool on;
	bool taken[3] = {false, false, false};
	float c[3][eye_trace::kRegisters * 4];  // before the second eye's switch, after it, after the switch back

	void Take(int slot) {
		if (on && !taken[slot]) {
			Read(slot);
		}
	}
	void Read(int slot);
};

void InstallEyeConstantsTrace(bool on, LogFn log);

// At every frame's eye data: whether this frame is one of the traced.
void EyeConstantsTraceFrame();

// The line for one traced draw, when the book wants it. restoreExpected:
// the route re-applies the first eye's constants after the switch back (the
// direct entries); the other routes upload everything again before their
// next draw and are not judged on it.
void FinishTrace(const EyeConstantsTrace& trace, const char* route, std::uint32_t geometry, std::uint32_t shader, bool restoreExpected);

}  // namespace obng::plugin
