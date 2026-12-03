#pragma once

// The second eye through a twin program ([Route] StereoTwin): the eye
// register's value, the check of it against the re-apply, and which path a
// switch takes - free of the engine and of Direct3D
// (plugin/tests/StereoTwinLogicTest.cpp). The twin itself:
// StereoTwinPatchLogic.h.
//
// The eye register. The switch moves the view's translation row by
// dt = -(right . o, up . o, direction . o) for the eye offset o
// (StereoEyeSwitchLogic.h ShiftedRows). With W's last column (0, 0, 0, 1)
// only the translation row of W x V x P changes, by dt x P (derived: row i
// of W x dV is W[i][3] dV[3] = 0 for i < 3, and dV[3] for i = 3). A point's
// clip position (w = 1) therefore moves by D = dt x P, which the twin adds.
// The engine uploads the transpose: register k of ModelViewProj holds column
// k, so in the registers the second eye differs from the first in the .w of
// each of the four by D[k] and nowhere else - what the check (mode 1)
// compares, per switched draw, against what the re-apply uploaded.
//
// Rounding: the engine's own second-eye row is the view's translation minus
// dt in single precision, at the camera's world coordinates (tens of
// thousands of units), so its .w carries the rounding of that row - the
// check reports the largest difference seen instead of assuming a bound.

#include <cmath>
#include <cstdint>
#include <cstring>

#include "StereoEyeSwitchLogic.h"

namespace obng::plugin::stereo_twin {

namespace eye = obng::plugin::stereo_eye_switch;

enum class Mode : std::uint8_t {
	kOff = 0,
	kCheck = 1,  // today's switch; the re-apply's ModelViewProj compared with the first eye's plus D
	kOn = 2,     // the second eye through the twin: the eye register, the twin, the viewport
	kClone = 3,  // today's switch with the second eye drawn by a copy of the program (the cost of a program change, nothing else)
};

constexpr Mode ModeOf(int value) {
	return value == 1 ? Mode::kCheck : (value == 2 ? Mode::kOn : (value == 3 ? Mode::kClone : Mode::kOff));
}

constexpr const char* ModeName(Mode m) {
	return m == Mode::kCheck ? "check" : (m == Mode::kOn ? "on" : (m == Mode::kClone ? "clone" : "off"));
}

struct Shift {
	float d[4] = {0.0f, 0.0f, 0.0f, 0.0f};
};

// D = dt x P for the projection P (16 floats, a D3DMATRIX in row order).
inline Shift EyeShift(const eye::ViewAxes& axes, eye::Vec3 offset, const float* projection) {
	const float dt[3] = {-eye::Dot(axes.right, offset), -eye::Dot(axes.up, offset), -eye::Dot(axes.direction, offset)};
	Shift s;
	for (int j = 0; j < 4; ++j) {
		s.d[j] = dt[0] * projection[j] + dt[1] * projection[4 + j] + dt[2] * projection[8 + j];
	}
	return s;
}

// The second eye's four registers from `first` on as today's switch leaves
// them on the device: a register the carry holds a pair for has the pair's
// second value (the re-apply's, or the remembered one it was given), any
// other one its value from before the switch (StereoEyeSwitchLogic.h
// EyeSwitch::Carry: valid = changed | sticky, second[r] the value written).
inline void SecondEyeRegisters(const eye::RegisterPairs& pairs, int first, float out[16]) {
	for (int k = 0; k < 4; ++k) {
		const int r = first + k;
		const float* source = ((pairs.valid >> r) & 1u) != 0 ? pairs.second + 4 * r : pairs.before + 4 * r;
		std::memcpy(out + 4 * k, source, 4 * sizeof(float));
	}
}

// The second eye's ModelViewProj from the first eye's, in the registers the
// engine uploads (register k holds column k, its .w the translation row's
// element k): D added to the four .w. For a program of OBNG's own that takes
// its matrix in four registers and has no twin (the instanced draws).
inline void AddShift(float registers[16], const Shift& shift) {
	for (int k = 0; k < 4; ++k) {
		registers[4 * k + 3] += shift.d[k];
	}
}

// One switched draw's check: the first eye's four ModelViewProj registers
// against the second eye's.
struct CheckResult {
	bool same = false;        // all four the same bits: today's second eye drew with the first eye's matrix
	bool xyzSame = true;      // .x .y .z of all four the same bits
	float worstAbsolute = 0;  // max over k of |second.w - (first.w + D[k])|
	float worstRelative = 0;  // the same over max(|D[k]|, 1e-6)
};

inline CheckResult CheckRegisters(const float* first, const float* second, const Shift& shift) {
	CheckResult r;
	r.same = std::memcmp(first, second, 16 * sizeof(float)) == 0;
	for (int k = 0; k < 4; ++k) {
		r.xyzSame = r.xyzSame && std::memcmp(first + 4 * k, second + 4 * k, 3 * sizeof(float)) == 0;
		const float difference = std::fabs(second[4 * k + 3] - (first[4 * k + 3] + shift.d[k]));
		const float scale = std::fabs(shift.d[k]) > 1e-6f ? std::fabs(shift.d[k]) : 1e-6f;
		r.worstAbsolute = difference > r.worstAbsolute ? difference : r.worstAbsolute;
		r.worstRelative = difference / scale > r.worstRelative ? difference / scale : r.worstRelative;
	}
	return r;
}

// The totals the check's line reports. A draw whose second eye has the
// first eye's registers is counted apart: that is today's switch missing the
// shift (no re-apply, nothing carried), not the twin's claim failing.
struct CheckCounts {
	std::uint64_t checked = 0;
	std::uint64_t same = 0;
	std::uint64_t xyzDiffer = 0;
	std::uint64_t outside = 0;  // worstRelative above the tolerance
	float worstAbsolute = 0;
	float worstRelative = 0;

	void Add(const CheckResult& r, float tolerance) {
		++checked;
		if (r.same) {
			++same;
			return;
		}
		xyzDiffer += r.xyzSame ? 0u : 1u;
		outside += r.worstRelative > tolerance ? 1u : 0u;
		worstAbsolute = r.worstAbsolute > worstAbsolute ? r.worstAbsolute : worstAbsolute;
		worstRelative = r.worstRelative > worstRelative ? r.worstRelative : worstRelative;
	}
};

// Which way a switch goes.
enum class Path : std::uint8_t {
	kToday,       // the view rows, the re-apply and the carry
	kTwin,        // the eye register, the twin, the viewport
	kTodayClone,  // today's, the second eye drawn by the program's copy
};

// viewportOnly: the geometry follows the camera (no view shift at all);
// hasTwin: the bound program has a twin (or, for kClone, a copy).
constexpr Path PathFor(Mode mode, bool viewportOnly, bool hasTwin) {
	if (viewportOnly || !hasTwin) {
		return Path::kToday;
	}
	return mode == Mode::kOn ? Path::kTwin : (mode == Mode::kClone ? Path::kTodayClone : Path::kToday);
}

// Whether the check can read a program's ModelViewProj (its first register
// from the constant table, StereoTwinPatchLogic.h; -1 none): all four inside
// the carried registers c0..c47 the switch reads back.
constexpr bool Checkable(int projectionRegister) {
	return projectionRegister >= 0 && projectionRegister + 4 <= eye::kCarriedRegisters;
}

}  // namespace obng::plugin::stereo_twin
