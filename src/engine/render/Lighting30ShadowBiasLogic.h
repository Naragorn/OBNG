#pragma once
// [Probe] Lighting30ShadowBias - an actor's shadow on one-pass geometry begins as close to what casts it as the game's
// own does (the plugin's Lighting30ShadowBias.cpp). On with [Probe] Lighting30Kinds only.
//
// What differs (read 2026-12-31 in the nineteen shader packages): SM3023.pso, the one program Lighting30Shader draws an
// actor's shadow with (passes 0x14E .. 0x151, which [Probe] Lighting30Shadows gives the moved geometry), compares the
// depth with the shadow map under a bias of -1/256 of the light's radius. The programs the game draws the same shadow
// with on ShadowLightShader's geometry, SLS2076 .. SLS2081, take -1/5120. Everything else in them agrees: the map's
// coordinates, the darkening by 0.6 of the light's colour, the fade towards the light's edge. So what stands closer to
// a surface than twenty times the game's bias casts no shadow on it. It shows on the caster itself, with the video
// option "Self Shadows" (bActorSelfShadowing): measured the same day, a shoulder plate's shadow on the mail and the
// eyelid's on the eye were gone, the head's on the collar was smaller (knowledge/lighting-passes.md).
//
// The change is one number of the program's own, set in the bytecode the shader package holds in memory before the game
// makes the program from it - where Lighting30Clip.cpp stands already. Found by what it is, not by a place: the one
// value of exactly -1/256 among the constants defined in a program that reads the sampler ShadowMap. All nine packages
// with one-pass programs have it in SM3023.pso once and nowhere else.
//
// Left as it is: the number of samples. The one-pass program takes seventeen, the game's two, five or nine by the option
// "Shadow Filtering", so the edges stay as soft as with the option at its highest.
//
// 64-bit clean: token spans and plain values, no pointers kept.

#include <cstddef>
#include <cstdint>

#include "engine/render/Lighting30ClipLogic.h"

namespace obng::engine::render::lighting30_shadow_bias {

namespace clip = obng::engine::render::lighting30_clip;

inline constexpr std::uint32_t kOnePassBias = 0xBB800000;  // -0.00390625f, SM3023.pso
inline constexpr std::uint32_t kGameBias = 0xB94CCCCD;     // -0.0001953125f, SLS2076.pso .. SLS2081.pso
inline constexpr std::uint32_t kSamplerSet = 3;            // the constant table's register set of samplers
inline constexpr std::uint32_t kDefinedWords = 5;          // def: the register, then its four values

// What OBNG runs with when OBNG.ini has no key: on, so for players who keep their INI too.
constexpr int Shipped() {
	return 1;
}

constexpr bool On(int ini, bool kindsOn) {
	return kindsOn && ini > 0;
}

enum class Outcome { kOther, kFix, kNoBias, kSeveral };

struct Found {
	Outcome outcome = Outcome::kOther;
	std::size_t at = 0;  // the token that holds the bias, with kFix
};

// Where a program's bias stands. kOther: it reads no shadow map; kNoBias: it does, and defines no such value (the
// lighting programs with a tree's shadow); kSeveral: more than one, so which is the bias is not known.
constexpr Found FindBias(const std::uint32_t* tokens, std::size_t count) {
	const clip::TablePlace table = clip::TableOf(tokens, count);
	if (clip::RegisterInTable(tokens, table.at, table.bytes, "ShadowMap", kSamplerSet) == clip::kNone) {
		return {};
	}
	Found found{Outcome::kNoBias, 0};
	std::size_t i = 1;
	while (i < count && tokens[i] != clip::kEnd) {
		const std::uint32_t token = tokens[i];
		const std::uint32_t length = clip::OpOf(token) == clip::kComment ? clip::CommentWords(token) : clip::LengthOf(token);
		if (clip::OpOf(token) == clip::kDef && length == kDefinedWords && i + length < count) {
			for (std::size_t value = i + 2; value <= i + length; ++value) {
				if (tokens[value] != kOnePassBias) {
					continue;
				}
				if (found.outcome == Outcome::kFix) {
					return {Outcome::kSeveral, 0};
				}
				found = {Outcome::kFix, value};
			}
		}
		i += 1 + length;
	}
	return found;
}

}  // namespace obng::engine::render::lighting30_shadow_bias
