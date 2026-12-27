#pragma once

// The bones of an actor's skeleton that nothing hangs on: which ones the flat
// run (SceneUpdateLogic.h) leaves out, and which fingers the animation leaves
// out as well.

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "engine/scene/SceneUpdateLogic.h"

namespace obng::engine::scene::scene_update {

// ---- Bones nothing hangs on ----------------------------------------------------------------
//
// A replaced skeleton can carry several times the game's bones (read
// 2026-11-11: 295 nodes against 71), most of them for meshes an actor does
// not wear. Such a bone's controllers and world transform are computed every
// frame and read by nobody. An entry is unused when it is a node other than
// the root, the port says its name is one that may be left out (a list of
// names no skeleton of the game has: nothing in the engine can ask for it by
// name), it has no collision object, no geometry of the tree is skinned to
// it, and every child is unused too - so the whole subtree is nodes of that
// kind, without geometry, and in the original its bound's radius is 0.
// Leaving it out changes no value of any other entry (derived: a child
// depends on its parent, never the other way; the bound merge skips a radius
// of 0), provided its controllers write nothing but the node itself.
//   bool MayBeUnused(Handle)    by name
//   bool HasCollision(Handle)   +0xA8 set
//   bool IsSkinBone(Handle)     a bone or the root parent of a skin instance in this tree
template <class Port>
concept BonePort = requires(const Port& p, Handle h) {
	{ p.MayBeUnused(h) } -> std::same_as<bool>;
	{ p.HasCollision(h) } -> std::same_as<bool>;
	{ p.IsSkinBone(h) } -> std::same_as<bool>;
};

template <BonePort Port>
std::vector<std::uint8_t> UnusedBones(const Order& order, const Port& port) {
	std::vector<std::uint8_t> unused(order.entries.size(), 0);
	// Backwards: an entry's children all come after it.
	for (std::size_t n = order.entries.size(); n-- > 1;) {
		const Entry& e = order.entries[n];
		if (e.kind != Kind::Node || !port.MayBeUnused(e.object) || port.HasCollision(e.object) || port.IsSkinBone(e.object)) {
			continue;
		}
		bool all = true;
		for (std::uint32_t c = 0; c < e.childCount && all; ++c) {
			all = unused[order.children[e.childrenBegin + c]] != 0;
		}
		unused[n] = all ? 1 : 0;
	}
	return unused;
}

inline std::size_t CountUnused(const std::vector<std::uint8_t>& unused) {
	std::size_t n = 0;
	for (std::uint8_t u : unused) {
		n += u != 0 ? 1u : 0u;
	}
	return n;
}

// ---- Fingers at rest -----------------------------------------------------------------------
//
// A creature's body need not use its skeleton's fingers: none of the game's
// zombie parts is skinned to the left hand's 15. The animation moves them all
// the same: BSTransCon::UpdateAllButTarget 0x0047C740 evaluates every target
// whose flags have bit 1 (read 0x0047C7FB), the bit the engine's own bone
// levels of detail switch (NiBSBoneLODController::SetBoneLOD 0x006FD5D0). An
// unused finger's bit is cleared, so both the animation and the run pass it by.
//
// The names are the game's own here, so more is asked than for a name no
// skeleton has: the actor is not equipped by bone name (BipedAnim looks up
// "Bip01 L Finger1"; every person's skeleton, the first person's and the armed
// creatures' have a Quiver or Torch bone), and the tree holds no subtree the
// order does not list (an Other entry could hide a geometry skinned to one).
inline bool IsFinger(std::string_view name) { return name.starts_with("Bip01 L Finger") || name.starts_with("Bip01 R Finger"); }
inline bool IsEquipmentBone(std::string_view name) { return name == "Quiver" || name == "Torch" || name == "SideWeapon" || name == "BackWeapon"; }

//   string_view Name(Handle)    empty for none
template <class Port>
concept FingerPort = requires(const Port& p, Handle h) {
	{ p.Name(h) } -> std::same_as<std::string_view>;
	{ p.HasCollision(h) } -> std::same_as<bool>;
	{ p.IsSkinBone(h) } -> std::same_as<bool>;
};

template <FingerPort Port>
bool FingersMayRest(const Order& order, const Port& port) {
	for (const Entry& e : order.entries) {
		if (e.kind == Kind::Other || (e.kind == Kind::Node && IsEquipmentBone(port.Name(e.object)))) {
			return false;
		}
	}
	return true;
}

// Per entry 1 for a finger nothing hangs on.
template <FingerPort Port>
std::vector<std::uint8_t> RestingFingers(const Order& order, const Port& port) {
	struct Fingers {
		const Port& port;
		bool MayBeUnused(Handle h) const { return IsFinger(port.Name(h)); }
		bool HasCollision(Handle h) const { return port.HasCollision(h); }
		bool IsSkinBone(Handle h) const { return port.IsSkinBone(h); }
	};
	return UnusedBones(order, Fingers{port});
}

}  // namespace obng::engine::scene::scene_update
