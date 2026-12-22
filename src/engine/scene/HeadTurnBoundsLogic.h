#pragma once
// [Route] HeadTurnBounds: turning an actor's head works out the bounds on the way up at most once.
//
// Read 2026-12-22 (objdump and tes4decomp BSFaceGenNiNode.cpp:403, BSBipNode.cpp:358, NiAVObject.cpp:531):
// BSFaceGenNiNode::UpdateDownwardPass 0x0055D4C0 turns the head bone and has BSBipNode::UpdateNodeButSkip 0x0047CA90
// (its only call, at 0x0055D78B) update the bone's other children. Each goes through NiAVObject::Update 0x00707370,
// which ends in the parent's NiNode::UpdateUpwardPass 0x00709EC0: every node from the head bone to the scene's root
// merges all its children's bounds again, the scene nodes with every actor among them, once per child of the bone.
//
// NiNode::UpdateWorldBound 0x0070A360 starts from radius 0, so the last pass alone decides (derived). Inside OBNG's
// skeleton run (SceneUpdateLogic.h) not even that one lasts: the run merges every plain node's bound from the
// children after the forward pass and then runs the root's parent's upward pass. There the passes are left out when
// every node from the head bone to the run's root is a plain one. An object with its own update between runs in the
// original, which goes on from the bounds it finds: one pass is kept for it. Class B: nothing may read a bound on the
// way up in between. Nothing is kept past the call, unlike AttachBoundBatch. 64-bit clean: handles.
#include <cstdint>

namespace obng::engine::scene::head_turn {

using Handle = std::uint32_t;

inline constexpr std::uint32_t kMostLevels = 64;  // a skeleton is some 15 deep

struct Work {
	std::uint32_t updated = 0;  // children updated: the passes the original runs
	std::uint32_t passes = 0;   // passes run here
};

// The port:
//   uint32_t Used(Handle node)            +0xB8, the original loop's end, read again for every child
//   uint32_t Slots(Handle node)           +0xB6, the slots there are
//   Handle   Child(Handle node, i)        a slot, 0 for an empty one
//   Handle   Parent(Handle)               +0x1C
//   bool     PlainNode(Handle)            a node whose bound the flat run rebuilds (Kind::Node)
//   void     UpdateDownward(Handle, float time, bool controllers)   virtual +0x60
//   void     UpdateUpward(Handle node)    virtual +0x94
template <class Port>
bool RunRebuilds(Port& port, Handle node, Handle runRoot) {
	if (runRoot == 0) {
		return false;
	}
	for (std::uint32_t level = 0; node != 0 && level < kMostLevels; ++level) {
		if (!port.PlainNode(node)) {
			return false;
		}
		if (node == runRoot) {
			return true;
		}
		node = port.Parent(node);
	}
	return false;
}

// 0x0047CA90 with the passes gathered. runRoot: the root of the skeleton run this is called from, 0 for none.
template <class Port>
Work UpdateButSkip(Port& port, Handle node, Handle skip, float time, bool controllers, Handle runRoot) {
	Work work;
	bool owed = false;
	for (std::uint32_t i = 0; i < port.Used(node); ++i) {
		const Handle child = i < port.Slots(node) ? port.Child(node, i) : 0;
		if (child == 0 || child == skip) {
			continue;
		}
		port.UpdateDownward(child, time, controllers);
		++work.updated;
		const Handle parent = port.Parent(child);
		if (parent == node) {
			owed = true;
		} else if (parent != 0) {
			port.UpdateUpward(parent);
			++work.passes;
		}
	}
	if (owed && !RunRebuilds(port, node, runRoot)) {
		port.UpdateUpward(node);
		++work.passes;
	}
	return work;
}

}  // namespace obng::engine::scene::head_turn
