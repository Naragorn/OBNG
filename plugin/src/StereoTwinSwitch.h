#pragma once

// The second eye's switch through a twin program ([Route] StereoTwin), put
// around the eye switch (StereoEyeSwitchLogic.h EyeSwitch): which path a
// draw takes, the twin's steps, the copy's, the check's. The device sits
// behind a port so every flow runs in a test (plugin/tests/
// StereoTwinSwitchTest.cpp); the engine's side is StereoTwin.cpp.
//
// The twin path (mode on), for a draw with eye data, no camera follower and
// a bound program that has a twin: the twin bound if it is not yet, D into
// the eye register, the second eye's viewport - instead of the view rows,
// SetTransform, the re-apply and the carry. Back: the eye register to zero
// and the first eye's viewport; the twin stays bound. With a zero eye
// register the twin draws what its program draws (oPos = rT + 0), and the
// engine binds a program only when it changes (NiDX9RenderState::
// SetVertexShader 0x0077B350, tes4decomp), so the next draw of the same
// program draws both eyes with the twin and no program changes between the
// eyes. Changing the program for each eye (the first build) cost more than
// it saved: under DXVK every change marks the input layout dirty and binds
// another pipeline (docs/decomp-audit-2026-12-03.md, block 5).
//
// Port of the device: Bound() -> the bound vertex program (0 none: fixed
// function), Twin(program, copy) -> TwinInfo (for a twin itself: itself),
// Bind(program), EnterSecondEye(const float d[4]) (D into the eye register,
// and known as the second eye's shift to the draws inside - the instanced
// draws bind programs of their own and add it to their matrix,
// DrawInstancingDevice.cpp), LeaveSecondEye() (zero into the eye register),
// Projection(float out[16]).
// The inner switch: Switch(eye), port (ReadView, SetViewport), eyes,
// viewportOnly, carried, pairs (before, valid, second).

#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "StereoTwinLogic.h"
#include "StereoTwinPatchLogic.h"

namespace obng::plugin::stereo_twin {

struct TwinInfo {
	std::uint32_t twin = 0;       // the twin, or in the clone mode the program's copy; 0 none
	int projectionRegister = -1;  // the program's ModelViewProj, for the check
};

struct Counters {
	// Since the last line:
	std::uint64_t twin = 0;       // second eyes drawn through the twin
	std::uint64_t binds = 0;      // of those: the twin was not bound yet
	std::uint64_t clone = 0;      // through today's switch, drawn by the copy
	std::uint64_t today = 0;      // through today's switch
	std::uint64_t noEyes = 0;     // of those: no eye data (the test mode)
	std::uint64_t follower = 0;   // of those: a camera follower
	std::uint64_t noProgram = 0;  // of those: no vertex program bound (fixed function)
	std::uint64_t noTwin = 0;     // of those: the program has none
	CheckCounts check;
	// Since the start (the device's cache of programs):
	std::uint64_t made = 0;                         // twins, or in the clone mode copies, the device made
	std::uint64_t refusedBy[kVerdicts] = {};        // programs the patcher gave none, by its verdict
	std::uint64_t createFailed = 0;                 // twins the device would not make
	std::uint64_t noCode = 0;                       // programs that gave no byte code

	void ResetWindow() {
		twin = binds = clone = today = noEyes = follower = noProgram = noTwin = 0;
		check = CheckCounts{};
	}
};

// What the check lets pass, relative to D: the engine's own rounding of the
// view row made 0.8 % at 40 000 units in StereoTwinLogicTest.
constexpr float kCheckTolerance = 0.05f;

// The route's line for the twin (RouteStereoDraw.cpp writes it with its own).
inline int FormatCounters(Mode mode, const Counters& c, char* out, std::size_t size) {
	using U = unsigned long long;
	int used = std::snprintf(out, size,
	                         "Route: stereo twin (%s) - second eyes: %llu through the twin (%llu of them binding it), %llu by the copy, %llu today's way "
	                         "(%llu without eye data, %llu camera followers, %llu without a vertex program, %llu without a twin); programs so far: %llu made",
	                         ModeName(mode), U(c.twin), U(c.binds), U(c.clone), U(c.today), U(c.noEyes), U(c.follower), U(c.noProgram), U(c.noTwin),
	                         U(c.made));
	const auto append = [&](const char* format, auto... values) {
		if (used >= 0 && static_cast<std::size_t>(used) < size) {
			used += std::snprintf(out + used, size - static_cast<std::size_t>(used), format, values...);
		}
	};
	for (std::size_t v = 1; v < kVerdicts; ++v) {
		if (c.refusedBy[v] != 0) {
			append(", %llu refused (%s)", U(c.refusedBy[v]), VerdictName(static_cast<Verdict>(v)));
		}
	}
	if (c.createFailed != 0 || c.noCode != 0) {
		append(", %llu the device would not make, %llu without byte code", U(c.createFailed), U(c.noCode));
	}
	if (mode == Mode::kCheck) {
		append("; check: %llu draws, %llu with the first eye's registers, %llu with x/y/z differing, %llu off by more than %.0f %% of D, "
		       "the worst .w off by %.3g (%.3g of D)",
		       U(c.check.checked), U(c.check.same), U(c.check.xyzDiffer), U(c.check.outside), static_cast<double>(kCheckTolerance * 100.0f),
		       static_cast<double>(c.check.worstAbsolute), static_cast<double>(c.check.worstRelative));
	}
	return used;
}

template <class Inner, class Device>
struct TwinSwitch {
	Inner* inner;
	Device* device;
	Mode mode = Mode::kOff;
	Counters* counters = nullptr;
	Path path = Path::kToday;
	std::uint32_t bound = 0;

	void Switch(std::uint8_t e) {
		if (e == 1) {
			ToSecond();
		} else {
			Back();
		}
	}

	void ToSecond() {
		path = Path::kToday;
		bound = 0;
		if (mode == Mode::kOff) {
			inner->Switch(1);
			return;
		}
		const bool eyes = inner->eyes != nullptr;
		TwinInfo info;
		if (eyes && !inner->viewportOnly) {
			bound = device->Bound();
			info = bound != 0 ? device->Twin(bound, mode == Mode::kClone) : TwinInfo{};
		}
		path = PathFor(mode, inner->viewportOnly || !eyes, info.twin != 0);
		if (path == Path::kTwin) {
			ThroughTwin(info);
			return;
		}
		inner->Switch(1);
		if (path == Path::kTodayClone) {
			device->Bind(info.twin);
			++counters->clone;
			return;
		}
		CountToday(eyes, info);
		if (mode == Mode::kCheck && info.twin != 0 && inner->carried && Checkable(info.projectionRegister)) {
			Check(info.projectionRegister);
		}
	}

	void Back() {
		if (path == Path::kTwin) {
			device->LeaveSecondEye();
			inner->port->SetViewport(inner->eyes->viewport[0]);
		} else {
			inner->Switch(0);
			if (path == Path::kTodayClone) {
				device->Bind(bound);
			}
		}
		path = Path::kToday;
	}

	Shift ShiftNow() {
		float view[16];
		float projection[16];
		inner->port->ReadView(view);
		device->Projection(projection);
		return EyeShift(stereo_eye_switch::AxesOf(view), inner->eyes->secondEyeOffset, projection);
	}

	void ThroughTwin(const TwinInfo& info) {
		const Shift shift = ShiftNow();
		if (bound != info.twin) {
			device->Bind(info.twin);
			++counters->binds;
		}
		device->EnterSecondEye(shift.d);
		inner->port->SetViewport(inner->eyes->viewport[1]);
		++counters->twin;
	}

	void CountToday(bool eyes, const TwinInfo& info) {
		++counters->today;
		if (!eyes) {
			++counters->noEyes;
		} else if (inner->viewportOnly) {
			++counters->follower;
		} else if (bound == 0) {
			++counters->noProgram;
		} else if (info.twin == 0) {
			++counters->noTwin;
		}
	}

	// The view's axes do not change with the switch (only its translation
	// row), so D can be taken after it.
	void Check(int r) {
		float second[16];
		SecondEyeRegisters(*inner->pairs, r, second);
		const Shift shift = ShiftNow();
		counters->check.Add(CheckRegisters(inner->pairs->before + 4 * r, second, shift), kCheckTolerance);
	}
};

}  // namespace obng::plugin::stereo_twin
