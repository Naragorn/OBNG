#pragma once
// [Route] AttachBoundBatch: while a cell brings its references' 3D up to date, the parents' world bounds are
// worked out once at the end instead of once a reference.
//
// Read 2026-12-10 (tes4decomp TESObjectCELL.cpp:3830, NiAVObject.cpp:531, NiNode.cpp:448; the entries by objdump):
// TESObjectCELL::AttachModels has TESObjectCELL::UpdateReferences3DandProcess 0x004CB790 update every reference's
// node; each NiAVObject::Update ends in its parent's NiNode::UpdateUpwardPass 0x00709EC0, which merges the bounds
// of all the parent's children and goes on to the parent's parent. With n references under one cell node that is
// n merges of n bounds. Measured 2026-12-09: these merges were half of the samples under TES::GridArrayLoad in the
// frames that missed their beat.
//
// A node's bound is the merge of its children's, whatever was merged before: the pass at the end gives the same
// bounds as the last of the passes left out. Class B - nothing may read a parent's bound in between, which holds
// for the cell's update as read, and is why the route is only for that call. 64-bit clean: handles.
#include <cstddef>
#include <cstdint>

namespace obng::engine::scene::bound_batch {

using Handle = std::uint32_t;

// The nodes whose upward pass was left out, each once, in the order first met.
class Pending {
public:
	static constexpr std::size_t kMost = 64;

	// True: kept (or kept already) - the pass is left out. False: no room - run the pass now.
	constexpr bool Keep(Handle node, bool* isNew) {
		*isNew = false;
		for (std::size_t i = 0; i < count_; ++i) {
			if (nodes_[i] == node) {
				return true;
			}
		}
		if (count_ == kMost) {
			return false;
		}
		nodes_[count_++] = node;
		*isNew = true;
		return true;
	}
	constexpr std::size_t Size() const { return count_; }
	constexpr Handle At(std::size_t i) const { return nodes_[i]; }
	constexpr void Clear() { count_ = 0; }

private:
	Handle nodes_[kMost] = {};
	std::size_t count_ = 0;
};

}  // namespace obng::engine::scene::bound_batch
