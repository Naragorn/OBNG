#pragma once
// [Route] LightAttachSpread: the lights of a newly attached exterior cell are added to the scene a few frames after
// the grid's move instead of in its frame (the plugin's LightAttachSpread.cpp).
//
// Read 2026-12-09 (Oblivion.exe 1.2.416, objdump; tes4decomp TESObjectCELL.cpp:3549 and :4232): TESObjectCELL::
// AttachToWorld 0x004D63A0 sets the cell's state to 5, hangs its node under the grid's root and calls
// TESObjectCELL::AttachLights 0x004CB670 (__thiscall(cell, bool attach), RET 4) at 0x004D641F - under the cell
// lock, for every reference of the cell's list TESObjectREFR::AddLight 0x004D80C0, which hands the reference's
// light (if it has one) to the shadow scene node: ShadowSceneNode::AddLight -> UpdateQueuedLight -> ShadowSceneLight::
// AddObject, a walk over the scene's geometry within the light's radius. TESObjectCELL::Detach 0x004D6450 calls the
// same function with attach 0 at 0x004D6483 (RemoveLight for every reference; a reference with no light in the
// scene is left alone). AddLight is asked again for a reference whenever its model is attached (TES::AttachModel), so
// a light already in the scene is not new to the engine.
// Measured ([Probe] HitchWatch, the flight round the Imperial City, runs obng-profile-ic-flight/20261209-173348 and
// -173739): at the harbour's move (22.1 s, nine cells, Better Cities' waterfront with its lanterns) two to three of
// the update's eight to ten samples stand in ShadowSceneLight::ParseObjectAddRadius / AddTriGeom under AttachLights;
// GridCellArray::AttachToWorld is 3.5 ms there and 1.5 ms at the median crossing ([Timed], run
// obng-profile-ic-flight-quiet/20261209-195545).
//
// What changes (class B: the same call, later): in play, on the main thread, an exterior cell's AttachLights of its
// attach is kept - the cell with its form id and vtable - and run from the second frame after it on, under a
// frame's budget, the oldest cell first, not while a grid's move is near. A cell detached meanwhile is taken out
// first. A kept cell that is no longer the same form, or no longer attaching or attached (state 5 or 6), is dropped.
// With no room the game's own way. The new row of cells is two cells away from the player; its lanterns light up
// some frames after its models show.
// 64-bit clean: cells are handles of the plugin's.
#include <cstddef>
#include <cstdint>

namespace obng::engine::world::light_attach_spread {

constexpr double kBudgetMs = 1.0;         // of a frame for the kept cells' lights; a cell begun is finished
constexpr std::size_t kMostKept = 32;     // a move brings five to nine cells
constexpr std::uint32_t kSettleFrames = 2;  // the move's frame and the one of its first draw stay free
constexpr std::uint32_t kMostFramesWaitingForMove = 45;

constexpr bool StateAttachingOrAttached(std::uint8_t state) {
	return state == 5 || state == 6;
}

struct Kept {
	std::uint32_t cell = 0;
	std::uint32_t formId = 0;
	std::uint32_t vtable = 0;
};

// The kept cells in the order of their attach. The main thread's alone.
class Queue {
public:
	// False when there is no room. A cell kept already keeps its place.
	constexpr bool Keep(const Kept& kept) {
		for (std::size_t i = 0; i < count_; ++i) {
			if (row_[i].cell == kept.cell) {
				row_[i] = kept;
				return true;
			}
		}
		if (count_ == kMostKept) {
			return false;
		}
		row_[count_++] = kept;
		return true;
	}
	// Whether the cell was kept; it is taken out.
	constexpr bool Remove(std::uint32_t cell) {
		for (std::size_t i = 0; i < count_; ++i) {
			if (row_[i].cell == cell) {
				for (std::size_t k = i + 1; k < count_; ++k) {
					row_[k - 1] = row_[k];
				}
				--count_;
				return true;
			}
		}
		return false;
	}
	// The oldest, taken out; false when none waits.
	constexpr bool Next(Kept& out) {
		if (count_ == 0) {
			return false;
		}
		out = row_[0];
		Remove(out.cell);
		return true;
	}
	constexpr std::size_t Waiting() const { return count_; }

private:
	Kept row_[kMostKept] = {};
	std::size_t count_ = 0;
};

// Whether the kept cells' lights may run this frame: `framesSinceKeep` update steps have begun since the last cell
// was kept (0 in the frame of its attach), a grid's move is near or not, and how many frames in a row they have
// stood still for one already.
constexpr bool MayRun(std::uint32_t framesSinceKeep, bool moveNear, std::uint32_t framesStood) {
	return framesSinceKeep >= kSettleFrames && (!moveNear || framesStood >= kMostFramesWaitingForMove);
}

struct Counts {
	std::uint64_t kept = 0, later = 0, detached = 0, gone = 0, noRoom = 0, atOnce = 0, framesStood = 0;
	double longestCellMs = 0.0, longestWaitMs = 0.0;
};

}  // namespace obng::engine::world::light_attach_spread
