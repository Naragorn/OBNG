#pragma once

// The eye switch's decisions over plain values, so every flow runs in a test
// without the game (plugin/tests/StereoEyeSwitchLogicTest.cpp): the view's
// shifted translation rows for the second eye, the check of what the C
// interface (StereoEyesApi.h) hands in, the plugin's own test eye data (the
// current viewport split in halves), the plan that follows from the settings
// and the data, and the counters. RouteStereoDraw.cpp supplies the engine
// ports: the renderer's matrices, the device and the constants re-apply.
//
// What the switch changes, and why only that (docs/subsystems/
// single-pass-stereo.md, step 1): the two eyes differ by a translation of
// the camera; the renderer draws camera-relative against one origin
// (0x00B3F92C, kept), so an eye's position enters the view matrix +0x980
// through its translation row alone - `_4k = -(axis_k . T)` with T the
// view's origin (re/functions/0x00762640.md C2) - and the inverse view
// +0xA00 through its row 4 (C3: (T, 1)). Moving T by the eye offset e
// (world space) gives `_4k - axis_k . e` and `T + e`: ShiftedRows. The
// axes are the columns of +0x980 (C2). Derived from C2 and C3; the
// orthonormality the inverse rests on is the original's own assumption.

#include "StereoEyesApi.h"
#include "engine/render/StereoDraw.h"

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace obng::plugin::stereo_eye_switch {

struct Vec3 {
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;
	constexpr bool operator==(const Vec3&) const = default;
};

constexpr float Dot(Vec3 a, Vec3 b) {
	return a.x * b.x + a.y * b.y + a.z * b.z;
}

constexpr Vec3 Scaled(Vec3 v, float s) {
	return Vec3{v.x * s, v.y * s, v.z * s};
}

// D3DVIEWPORT9, field for field (StereoEyesApi.h ObngStereoViewport).
struct Viewport {
	std::uint32_t x = 0;
	std::uint32_t y = 0;
	std::uint32_t width = 0;
	std::uint32_t height = 0;
	float minZ = 0.0f;
	float maxZ = 1.0f;
	constexpr bool operator==(const Viewport&) const = default;
};
static_assert(sizeof(Viewport) == 24, "D3DVIEWPORT9 is 24 bytes");
static_assert(offsetof(Viewport, minZ) == 16, "MinZ after the four dwords");

// The eye data the switch works from: eye 0 is the pass camera (offset
// zero, by the contract of StereoEyesApi.h), eye 1 the camera moved by the
// offset.
struct EyeData {
	Vec3 secondEyeOffset;
	Viewport viewport[2];
	constexpr bool operator==(const EyeData&) const = default;
};

// The columns of the view matrix +0x980 (0x00762640.md C2): right = _11,
// _21, _31; up = _12, _22, _32; direction = _13, _23, _33.
struct ViewAxes {
	Vec3 right;
	Vec3 up;
	Vec3 direction;
};

// Row 4 of the view (+0x980 + 0x30) and of the inverse view (+0xA00 + 0x30),
// the three translation cells each; _44 stays.
struct TranslationRows {
	float view[3] = {0.0f, 0.0f, 0.0f};
	float inverse[3] = {0.0f, 0.0f, 0.0f};
	constexpr bool operator==(const TranslationRows&) const = default;
};

// The rows for a camera moved by offsetWorld from the one the base rows
// describe (derived from C2, C3 as above).
constexpr TranslationRows ShiftedRows(const TranslationRows& base, const ViewAxes& axes, Vec3 offsetWorld) {
	TranslationRows out;
	out.view[0] = base.view[0] - Dot(axes.right, offsetWorld);
	out.view[1] = base.view[1] - Dot(axes.up, offsetWorld);
	out.view[2] = base.view[2] - Dot(axes.direction, offsetWorld);
	out.inverse[0] = base.inverse[0] + offsetWorld.x;
	out.inverse[1] = base.inverse[1] + offsetWorld.y;
	out.inverse[2] = base.inverse[2] + offsetWorld.z;
	return out;
}

// The 16 floats of a D3DMATRIX in row order: the axes from the columns, the
// translation row from cells 12..14.
constexpr ViewAxes AxesOf(const float* viewMatrix) {
	return ViewAxes{Vec3{viewMatrix[0], viewMatrix[4], viewMatrix[8]}, Vec3{viewMatrix[1], viewMatrix[5], viewMatrix[9]},
	                Vec3{viewMatrix[2], viewMatrix[6], viewMatrix[10]}};
}

constexpr TranslationRows RowsOf(const float* viewMatrix, const float* inverseViewMatrix) {
	TranslationRows rows;
	for (int k = 0; k < 3; ++k) {
		rows.view[k] = viewMatrix[12 + k];
		rows.inverse[k] = inverseViewMatrix[12 + k];
	}
	return rows;
}

constexpr void WriteRows(const TranslationRows& rows, float* viewMatrix, float* inverseViewMatrix) {
	for (int k = 0; k < 3; ++k) {
		viewMatrix[12 + k] = rows.view[k];
		inverseViewMatrix[12 + k] = rows.inverse[k];
	}
}

// ---- The C interface's input -------------------------------------------------

constexpr bool ViewportUsable(const ObngStereoViewport& v) {
	return v.width != 0 && v.height != 0 && v.minZ >= 0.0f && v.maxZ <= 1.0f && v.minZ <= v.maxZ;
}

inline bool Finite(float f) {
	return std::isfinite(f);
}

// The verdict on what ObngStereoSetEyes received, in the order the caller
// can act on: pointer, layout, content, then the route's own state.
inline ObngStereoResult Validate(const ObngStereoEyes* eyes, std::uint32_t plan) {
	if (eyes == nullptr) {
		return kObngStereoNull;
	}
	if (eyes->size != sizeof(ObngStereoEyes)) {
		return kObngStereoSize;
	}
	if (eyes->version != kObngStereoEyesVersion) {
		return kObngStereoVersion;
	}
	if (!ViewportUsable(eyes->viewport[0]) || !ViewportUsable(eyes->viewport[1])) {
		return kObngStereoViewport;
	}
	if (!Finite(eyes->secondEyeOffset[0]) || !Finite(eyes->secondEyeOffset[1]) || !Finite(eyes->secondEyeOffset[2])) {
		return kObngStereoOffset;
	}
	if (plan != 2) {
		return kObngStereoRouteOff;
	}
	return kObngStereoOk;
}

constexpr Viewport FromApi(const ObngStereoViewport& v) {
	return Viewport{v.x, v.y, v.width, v.height, v.minZ, v.maxZ};
}

constexpr EyeData FromApi(const ObngStereoEyes& eyes) {
	return EyeData{Vec3{eyes.secondEyeOffset[0], eyes.secondEyeOffset[1], eyes.secondEyeOffset[2]},
	               {FromApi(eyes.viewport[0]), FromApi(eyes.viewport[1])}};
}

// ---- The plugin's own test eye data ([Route] StereoTestEyeShift) ------------
//
// Without OBVR's double-wide target the switch can still be run and costed:
// the viewport the engine set is split in two halves (eye 0 left, eye 1
// right, an odd pixel to the right), and eye 1 sits eyeShift game units
// along the camera's right axis. The picture is two squeezed half-views
// with the eye parallax between them - a sanity check, not a VR frame.

constexpr bool TestModeOn(float eyeShift) {
	return eyeShift != 0.0f;
}

constexpr EyeData SplitHalves(const Viewport& whole, float eyeShift, const ViewAxes& axes) {
	const std::uint32_t left = whole.width / 2;
	EyeData data;
	data.secondEyeOffset = Scaled(axes.right, eyeShift);
	data.viewport[0] = Viewport{whole.x, whole.y, left, whole.height, whole.minZ, whole.maxZ};
	data.viewport[1] = Viewport{whole.x + left, whole.y, whole.width - left, whole.height, whole.minZ, whole.maxZ};
	return data;
}

// ---- The viewport gate (interface mode) ------------------------------------------
//
// With eyes set through the interface, every draw through the route would
// double, in every pass: the actor shadow maps (their own target, e.g.
// 1024 x 1024) and the water pre-pass run inside RenderScene before the
// world, where eye 1's rectangle lies outside the target. The gate: a draw
// doubles only while the device's current viewport rectangle is eye 0's -
// the one the engine's own SetViewport leaves for the world pass. One
// GetViewport per draw call (not per partition), the depth range not
// compared (the engine writes 0 and 1 there, 0x00762640.md C7).

constexpr bool SameRect(const Viewport& a, const Viewport& b) {
	return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
}

constexpr bool InEyeViewport(const Viewport& current, const EyeData& eyes) {
	return SameRect(current, eyes.viewport[0]);
}

// ---- The plan per draw ---------------------------------------------------------
//
// [Route] StereoEyes=2 allows the double draw; it happens only while eye
// data exists (set through the interface, or the test mode), so that with
// nothing to switch to the draws stay single - a second draw into the same
// viewport with the same view is a wasted draw at best and a double alpha
// blend at worst.
constexpr engine::render::stereo_draw::EyePlan EffectivePlan(std::uint8_t allowedEyes, bool hasEyeData) {
	return engine::render::stereo_draw::EyePlan{static_cast<std::uint8_t>(allowedEyes == 2 && hasEyeData ? 2 : 1)};
}

// What ObngStereoPlan reports.
constexpr std::uint32_t ReportedPlan(bool routeOn, std::uint8_t allowedEyes) {
	return routeOn ? allowedEyes : 0u;
}

// ---- The view re-apply's targets ------------------------------------------------
//
// SetupShaderPrograms 0x0077A1F0 applies two maps, shader+0x2C against the
// pass's program +0x44 and shader+0x30 against +0x58, each skipped when the
// map or the program is null (re/functions/0x0077A1F0.md B3..B6). Which of
// the two is the vertex map is unverified there, so the view re-apply
// decides by the map's vtable: NiD3DSCM_Vertex is 0x00AB2BAC (read in
// .rdata, re/functions/0x009A8E30.md C1). The pixel map's view ids are
// unverified and it is left alone.

constexpr std::uint32_t kNiD3DSCMVertexVtable = 0x00AB2BAC;

// Whose constant maps the re-apply walks. Thirty shader classes share
// NiD3DShader::SetupShaderPrograms 0x0077A1F0, which applies the shader's
// OWN maps (+0x2C / +0x30); SpeedTreeBranchShader (vtable 0x00A9459C) has
// its own slot 14 0x0080FC20, which applies the maps of the shader-manager's
// type-1 shader (0x007B4290(1) -> [result+4] -> +0x2C / +0x30) against its
// own pass's programs (read, re/functions/0x0077A1F0.md C2 / C18).
constexpr std::uint32_t kSpeedTreeBranchShaderVtable = 0x00A9459C;
constexpr std::uint32_t kShaderManagerTableAddress = 0x00B42EC0;  // (&DAT_00b42ec0)[type]
constexpr std::uint32_t kShaderManagerType1 = 1;
constexpr std::uint32_t kShaderManagerEntryShaderOffset = 0x04;  // [entry+4] = the shader

// The shader's two maps, its pass index and pass object, and the pass
// object's two programs: SetupShaderPrograms 0x0077A1F0 applies map
// this+0x2C against [this+0x3C]+0x44 and map this+0x30 against
// [this+0x3C]+0x58, this+0x34 the pass index (read, 0x0077A1F0.md V2 / V3,
// C14 / C19).
constexpr std::uint32_t kShaderMapAOffset = 0x2C;
constexpr std::uint32_t kShaderMapBOffset = 0x30;
constexpr std::uint32_t kShaderPassIndexOffset = 0x34;
constexpr std::uint32_t kShaderPassObjectOffset = 0x3C;
constexpr std::uint32_t kPassProgramAOffset = 0x44;
constexpr std::uint32_t kPassProgramBOffset = 0x58;

enum class MapsSource : std::uint8_t {
	kOwn,         // the shader's own +0x2C / +0x30
	kType1Shader, // the manager's type-1 shader's +0x2C / +0x30 (SpeedTree branches)
};

constexpr MapsSource MapsSourceFor(std::uint32_t shaderVtable) {
	return shaderVtable == kSpeedTreeBranchShaderVtable ? MapsSource::kType1Shader : MapsSource::kOwn;
}

// The shader classes seen by the draws (by vtable), with counts: which
// classes reach the route, and how often.
struct ShaderClasses {
	static constexpr std::uint32_t kMaxRows = 12;
	struct Row {
		std::uint32_t vtable = 0;
		std::uint64_t count = 0;
	};
	Row rows[kMaxRows] = {};
	std::uint32_t size = 0;
	std::uint64_t overflow = 0;

	void Add(std::uint32_t vtable) {
		for (std::uint32_t i = 0; i < size; ++i) {
			if (rows[i].vtable == vtable) {
				++rows[i].count;
				return;
			}
		}
		if (size >= kMaxRows) {
			++overflow;
			return;
		}
		rows[size].vtable = vtable;
		rows[size].count = 1;
		++size;
	}
};

struct ReapplyTarget {
	std::uint32_t map = 0;
	std::uint32_t program = 0;
	constexpr bool operator==(const ReapplyTarget&) const = default;
};

struct ReapplyTargets {
	ReapplyTarget target[2];
	std::uint8_t count = 0;
};

constexpr bool IsVertexMap(std::uint32_t map, std::uint32_t program, std::uint32_t vtable) {
	return map != 0 && program != 0 && vtable == kNiD3DSCMVertexVtable;
}

constexpr ReapplyTargets ViewReapplyTargets(std::uint32_t mapA, std::uint32_t programA, std::uint32_t vtableA, std::uint32_t mapB,
                                            std::uint32_t programB, std::uint32_t vtableB) {
	ReapplyTargets out;
	if (IsVertexMap(mapA, programA, vtableA)) {
		out.target[out.count++] = ReapplyTarget{mapA, programA};
	}
	if (IsVertexMap(mapB, programB, vtableB)) {
		out.target[out.count++] = ReapplyTarget{mapB, programB};
	}
	return out;
}

// ---- What one switch does, as a record the tests can read -----------------
//
// The engine switch (RouteStereoDraw.cpp) follows these steps in this order
// for Switch(1): read the axes and the base rows, write the shifted rows,
// SetTransform(VIEW), SetViewport(eye 1), re-apply the constants (shader
// slot 14 again with the partition's own arguments); for Switch(0): write
// the base rows back, SetTransform(VIEW), SetViewport(eye 0). The logic
// below drives a port with those steps so that the order and the values are
// tested once, here, and the engine port only forwards.
//
// A camera follower gets the viewports and nothing else. The scene render
// 0x0040C830 puts two roots ([0x00B333D8], [0x00B333DC], the sky's among
// them) at the camera's position at the start of every pass (read,
// re/functions/0x0040C830.md step 6): in the dual pass each eye's pass
// centres them on its own eye, so both eyes see them the same - at no
// distance. The single pass centres them once, on eye 0; with the view
// shift the second eye would see them from 6.4 cm beside their centre, as
// near as their meshes are. Drawn without the shift, they are again what
// the dual pass shows.

// Whether `object` is one of the two roots or below one (NiAVObject's parent
// at +0x1C, read through a port; objects are 32-bit handles). A null root
// matches nothing; the walk ends after kMaxAncestors steps.
constexpr std::uint32_t kMaxAncestors = 64;
template <class ParentOf>
bool HasAncestor(std::uint32_t object, std::uint32_t rootA, std::uint32_t rootB, ParentOf&& parentOf) {
	for (std::uint32_t step = 0; step < kMaxAncestors && object != 0; ++step) {
		if (object == rootA || object == rootB) {
			return true;
		}
		object = parentOf(object);
	}
	return false;
}

struct SwitchCounters {
	std::uint64_t applied = 0;   // Switch(1) with eye data: the second eye's state set
	std::uint64_t restored = 0;  // Switch(0) after an applied switch
	std::uint64_t noData = 0;    // Switch(1) without eye data: nothing done
	std::uint64_t viewportOnly = 0;  // of the applied: a camera follower's, the viewport without the view shift
	std::uint64_t carriedRegisters = 0;  // registers given the remembered second-eye value (RegisterPairs)
};

// The registers carried between draws ([Route] StereoCarryConstants).
//
// The engine does not upload every view-dependent constant for every draw:
// a pass may draw with a matrix an earlier setup left on the device - the
// terrain's later texture passes have no ModelViewProj entry in their
// constant map and draw with the c0..c3 of the block's first pass
// (measured with the eye constants trace, run
// obng-grass-turn-single/20261106-084429: "Block (0, 0)", ShadowLightShader,
// the vertex map c19 / c20 / c21 only, no register changed by the second
// eye's re-apply). The re-apply walks the current map, so the second eye
// drew such a pass with the first eye's matrix: no depth between the eyes
// for that layer, and its equal-depth test against the layer below fails
// wherever the two differ.
//
// So the switch remembers, per vertex register, the pair of values the last
// re-apply produced: what the device held for the first eye and what the
// re-apply made of it for the second. A later switch whose re-apply leaves
// a register alone that still holds exactly the remembered first-eye value
// gives the second eye the remembered second-eye value. And the switch back
// puts every register it or the re-apply changed back to the value read
// before the switch - the device's vertex registers after a draw are bit for
// bit what they were before it, whichever route drew.
//
// The values are the engine's own (read back from the device), never
// recomputed here: a layer drawn from the cache has the same bits as the
// layer below it that the engine's re-apply drew, which an equal-depth test
// needs. A pair is only as good as the eye offset it was made for; another
// offset empties the cache.
constexpr int kCarriedRegisters = 48;  // c0..c47

struct RegisterPairs {
	Vec3 offset{};
	std::uint64_t valid = 0;  // bit r: first / second hold a pair for register r
	float first[kCarriedRegisters * 4] = {};
	float second[kCarriedRegisters * 4] = {};
	// The device's registers before the switch in progress (one draw is
	// switched at a time; kept here so a switch object stays small).
	float before[kCarriedRegisters * 4] = {};
};

// Bit r set: the four floats of register r differ, compared as bits.
inline bool SameRegister(const float* a, const float* b) {
	std::uint64_t x[2];
	std::uint64_t y[2];
	std::memcpy(x, a, sizeof(x));
	std::memcpy(y, b, sizeof(y));
	return ((x[0] ^ y[0]) | (x[1] ^ y[1])) == 0;
}

inline std::uint64_t DifferingRegisters(const float* a, const float* b) {
	std::uint64_t mask = 0;
	for (int r = 0; r < kCarriedRegisters; ++r) {
		mask |= static_cast<std::uint64_t>(!SameRegister(a + r * 4, b + r * 4)) << r;
	}
	return mask;
}

// Calls write(start, count) for every run of set bits, lowest first.
template <class Write>
void ForRegisterRuns(std::uint64_t mask, Write&& write) {
	while (mask != 0) {
		const int start = std::countr_zero(mask);
		const int count = std::countr_one(mask >> start);
		write(static_cast<std::uint32_t>(start), static_cast<std::uint32_t>(count));
		mask = count >= 64 - start ? 0 : mask & ~(((std::uint64_t{1} << count) - 1) << start);
	}
}

template <class Port>
struct EyeSwitch {
	Port* port;  // ReadView(float out[16]) / ReadInverseRow(float out[3]) / WriteRows(rows) / SetViewTransform() / SetViewport(vp) / ReapplyConstants() / CurrentViewport() -> Viewport; with pairs: ReadRegisters(float out[kCarriedRegisters * 4]) -> bool / WriteRegisters(start, data, count)
	SwitchCounters* counters;
	const EyeData* eyes;   // null: no data
	float testEyeShift;    // 0: no test mode
	bool viewportOnly = false;  // the geometry follows the camera (the sky): no view shift, no constants
	// Re-apply the constants for the first eye after the switch back. The
	// draw functions that run a shader's setup per partition (slots 12..14)
	// upload everything again before their next draw and do not need it. The
	// direct entries (slots 90/91) draw with what their caller set up once
	// for a run of geometries: without the restore every later geometry of
	// the run is drawn for the first eye with the second eye's view
	// constants, and a pass that tests for equal depth then fails there
	// (the ground's texture layers differing between the eyes, run
	// obng-grass-turn-single/20261105-194324).
	bool reapplyOnRestore = false;
	// The carried registers (above); null leaves the switch as it was. With
	// pairs the switch back restores by value and reapplyOnRestore is not
	// used - unless the device would not give its registers for this switch.
	RegisterPairs* pairs = nullptr;

	TranslationRows saved{};
	EyeData current{};
	bool applied = false;
	bool carried = false;            // this switch read the registers: the switch back restores by value
	std::uint64_t touched = 0;       // the registers the re-apply or the carry changed for the second eye

	void Switch(std::uint8_t eye) {
		if (eye == 1) {
			SwitchToSecond();
		} else {
			SwitchBack();
		}
	}

	void SwitchToSecond() {
		const bool testMode = TestModeOn(testEyeShift);
		if (eyes == nullptr && !testMode) {
			++counters->noData;
			applied = false;
			return;
		}
		if (viewportOnly) {
			if (eyes != nullptr) {
				current = *eyes;
			} else {
				float view[16];
				port->ReadView(view);
				current = SplitHalves(port->CurrentViewport(), testEyeShift, AxesOf(view));
			}
			port->SetViewport(current.viewport[1]);
			applied = true;
			++counters->applied;
			++counters->viewportOnly;
			return;
		}
		float view[16];
		float inverseRow[3];
		port->ReadView(view);
		port->ReadInverseRow(inverseRow);
		const ViewAxes axes = AxesOf(view);
		saved = TranslationRows{{view[12], view[13], view[14]}, {inverseRow[0], inverseRow[1], inverseRow[2]}};
		current = eyes != nullptr ? *eyes : SplitHalves(port->CurrentViewport(), testEyeShift, axes);
		carried = pairs != nullptr && port->ReadRegisters(pairs->before);
		port->WriteRows(ShiftedRows(saved, axes, current.secondEyeOffset));
		port->SetViewTransform();
		port->SetViewport(current.viewport[1]);
		port->ReapplyConstants();
		if (carried) {
			Carry();
		}
		applied = true;
		++counters->applied;
	}

	// After the re-apply: learn the pairs it made, and give the second eye
	// the remembered value of every register it left alone that still holds
	// the remembered first-eye value.
	void Carry() {
		float after[kCarriedRegisters * 4];
		if (!port->ReadRegisters(after)) {
			carried = false;
			return;
		}
		if (!(pairs->offset == current.secondEyeOffset)) {
			pairs->valid = 0;
			pairs->offset = current.secondEyeOffset;
		}
		const float* before = pairs->before;
		const std::uint64_t changed = DifferingRegisters(before, after);
		for (std::uint64_t rest = changed; rest != 0; rest &= rest - 1) {
			const int r = std::countr_zero(rest);
			std::memcpy(pairs->first + r * 4, before + r * 4, 4 * sizeof(float));
			std::memcpy(pairs->second + r * 4, after + r * 4, 4 * sizeof(float));
		}
		std::uint64_t sticky = 0;
		for (std::uint64_t rest = pairs->valid & ~changed; rest != 0; rest &= rest - 1) {
			const int r = std::countr_zero(rest);
			if (SameRegister(pairs->first + r * 4, before + r * 4)) {
				sticky |= std::uint64_t{1} << r;
			}
		}
		// A remembered register that holds something else now is forgotten.
		pairs->valid = changed | sticky;
		ForRegisterRuns(sticky, [this](std::uint32_t start, std::uint32_t count) { port->WriteRegisters(start, pairs->second + start * 4, count); });
		touched = changed | sticky;
		counters->carriedRegisters += static_cast<std::uint64_t>(std::popcount(sticky));
	}

	void SwitchBack() {
		if (!applied) {
			return;
		}
		if (!viewportOnly) {
			port->WriteRows(saved);
			port->SetViewTransform();
		}
		port->SetViewport(current.viewport[0]);
		if (!viewportOnly && carried) {
			ForRegisterRuns(touched, [this](std::uint32_t start, std::uint32_t count) { port->WriteRegisters(start, pairs->before + start * 4, count); });
		} else if (!viewportOnly && reapplyOnRestore) {
			port->ReapplyConstants();
		}
		applied = false;
		carried = false;
		touched = 0;
		++counters->restored;
	}
};

}  // namespace obng::plugin::stereo_eye_switch
