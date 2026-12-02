#pragma once
// [Probe] DrawSizeCensus and [Route] OcclusionCullSmall: how large the eye pass's draws are on screen, and a rule
// that leaves the smallest out.
//
// Why (measured 2026-11-30, Anvil's harbour with Better Cities at Nadi's Windows settings): with the view distance
// sliders at their top ([LOD] fLODFadeOutMultObjects / Items / Actors 15) nothing fades out with distance, the eye
// pass draws 2 000 - 2 200 geometries where the Linux game's 5 / 2 / 5 drew 830 - 1 450, and the scene's cull and
// draw takes 5.2 ms a frame. The game's own fade drops a thing by its distance alone, whatever its size; a rule by
// the size on screen keeps a far tower and drops a far tankard.
//
// The size is the bound's radius on screen in pixels: radius / distance * focal, the distance from the camera to the
// bound's centre, the focal length in pixels a unit (the projection's x scale times half the eye's width). A bound
// the camera stands in is as large as can be.
//
// The census counts every draw's size class, drawn and left out by the culler. The rule (a pixel limit, 0 off)
// leaves out a draw the culler would draw when its radius is under the limit - not a skinned one (an actor's parts
// are small and matter), not the far LOD. Class C: the picture changes on purpose; a measuring switch until Nadi
// has looked. Alternating: the summary's windows in turn without and with the rule.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace obng::plugin::draw_size {

constexpr float kEdges[] = {1.0f, 2.0f, 4.0f, 8.0f, 16.0f, 32.0f, 64.0f, 128.0f};
constexpr std::uint32_t kClasses = sizeof(kEdges) / sizeof(kEdges[0]) + 1;  // under each edge, and the rest
constexpr float kHuge = 1.0e9f;

// The focal length in pixels a unit at distance 1: the projection's x scale (its first element) times half the
// eye's width.
constexpr float FocalPixels(float projectionXScale, std::uint32_t eyeWidth) { return projectionXScale * 0.5f * static_cast<float>(eyeWidth); }

inline float ScreenRadius(const float centre[3], float radius, const float eye[3], float focalPixels) {
	const float dx = centre[0] - eye[0];
	const float dy = centre[1] - eye[1];
	const float dz = centre[2] - eye[2];
	const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
	if (!(radius > 0.0f) || !(focalPixels > 0.0f)) {
		return kHuge;  // no bound or no camera: never small
	}
	return distance <= radius ? kHuge : radius / distance * focalPixels;
}

constexpr std::uint32_t Class(float pixels) {
	std::uint32_t c = 0;
	while (c + 1 < kClasses && !(pixels < kEdges[c])) {
		++c;
	}
	return c;
}

// The rule: a draw the culler would draw, not skinned, not far LOD, under the limit. A limit of 0 is off.
constexpr bool Small(float pixels, float limit, bool skinned, bool lod, bool drawn) {
	return limit > 0.0f && drawn && !skinned && !lod && pixels < limit;
}

struct Counts {
	std::uint64_t passes = 0;
	std::uint64_t drawn[kClasses] = {};    // the culler draws them
	std::uint64_t hidden[kClasses] = {};   // the culler leaves them out
	std::uint64_t skinned = 0;             // of the drawn: skinned
	std::uint64_t small = 0;               // left out by the rule
	// Within kNearUnits of the eye (the bound's nearest point): the player's arms, hands and what they hold are there.
	std::uint64_t nearSkinnedDrawn = 0;
	std::uint64_t nearSkinnedHidden = 0;
	std::uint64_t nearHidden = 0;  // skinned or not
};

constexpr float kNearUnits = 150.0f;  // about 2.1 m

class State {
public:
	void Set(float limit, bool alternate) {
		*this = State{};
		limit_ = limit;
		alternate_ = alternate && limit > 0.0f;
		on_ = !alternate_;
	}

	// A summary window ended: with the alternation the next runs the other way (the first runs without the rule).
	void NextWindow() {
		if (alternate_) {
			on_ = !on_;
		}
	}

	// The limit this window runs with.
	float Limit() const { return on_ ? limit_ : 0.0f; }

	// One draw asked about for the first time in this frame; true when the rule leaves it out.
	bool Note(float pixels, bool skinned, bool lod, bool drawn) {
		const std::uint32_t c = Class(pixels);
		++(drawn ? counts_.drawn[c] : counts_.hidden[c]);
		counts_.skinned += drawn && skinned ? 1 : 0;
		if (!Small(pixels, Limit(), skinned, lod, drawn)) {
			return false;
		}
		++counts_.small;
		return true;
	}

	// A draw whose bound comes within kNearUnits of the eye.
	void NoteNear(bool skinned, bool drawn) {
		counts_.nearSkinnedDrawn += skinned && drawn ? 1 : 0;
		counts_.nearSkinnedHidden += skinned && !drawn ? 1 : 0;
		counts_.nearHidden += drawn ? 0 : 1;
	}

	void Pass() { ++counts_.passes; }
	const Counts& Total() const { return counts_; }

private:
	float limit_ = 0.0f;
	bool alternate_ = false;
	bool on_ = true;
	Counts counts_;
};

inline Counts Window(const Counts& now, const Counts& last) {
	Counts w;
	w.passes = now.passes - last.passes;
	for (std::uint32_t c = 0; c < kClasses; ++c) {
		w.drawn[c] = now.drawn[c] - last.drawn[c];
		w.hidden[c] = now.hidden[c] - last.hidden[c];
	}
	w.skinned = now.skinned - last.skinned;
	w.small = now.small - last.small;
	w.nearSkinnedDrawn = now.nearSkinnedDrawn - last.nearSkinnedDrawn;
	w.nearSkinnedHidden = now.nearSkinnedHidden - last.nearSkinnedHidden;
	w.nearHidden = now.nearHidden - last.nearHidden;
	return w;
}

// "Probe: draw sizes (limit 4 px) - 398 passes; a pass's draws by radius on screen, drawn (hidden): under 1 px 12.0
// (3.1), ... 128 px and more 80.2 (0.0); skinned 61.0 of the drawn; the rule left out 412.5 a pass"
inline int FormatSummary(const Counts& w, float limit, char* out, std::size_t size) {
	const double passes = w.passes != 0 ? static_cast<double>(w.passes) : 1.0;
	int at = std::snprintf(out, size, "Probe: draw sizes (limit %.0f px) - %llu passes; a pass's draws by radius on screen, drawn (hidden):",
	                       static_cast<double>(limit), static_cast<unsigned long long>(w.passes));
	for (std::uint32_t c = 0; c < kClasses && at > 0 && static_cast<std::size_t>(at) < size; ++c) {
		char label[32];
		if (c + 1 < kClasses) {
			std::snprintf(label, sizeof(label), "under %.0f px", static_cast<double>(kEdges[c]));
		} else {
			std::snprintf(label, sizeof(label), "%.0f px and more", static_cast<double>(kEdges[kClasses - 2]));
		}
		at += std::snprintf(out + at, size - static_cast<std::size_t>(at), "%s %s %.1f (%.1f)", c == 0 ? "" : ",", label,
		                    static_cast<double>(w.drawn[c]) / passes, static_cast<double>(w.hidden[c]) / passes);
	}
	if (at > 0 && static_cast<std::size_t>(at) < size) {
		at += std::snprintf(out + at, size - static_cast<std::size_t>(at), "; skinned %.1f of the drawn; the rule left out %.1f a pass",
		                    static_cast<double>(w.skinned) / passes, static_cast<double>(w.small) / passes);
	}
	if (at > 0 && static_cast<std::size_t>(at) < size) {
		at += std::snprintf(out + at, size - static_cast<std::size_t>(at),
		                    "; within %.0f units of the eye: skinned %.2f hidden of %.2f, all hidden %.2f a pass (%llu skinned, %llu all in the window)",
		                    static_cast<double>(kNearUnits), static_cast<double>(w.nearSkinnedHidden) / passes,
		                    static_cast<double>(w.nearSkinnedHidden + w.nearSkinnedDrawn) / passes, static_cast<double>(w.nearHidden) / passes,
		                    static_cast<unsigned long long>(w.nearSkinnedHidden), static_cast<unsigned long long>(w.nearHidden));
	}
	return at;
}

}  // namespace obng::plugin::draw_size
