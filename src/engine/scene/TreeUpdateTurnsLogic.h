#pragma once
// The trees' update by turns - the decisions, over plain values ([Route] TreeUpdateEvery in the plugin's TreeUpdateTurns.cpp).
//
// BSTreeNode::UpdateSelectedDownwardPass 0x00563F20 runs once a frame for every tree of the loaded cells: a test against the
// camera's frustum, then for the trees inside it the tree's level of detail from its distance (BSTreeModel::Update 0x00560220:
// which of its geometries show, and their alpha test values) and the node pass over its children. In the woods at -27 -3 that is
// 1.1 ms a frame, 533 trees, 244 of them inside (measured 2026-12-27, Steam Deck). A tree stands still: only the camera's place
// changes what comes out.
//
// Here a tree in the frustum is updated in one frame of n, the trees taking turns by their handle, and at once when its last
// update is n frames old or more (it was not in the frustum at its turn), when the camera is further than kMoveUnits from where
// it was at that update,
// when its test for something in its leaves is due (0x00563F90: the update holds that too), and when another tree stands at
// its address. What that changes on purpose (class C): a tree's level of detail follows the camera up to n - 1 frames late.
// The frustum test is the game's own (0x0047F7B0, the planes it keeps at 0x00B34398), done here for all the trees.
//
// 64-bit clean: a tree is a std::uint32_t handle.
#include <cstdint>

namespace obng::engine::scene::tree_update_turns {

inline constexpr float kMoveUnits = 128.0f;  // about 1.8 m; the fade of a tree's levels goes over thousands of units

struct Place {
	float x = 0.0f, y = 0.0f, z = 0.0f;
	constexpr bool operator==(const Place&) const = default;
};

// A plane as the game keeps it: the normal, then the constant. Outside: the sphere lies whole on the side the normal points
// away from (0x0047DA70 gives 2).
struct Plane {
	float normal[3];
	float constant;
};
struct Sphere {
	float centre[3];
	float radius;
};
constexpr bool Outside(const Plane& p, const Sphere& s) {
	const float distance = p.normal[0] * s.centre[0] + p.normal[1] * s.centre[1] + p.normal[2] * s.centre[2] - p.constant;
	return distance <= -s.radius;
}
constexpr bool InFrustum(const Plane (&planes)[6], const Sphere& s) {
	for (const Plane& p : planes) {
		if (Outside(p, s)) { return false; }
	}
	return true;
}

// The game's timer of a tree's leaf test (0x00563F90): due without a time yet, or when the time has passed.
constexpr bool LeafTestDue(float next, float now) { return next == 0.0f || !(now <= next); }

enum class Why : std::uint8_t { Rest, New, Entered, Turn, Moved, Leaves, NoRoom };  // Rest: left out, the others update

struct Counts {
	std::uint64_t rest = 0, fresh = 0, entered = 0, turn = 0, moved = 0, leaves = 0, noRoom = 0;
	std::uint64_t outside = 0;  // trees not in the frustum
};

class Turns {
public:
	static constexpr std::uint32_t kSlots = 4096;  // a power of two
	static constexpr std::uint32_t kProbe = 16;
	static constexpr std::uint32_t kStale = 256;   // frames after which a tree's place may be taken over

	// A tree inside the frustum in `frame`: whether it is updated now.
	Why Decide(std::uint32_t tree, const Place& stands, const Place& camera, bool leavesDue, std::uint32_t frame, std::uint32_t every, Counts& counts) {
		Slot* s = Claim(tree, frame);
		if (s == nullptr) {
			++counts.noRoom;
			return Why::NoRoom;
		}
		const Why why = !s->known || !(s->stands == stands)      ? Why::New
		                : Apart(s->camera, camera)               ? Why::Moved
		                : leavesDue                              ? Why::Leaves
		                : (frame + PhaseOf(tree, every)) % every == 0 ? Why::Turn
		                : frame - s->updated >= every        ? Why::Entered
		                                                         : Why::Rest;
		s->seen = frame;
		if (why != Why::Rest) {
			s->known = true;
			s->stands = stands;
			s->updated = frame;
			s->camera = camera;
		}
		Count(why, counts);
		return why;
	}

private:
	struct Slot {
		std::uint32_t tree = 0, seen = 0, updated = 0;
		bool known = false;
		Place stands, camera;
	};
	static constexpr std::uint32_t Hash(std::uint32_t tree) { return tree * 2654435761u; }
	static constexpr std::uint32_t PhaseOf(std::uint32_t tree, std::uint32_t every) { return (Hash(tree) >> 8) % every; }
	static constexpr bool Apart(const Place& a, const Place& b) {
		const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
		return !(x * x + y * y + z * z <= kMoveUnits * kMoveUnits);  // a value that is not a number: apart
	}
	static void Count(Why why, Counts& c) {
		switch (why) {
		case Why::Rest: ++c.rest; break;
		case Why::New: ++c.fresh; break;
		case Why::Entered: ++c.entered; break;
		case Why::Turn: ++c.turn; break;
		case Why::Moved: ++c.moved; break;
		case Why::Leaves: ++c.leaves; break;
		case Why::NoRoom: ++c.noRoom; break;
		}
	}
	Slot* Claim(std::uint32_t tree, std::uint32_t frame) {
		Slot* spare = nullptr;
		for (std::uint32_t i = 0; i < kProbe; ++i) {
			Slot& s = slots_[((Hash(tree) >> 20) + i) & (kSlots - 1)];
			if (s.tree == tree) { return &s; }
			if (spare == nullptr && (s.tree == 0 || frame - s.seen > kStale)) { spare = &s; }
		}
		if (spare != nullptr) {
			*spare = Slot{};
			spare->tree = tree;
			spare->seen = frame;
		}
		return spare;
	}
	Slot slots_[kSlots];
};
static_assert(Turns::kSlots == 1u << 12, "Claim's shift gives twelve bits");

}  // namespace obng::engine::scene::tree_update_turns
