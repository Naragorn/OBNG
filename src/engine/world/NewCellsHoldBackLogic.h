#pragma once
// [Route] NewCellsHoldBack: the cells a grid's move attaches are drawn for the first time in the frames after it, not
// in its own (the plugin's NewCellsHoldBack.cpp).
//
// Measured 2027-01-01 ([Timed], the flight over Open Bravil, Steam Deck, run mt2): the long frames are the move's
// own - TES::GridArrayLoad 12 to 21 ms - and then, in the same step, the first draw of the five to nine new cells,
// RenderFrame 11 to 23 ms where the frames beside them need 5 to 8: their buffers are packed, their textures handed to
// the device, their lights and passes set up. Two heavy halves in one frame; the frame after it is light.
//
// How (read 2027-01-01, objdump; names from tes4decomp): a cell's root is a plain NiNode (TESObjectCELL::Load3D
// 0x004D58B0) whose children hold the cell's references; the land is not below it but below the grid's land root. The
// cull walk reaches it by NiCullingProcess::Process, which calls the node's OnVisible (vtable +0x7C). While a root is held
// back its vtable is a copy of NiNode's with an OnVisible that does nothing: no pass draws what is below it, and
// nothing else changes - its bounds, its flags (the lights' walks skip a node with the app-culled flag, so that flag is
// left alone), its collision, its children. At the next step's start the next cells' roots get NiNode's own back. The
// distant models of the same ground stay until then: [Route] FarGridDefer waits for the last cell.
//
// Class B: the same draws, one to three frames later; the cells are one to two cells from the player's.
// 64-bit clean: nodes are handles.
#include <cstddef>
#include <cstdint>

namespace obng::engine::world::new_cells_hold_back {

// What OBNG runs with when OBNG.ini has no key.
constexpr int Shipped() {
	return 0;
}

using Handle = std::uint32_t;

// A straight move brings a side of the grid, one over a corner two sides less the corner: 5 and 9 of 5 x 5, 7 and 13 of 7 x 7.
// More than this is no move but a new grid round the player (a jump without a loading screen): nothing is held back.
constexpr std::size_t kMost = 16;

class Held {
public:
	// A load began: what it attaches is counted anew.
	constexpr void Begin() { attached_ = 0; }
	// False when there is no room: the cell is drawn at once, and so will be the others (TooMany).
	constexpr bool Keep(Handle root) {
		++attached_;
		if (count_ == kMost || attached_ > kMost) {
			return false;
		}
		for (std::size_t i = 0; i < count_; ++i) {
			if (row_[i] == root) {
				return false;
			}
		}
		row_[count_++] = root;
		return true;
	}
	constexpr bool TooMany() const { return attached_ > kMost; }
	// The next one to be drawn, the first kept first; 0 when there is none.
	constexpr Handle Next() {
		if (count_ == 0) {
			return 0;
		}
		const Handle root = row_[0];
		for (std::size_t i = 1; i < count_; ++i) {
			row_[i - 1] = row_[i];
		}
		--count_;
		return root;
	}
	constexpr std::size_t Size() const { return count_; }

private:
	Handle row_[kMost] = {};
	std::size_t count_ = 0;
	std::size_t attached_ = 0;
};

struct Counts {
	unsigned long long loads = 0, held = 0, drawnAtOnce = 0, otherClass = 0, whole = 0;
	std::size_t most = 0;
};

}  // namespace obng::engine::world::new_cells_hold_back
