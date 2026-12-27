#pragma once
// The water's reflection at rest - the decisions, over plain values ([Route] WaterReflectionEvery in the plugin's
// WaterReflectionRest.cpp).
//
// TESWaterSystem::UpdateWaterSystem 0x0049E880 renders the mirrored scene into a 256 x 256 texture once a frame outdoors
// whenever the water type reflects (0x0049BEF0, TESWaterSystem::RenderWaterGroupStencil), whether any water is in the picture
// or not: 0.62 ms a frame in the woods at -27 -3 (measured 2026-12-27, Steam Deck, run ta-1). The texture has one reader, the
// water shader's pipeline step 0x007DCBD0 (read: tes4decomp WaterShader.cpp, the only use of pReflectionTexture). The game
// itself leaves the render out in complex scenes and keeps the old texture (the test at 0x0049E9A7).
//
// A draw of water says little: the woods draw four a frame, all of them behind the ground (measured 2026-12-27, run wa-1, and
// no water in its pictures). So the graphics card counts the pixels each draw leaves (an occlusion query), and water is seen
// when a draw left one. The answers come some frames late and are never waited for.
//
// Here: while no water was seen for kLinger frames, the reflection is rendered one frame in `every` only, and at once when the
// camera has turned or moved further than the limits since the last render. What that changes on purpose (class C): in the
// first frames that show water again, until the card's answer is there, the reflection is up to every - 1 frames old and seen
// from at most the limits away; from then on it is the game's again.
//
// 64-bit clean: plain values only.
#include <cstdint>

namespace obng::engine::render::water_reflection_rest {

inline constexpr std::uint32_t kLinger = 90;         // frames with every render after the last water seen
inline constexpr float kTurnCosine = 0.99939f;       // 2 degrees
inline constexpr float kMoveUnits = 100.0f;          // about 1.4 m

// The camera of a frame: its world rotation (row by row) and its place.
struct Camera {
	float rotation[9] = {};
	float place[3] = {};
};

// Whether b looks another way than a or stands elsewhere, past the limits. The angle between two rotations: the sum of the
// products of their entries is 1 + 2 cos. A value that is not a number counts as moved.
constexpr bool Moved(const Camera& a, const Camera& b) {
	float sum = 0.0f;
	for (int i = 0; i < 9; ++i) { sum += a.rotation[i] * b.rotation[i]; }
	float apart = 0.0f;
	for (int i = 0; i < 3; ++i) { apart += (a.place[i] - b.place[i]) * (a.place[i] - b.place[i]); }
	return !(sum >= 1.0f + 2.0f * kTurnCosine) || !(apart <= kMoveUnits * kMoveUnits);
}

enum class Why : std::uint8_t { First, Water, Turn, Camera, Rest };  // Rest: left out, the others render

struct Counts {
	std::uint64_t first = 0, water = 0, turn = 0, camera = 0, rest = 0;
	std::uint64_t waterDraws = 0, unseen = 0, unasked = 0;  // draws; answers without a pixel; draws without a question
};

// The questions out at the graphics card, asked and answered in one order: a ring of kRoom places. The caller owns the
// queries, one a place.
class Questions {
public:
	static constexpr std::uint32_t kRoom = 64;
	static constexpr std::uint32_t kNone = kRoom;
	// The place for the next question; kNone when all are out (the draw then counts as seen).
	std::uint32_t Next() const { return out_ < kRoom ? (first_ + out_) % kRoom : kNone; }
	void Asked() { ++out_; }
	// The question asked longest ago; kNone when none is out.
	std::uint32_t Oldest() const { return out_ != 0 ? first_ : kNone; }
	void Answered() {
		first_ = (first_ + 1) % kRoom;
		--out_;
	}

private:
	std::uint32_t first_ = 0, out_ = 0;
};

class Rest {
public:
	// Water is in the picture, or nobody can say that it is not.
	void WaterSeen() { seen_ = true; }

	// One frame's call. every <= 1: render always, as the game.
	Why Decide(const Camera& camera, std::uint32_t every) {
		sinceWater_ = seen_ ? 0u : (sinceWater_ < kLinger ? sinceWater_ + 1u : kLinger);
		seen_ = false;
		++sinceRender_;
		Why why = Why::Rest;
		if (!rendered_ || every <= 1) {
			why = Why::First;
		} else if (sinceWater_ < kLinger) {
			why = Why::Water;
		} else if (sinceRender_ >= every) {
			why = Why::Turn;
		} else if (Moved(last_, camera)) {
			why = Why::Camera;
		}
		Count(why);
		if (why != Why::Rest) {
			rendered_ = true;
			sinceRender_ = 0;
			last_ = camera;
		}
		return why;
	}

	Counts counts;

private:
	void Count(Why why) {
		switch (why) {
		case Why::First: ++counts.first; break;
		case Why::Water: ++counts.water; break;
		case Why::Turn: ++counts.turn; break;
		case Why::Camera: ++counts.camera; break;
		case Why::Rest: ++counts.rest; break;
		}
	}
	bool rendered_ = false;
	bool seen_ = false;
	std::uint32_t sinceWater_ = 0;   // a new game starts as if water had just been seen
	std::uint32_t sinceRender_ = 0;
	Camera last_;
};

}  // namespace obng::engine::render::water_reflection_rest
