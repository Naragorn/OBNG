#pragma once
// [Route] CellAttachOnce: a grid's move works out each new cell's nodes once instead of several times over (the
// plugin's CellAttachOnce.cpp).
//
// Read 2027-01-01 (Oblivion.exe 1.2.416, objdump; names from tes4decomp TES.cpp GridArrayLoad, TESObjectCELL.cpp
// AttachToWorld, AttachModels and UpdateReferences3DandProcess, TESObjectREFR.cpp UpdateReference3D). TES::
// GridArrayLoad 0x00444340 attaches the new cells in two loops. For a cell that waited in the buffer with its models:
//   loop 1  AttachToWorld 0x004D63A0: the cell's root UpdateProperties (0x004D642F) and Update (0x004D643E)
//   loop 2  AttachModels 0x004D5BD0: the root's Update again (0x004D5C1D), then for every reference with a model its
//           node's Update once more (0x004DC207), each with a merge of all its siblings' bounds on the way up
//           the root's UpdateProperties again (0x00444669) and UpdateEffects
//           UpdateProperties (0x00444678) and UpdateEffects (0x00444680) of the land of the whole grid, a cell
// Measured with [Timed] on the flight over Open Bravil (Steam Deck, the long steps, mean and most): UpdateProperties
// 4.6 and 6.3 ms of 15.1 and 20.6 ms of the whole load, the references' updates 5.2 and 7.9 ms.
//
// What is left out, and why nothing is lost:
// - The root's first UpdateProperties. UpdatePropertiesDownward takes its parent's state and its own properties and
//   writes every state below anew; the second call in the same load overwrites all of the first. A root whose second
//   call does not come is given its own at the load's end.
// - The land's, but for one at the load's end: no land is attached in loop 2.
// - The root's second Update (0x004D5C1D): its first one ran in the same load, and what a script or a respawn moved
//   in between is caught by the next point.
// - A reference's Update right after its root's: the root's pass has put the whole tree in place. Not for an actor
//   (it is moved to high process in between) and not for a node that does not stand where its parent and its own
//   transform put it (a model that came in between, a body Havok moves) - that one is updated as before.
// Class A: the states that are written last are the game's. 64-bit clean: nodes are handles behind the caller's reads.
#include <cstddef>
#include <cstdint>

#include "engine/scene/SceneUpdateLogic.h"

namespace obng::engine::world::cell_attach_once {

// What OBNG runs with when OBNG.ini has no key.
constexpr int Shipped() {
	return 0;
}

// 1 leaves the repeats out; 2 checks in the game: each of a reference's updates that would be left out is made, and the
// nodes it changed are counted.
enum class Mode { Off, Route, Check };

constexpr Mode ModeOf(int ini) {
	return ini == 1 ? Mode::Route : ini == 2 ? Mode::Check : Mode::Off;
}

using Handle = std::uint32_t;

// The roots whose first UpdateProperties was left out and whose second one is still to come.
class Owed {
public:
	static constexpr std::size_t kMost = 64;  // a move brings five to nine cells

	// False: no room - the call is made now.
	constexpr bool Keep(Handle root) {
		for (std::size_t i = 0; i < count_; ++i) {
			if (roots_[i] == root) {
				return true;
			}
		}
		if (count_ == kMost) {
			return false;
		}
		roots_[count_++] = root;
		return true;
	}
	constexpr bool Has(Handle root) const {
		for (std::size_t i = 0; i < count_; ++i) {
			if (roots_[i] == root) {
				return true;
			}
		}
		return false;
	}
	// The root's own call came.
	constexpr void Paid(Handle root) {
		for (std::size_t i = 0; i < count_; ++i) {
			if (roots_[i] == root) {
				roots_[i] = roots_[--count_];
				return;
			}
		}
	}
	// One that is left, 0 when there is none.
	constexpr Handle Take() { return count_ == 0 ? 0 : roots_[--count_]; }
	constexpr std::size_t Size() const { return count_; }

private:
	Handle roots_[kMost] = {};
	std::size_t count_ = 0;
};

using Transform = obng::engine::scene::scene_update::Transform;

constexpr float Off(float a, float b) {
	return a < b ? b - a : a - b;
}

// Whether the node stands where its parent and its own transform put it (`expected`: their composition). Within the
// rounding of single floats: 0.02 units at a world's coordinates of some ten thousand, 1e-4 of a rotation or a scale.
// A value that is no number is never in place.
constexpr float kPlaceWithin = 0.02f, kTurnWithin = 1e-4f;
constexpr float kBoundWithin = 0.5f;  // mode 2: a bound merged in another order is rounded another way

constexpr bool InPlace(const Transform& expected, const Transform& world) {
	for (int i = 0; i < 3; ++i) {
		if (!(Off(expected.pos[i], world.pos[i]) <= kPlaceWithin)) {
			return false;
		}
	}
	for (int i = 0; i < 9; ++i) {
		if (!(Off(expected.rot[i], world.rot[i]) <= kTurnWithin)) {
			return false;
		}
	}
	return Off(expected.scale, world.scale) <= kTurnWithin;
}

// Whether the node hangs below the root, `parentOf` the caller's read. A reference's node is a few levels down.
constexpr int kDeepest = 16;

template <typename ParentOf>
constexpr bool Under(Handle node, Handle root, ParentOf parentOf) {
	for (int level = 0; level < kDeepest && node != 0; ++level) {
		node = parentOf(node);
		if (node == root) {
			return root != 0;
		}
	}
	return false;
}

struct Counts {
	unsigned long long loads = 0, wholeLeftOut = 0, rootsLeftOut = 0, rootsAtEnd = 0, landLeftOut = 0, landAtEnd = 0;
	unsigned long long updatesLeftOut = 0, updatesActor = 0, updatesNotInPlace = 0, updatesElsewhere = 0;
	unsigned long long checked = 0, checkedNodes = 0, changedNodes = 0;
	float farthest = 0.0f;
	// Mode 2, before a new cell's properties are worked out: its geometries, those without a state, those whose state changes.
	unsigned long long geometries = 0, noState = 0, otherState = 0;
};

}  // namespace obng::engine::world::cell_attach_once
