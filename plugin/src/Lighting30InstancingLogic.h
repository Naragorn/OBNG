#pragma once
// [Route] DrawInstancing for the one pass (Lighting30Shader with the vertex
// programs SM3000.vso and SM3002.vso; knowledge/draw-instancing.md, "The one
// pass"): the copies of a mesh under one set of lights drawn as one instanced
// draw whose pixel constants stay the leader's as the engine uploaded them.
//
// The engine puts every per-object value of the one pass into model space -
// the lights too (Lighting30Shader::SetupTransformations 0x007FB6F0). So each
// copy's vertices are moved into the leader's model space by
// M = W_leader^-1 x W_copy (three rows a copy in the instance stream), the
// instanced vertex program (plugin/shaders/Lighting30Instanced.hlsl) puts out
// M v as the position the pixel program lights and through the device's own
// c0..c3 as the clip position, and M's rotation and scale on the tangent
// frame (the pixel program normalises it). Under the same lights the leader's
// model-space lights are those lights for every copy.
//
// Class C (AGENTS.md): the same lighting with other float rounding. Mode 1
// compares what the engine uploads for every copy with what the leader's
// upload taken through M^-1 predicts (CompareOnePass), within the tolerances
// below.
//
// 64-bit clean: plain values only.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "DrawInstancingLogic.h"

namespace obng::plugin::draw_instancing {

// ---- Which programs a record drew with ---------------------------------------------

enum class ProgramKind : std::uint8_t {
	kNone = 0,
	kSls2003 = 1,    // ShadowLightShader's SLS2003.vso / .pso: the instanced pair SLS2003Instanced
	kSm3Plain = 2,   // the one pass's SM3000.vso, any of its pixel programs
	kSm3Colour = 3,  // the one pass's SM3002.vso (with the vertex colour), any of its pixel programs
	kSm3Shadow = 4,        // SM3004.vso: SM3000 with the projected shadow (the pass ids +0x0D)
	kSm3ShadowColour = 5,  // SM3006.vso: SM3002 with the projected shadow
};

constexpr bool OnePass(ProgramKind k) {
	return k == ProgramKind::kSm3Plain || k == ProgramKind::kSm3Colour || k == ProgramKind::kSm3Shadow || k == ProgramKind::kSm3ShadowColour;
}

// Whether the kind's programs read the projected shadow's rows c21..c26.
constexpr bool OnePassShadow(ProgramKind k) {
	return k == ProgramKind::kSm3Shadow || k == ProgramKind::kSm3ShadowColour;
}

constexpr const char* ProgramKindName(ProgramKind k) {
	return k == ProgramKind::kSls2003           ? "SLS2003"
	       : k == ProgramKind::kSm3Plain        ? "SM3000"
	       : k == ProgramKind::kSm3Colour       ? "SM3002"
	       : k == ProgramKind::kSm3Shadow       ? "SM3004"
	       : k == ProgramKind::kSm3ShadowColour ? "SM3006"
	                                            : "other";
}

// The one pass's vertex programs by their bytecode (shaderpackage004.sdp, the
// package both games use; FNV-1a over the bytes GetFunction returns - read
// 2026-12-01 with tools/re/sdp-shader.py save). Every pixel program of the
// pass reads the interpolators these two write in one meaning (t0, t3 - t7,
// v0), so the pixel program is not looked at.
constexpr std::uint32_t kSm3PlainSize = 624;
constexpr std::uint32_t kSm3PlainHash = 0xCF8CC26Cu;
constexpr std::uint32_t kSm3ColourSize = 636;
constexpr std::uint32_t kSm3ColourHash = 0x667DDCEDu;
constexpr std::uint32_t kSm3ShadowSize = 904;
constexpr std::uint32_t kSm3ShadowHash = 0x3E9B6C0Eu;
constexpr std::uint32_t kSm3ShadowColourSize = 916;
constexpr std::uint32_t kSm3ShadowColourHash = 0x93D40FB3u;

constexpr ProgramKind OnePassKindOf(std::uint32_t size, std::uint32_t hash) {
	return size == kSm3PlainSize && hash == kSm3PlainHash     ? ProgramKind::kSm3Plain
	       : size == kSm3ColourSize && hash == kSm3ColourHash ? ProgramKind::kSm3Colour
	       : size == kSm3ShadowSize && hash == kSm3ShadowHash ? ProgramKind::kSm3Shadow
	       : size == kSm3ShadowColourSize && hash == kSm3ShadowColourHash ? ProgramKind::kSm3ShadowColour
	                                                                      : ProgramKind::kNone;
}

// ---- The instance rows ---------------------------------------------------------------

// M = W_leader^-1 x W_copy as three rows (row r acts on a column position),
// the fourth float4 the copy's own absolute translation and scale (`own`,
// PackInstance's extra: the projected shadow's programs need them). False
// when the leader's world is singular.
inline bool RelativeRows(const InstanceRows& leader, const InstanceRows& copy, const float own[4], InstanceData* out) {
	Mat4 inverse;
	if (!InvertAffine(leader, &inverse)) {
		return false;
	}
	const Mat4 m = Product(inverse, ToMat4(copy));
	for (int row = 0; row < 3; ++row) {
		for (int col = 0; col < 4; ++col) {
			out->world.r[row][col] = static_cast<float>(m.m[row][col]);
		}
	}
	for (int i = 0; i < 4; ++i) {
		out->extra[i] = own[i];
	}
	return true;
}

// ---- Mode 1: what the engine uploads for a copy against the leader's taken through M ----

// The registers the one pass's programs read (their constant tables, knowledge/draw-instancing.md):
// vertex ModelViewProj c0..c3, FogParam c15, FogColor c16; pixel AmbientColor c0, EyePosition
// c1, c2 (hair tint), MatAlpha c3, c4 (glow emittance), ToggleADTS c5, ToggleNumLights c6, c7, c8 and
// LightData c9.. (a light's colour at c(9 + 2i), its direction or position and radius at c(10 + 2i)); the
// shadow pair's vertex ShadowProj c21..c24, ShadowProjData c25, ShadowProjTransform c26.
constexpr int kOnePassVertexRegisters = 27;  // c0..c26
constexpr int kOnePassShadowRows = 21;
constexpr int kOnePassShadowData = 25;       // c25, c26
constexpr int kOnePassPixelRegisters = 25;   // c0..c24: eight lights
constexpr int kOnePassMaxLights = 8;
constexpr int kOnePassFog = 15;          // vertex c15, c16
constexpr int kOnePassPixelEye = 1;      // pixel
constexpr int kOnePassCounts = 6;        // pixel: x directional lights, y point lights
constexpr int kOnePassLightData = 9;     // pixel

struct OnePassState {
	float vs[kOnePassVertexRegisters][4];
	float ps[kOnePassPixelRegisters][4];
	std::uint32_t textures[2];  // stages 0 (diffuse) and 1 (normal map)
	std::uint32_t vertexShader;
	std::uint32_t pixelShader;
	std::uint32_t declaration;
};

enum class OnePassCompared : std::uint8_t {
	kMvp,        // c0..c3 against the leader's times M
	kDirection,  // the directional light against the leader's taken through M^-1, 1 - cos
	kPoints,     // the point lights' positions and radii against the leader's through M^-1, in units
	kEye,        // the eye (pixel c1) against the leader's through M^-1
	kShadowRows,  // the shadow pair's c21, c22, c24 against the copy's own world rows (the form its program needs)
	kEqual,      // every other register read equal to the leader's: pixel c0, c2..c8, the lights' colours, vertex c15, c16 (and c25, c26)
	kTextures,   // stages 0 and 1 the same objects
	kPrograms,   // the programs and the declaration the same objects
	kCount,
};

constexpr const char* OnePassComparedName(OnePassCompared c) {
	constexpr const char* kNames[] = {"ModelViewProj", "light direction", "point lights", "eye", "shadow rows", "other constants", "textures", "programs", "?"};
	return kNames[static_cast<int>(c)];
}

struct OnePassErrors {
	double mvp = 0.0;
	double direction = 0.0;
	double points = 0.0;
	double eye = 0.0;
	double shadowRows = 0.0;
	bool equal = true;
	int firstApart = -1;  // the first register not equal: pixel r as r, vertex r as 100 + r
	bool textures = true;
	bool programs = true;
};

// A float register's count as the engine wrote it (a small whole number), clamped to [0, limit].
inline int CountOf(float value, int limit) {
	const int n = value > 0.0f ? static_cast<int>(value + 0.5f) : 0;
	return n < limit ? n : limit;
}

inline void TransformPoint(const Mat4& m, const float p[3], double out[3]) {
	for (int r = 0; r < 3; ++r) {
		out[r] = m.m[r][0] * p[0] + m.m[r][1] * p[1] + m.m[r][2] * p[2] + m.m[r][3];
	}
}

// The relative error of a point against the expected, by the expected point's size (1 at least).
inline double PointError(const float actual[3], const double expected[3]) {
	double size = 1.0;
	double worst = 0.0;
	for (int i = 0; i < 3; ++i) {
		size = std::fmax(size, std::fabs(expected[i]));
		worst = std::fmax(worst, std::fabs(static_cast<double>(actual[i]) - expected[i]));
	}
	return worst / size;
}

inline bool SameRegister(const float a[4], const float b[4]) {
	return std::memcmp(a, b, 4 * sizeof(float)) == 0;
}

// The member's upload against the leader's taken through M (leader and member
// as the instance stream packs their worlds). With `memberWorld` (the shadow
// pair: DrawInstancingLogic.h WorldRows of the member) also its c21, c22, c24
// against those rows and c25, c26 against the leader's. False when either
// world is singular.
inline bool CompareOnePass(const OnePassState& leader, const OnePassState& member, const InstanceRows& leaderRows, const InstanceRows& memberRows,
                           const double (*memberWorld)[4], OnePassErrors* out) {
	*out = OnePassErrors{};
	Mat4 leaderInverse;
	Mat4 memberInverse;
	if (!InvertAffine(leaderRows, &leaderInverse) || !InvertAffine(memberRows, &memberInverse)) {
		return false;
	}
	const Mat4 m = Product(leaderInverse, ToMat4(memberRows));         // leader model space <- member model space
	const Mat4 mInverse = Product(memberInverse, ToMat4(leaderRows));  // member model space <- leader model space
	float mvpRows[4][4];
	std::memcpy(mvpRows, leader.vs, sizeof(mvpRows));
	const Mat4 mvp = Product(ToMat4FromRows(mvpRows), m);
	for (int r = 0; r < 4; ++r) {
		out->mvp = std::fmax(out->mvp, RowError(member.vs[r], mvp.m[r]));
	}
	// The eye: the pixel c1 the specular programs read (the vertex c14 the engine writes beside it is read
	// by no program of these two).
	double eye[3];
	TransformPoint(mInverse, leader.ps[kOnePassPixelEye], eye);
	out->eye = PointError(member.ps[kOnePassPixelEye], eye);
	// M's scale (uniform: NiTransform carries one): the radii shrink by it.
	const double det = m.m[0][0] * (m.m[1][1] * m.m[2][2] - m.m[1][2] * m.m[2][1]) - m.m[0][1] * (m.m[1][0] * m.m[2][2] - m.m[1][2] * m.m[2][0]) +
	                   m.m[0][2] * (m.m[1][0] * m.m[2][1] - m.m[1][1] * m.m[2][0]);
	const double scale = std::cbrt(std::fabs(det));
	const int directional = CountOf(leader.ps[kOnePassCounts][0], kOnePassMaxLights);
	const int lights = directional + CountOf(leader.ps[kOnePassCounts][1], kOnePassMaxLights - directional);
	int apart = -1;
	const auto same = [&apart](const float* a, const float* b, int r) {
		if (apart < 0 && !SameRegister(a, b)) {
			apart = r;
		}
	};
	same(member.ps[kOnePassCounts], leader.ps[kOnePassCounts], kOnePassCounts);
	for (int i = 0; i < lights; ++i) {
		const float* l = leader.ps[kOnePassLightData + 2 * i + 1];
		const float* a = member.ps[kOnePassLightData + 2 * i + 1];
		same(member.ps[kOnePassLightData + 2 * i], leader.ps[kOnePassLightData + 2 * i], kOnePassLightData + 2 * i);  // the colour
		if (i < directional) {
			double d[3];
			for (int r = 0; r < 3; ++r) {
				d[r] = mInverse.m[r][0] * l[0] + mInverse.m[r][1] * l[1] + mInverse.m[r][2] * l[2];
			}
			out->direction = std::fmax(out->direction, DirectionError(a, d));
			continue;
		}
		// In units: the engine's own reference is a float transform of absolute world positions (about 2e5 here,
		// a float step of 0.016), so its rounding is absolute, not relative to the model-space position.
		double p[3];
		TransformPoint(mInverse, l, p);
		for (int r = 0; r < 3; ++r) {
			out->points = std::fmax(out->points, std::fabs(static_cast<double>(a[r]) - p[r]));
		}
		const double radius = scale > 0.0 ? l[3] / scale : 0.0;
		out->points = std::fmax(out->points, std::fabs(a[3] - radius));
	}
	for (const int r : {0, 2, 3, 4, 5, 7, 8}) {
		same(member.ps[r], leader.ps[r], r);
	}
	same(member.vs[kOnePassFog], leader.vs[kOnePassFog], 100 + kOnePassFog);
	same(member.vs[kOnePassFog + 1], leader.vs[kOnePassFog + 1], 100 + kOnePassFog + 1);
	if (memberWorld != nullptr) {
		for (const int r : {0, 1, 3}) {
			out->shadowRows = std::fmax(out->shadowRows, RowError(member.vs[kOnePassShadowRows + r], memberWorld[r]));
		}
		same(member.vs[kOnePassShadowData], leader.vs[kOnePassShadowData], 100 + kOnePassShadowData);
		same(member.vs[kOnePassShadowData + 1], leader.vs[kOnePassShadowData + 1], 100 + kOnePassShadowData + 1);
	}
	out->equal = apart < 0;
	out->firstApart = apart;
	out->textures = member.textures[0] == leader.textures[0] && member.textures[1] == leader.textures[1];
	out->programs = member.vertexShader == leader.vertexShader && member.pixelShader == leader.pixelShader && member.declaration == leader.declaration;
	return true;
}

// The tolerances (stated for the ledger; the measured largest errors go beside them): rows and the eye relative
// to their size, the direction as 1 - cos, the point lights in units - a few float steps at the harbour's
// coordinates (|x| near 2e5: a step of 0.016; measured 2026-12-01 with 1e-4 relative: 657 of 138 107 copies
// over, all of them under 1.8e-4, the engine's own rounding).
constexpr double kOnePassRowTolerance = 1e-4;
constexpr double kOnePassDirectionTolerance = 1e-6;
constexpr double kOnePassPointTolerance = 0.1;

struct OnePassVerify {
	static constexpr int kKinds = static_cast<int>(OnePassCompared::kCount);
	std::uint64_t checked[kKinds] = {};
	std::uint64_t over[kKinds] = {};
	double largest[kKinds] = {};

	void Note(const OnePassErrors& e) {
		NoteError(OnePassCompared::kMvp, e.mvp, kOnePassRowTolerance);
		NoteError(OnePassCompared::kDirection, e.direction, kOnePassDirectionTolerance);
		NoteError(OnePassCompared::kPoints, e.points, kOnePassPointTolerance);
		NoteError(OnePassCompared::kEye, e.eye, kOnePassRowTolerance);
		NoteError(OnePassCompared::kShadowRows, e.shadowRows, kOnePassRowTolerance);
		NoteEqual(OnePassCompared::kEqual, e.equal);
		NoteEqual(OnePassCompared::kTextures, e.textures);
		NoteEqual(OnePassCompared::kPrograms, e.programs);
	}

private:
	void NoteError(OnePassCompared c, double error, double tolerance) {
		const int i = static_cast<int>(c);
		++checked[i];
		over[i] += error > tolerance ? 1u : 0u;
		largest[i] = std::fmax(largest[i], error);
	}
	void NoteEqual(OnePassCompared c, bool equal) {
		const int i = static_cast<int>(c);
		++checked[i];
		over[i] += equal ? 0u : 1u;
	}
};

// Whether a copy is apart in anything mode 1 compares.
inline bool OnePassApart(const OnePassErrors& e) {
	return e.mvp > kOnePassRowTolerance || e.direction > kOnePassDirectionTolerance || e.points > kOnePassPointTolerance || e.eye > kOnePassRowTolerance ||
	       e.shadowRows > kOnePassRowTolerance ||
	       !e.equal || !e.textures || !e.programs;
}

inline void FormatOnePassVerify(const OnePassVerify& v, char* out, std::size_t size) {
	int used = std::snprintf(out, size, "Route: draw instancing verify (one pass) -");
	for (int i = 0; i < OnePassVerify::kKinds && used > 0 && static_cast<std::size_t>(used) < size; ++i) {
		const bool rebuilt = i <= static_cast<int>(OnePassCompared::kShadowRows);
		used += std::snprintf(out + used, size - static_cast<std::size_t>(used), rebuilt ? "%s %s %llu checked, %llu over (largest %.2e)" : "%s %s %llu checked, %llu over",
		                      i == 0 ? "" : ";", OnePassComparedName(static_cast<OnePassCompared>(i)), static_cast<unsigned long long>(v.checked[i]),
		                      static_cast<unsigned long long>(v.over[i]), v.largest[i]);
	}
}

}  // namespace obng::plugin::draw_instancing
