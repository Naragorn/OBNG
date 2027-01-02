#pragma once
// [Route] GridLoadSpread=n: a move of the grid attaches n of its new cells in its own frame and the others, n at a time,
// at the next update steps' starts - the decisions over plain values (the plugin's GridLoadSpread.cpp calls).
//
// Measured 2027-01-02 ([Timed], the flight over Open Bravil, Steam Deck, runs qt1 and ht1): the last stutters with the
// other routes on are the moves over a corner. Nine new cells come in one step, 31 to 36 ms, where a straight move's
// five take 20 to 27: a new cell costs 1.3 to 1.5 ms (attached to the world, its models, its properties).
//
// Read 2027-01-02 in Oblivion.exe 1.2.416 (objdump; names from tes4decomp):
// - TES::GridArrayLoad 0x00444340 walks the 25 places twice. The first walk calls TES::LoadGridCell 0x004441A0 for each
//   (the call at 0x004443EC: ecx the TES; grid x, grid y, cell x, cell y; RET 10h), which puts the cell into the grid
//   (GridCellArray::Set 0x00482170) and its root into the world, state 5; a cell in state 6 is only touched. The second
//   walk attaches the models of the cells in state 5 (`cmp byte [esi+26h],5` at 0x0044462E) and passes the rest over.
//   Called again it does what is still to do and nothing else: the game's own jump and reload use it alone.
// - A cell that is in the grid but not attached, state 3, is a state the game has itself (TES::CullGridCells
//   0x00441D50 detaches all cells and keeps them in the grid). Every reader of the grid asks for the state
//   or works on the land, which a loaded cell has; an empty place, which two readers do not ask for (UpdateCellLOD
//   0x0043FCD0, CreateFurnitureList), never stands: the route puts the cell into its place at once.
// - In the update step the people's processes and the path's expansion into new cells (PathHigh::CheckForCellExpansion
//   0x00686060) run before the grid's move. Attached at the next step's start, the cells are there when they run.
// - The loader must stand while cells are attached (the move holds TES's IO pause over its load). The rest asks for
//   the pause itself: at once when no task runs, and after kMostWaits steps in any case, as the game would.
//
// Only for a move whose new cells are all in the cell buffer and loaded (state 3); anything else is the game's own, and
// so is a grid that is new as a whole. A rest whose grid has moved on, or whose world was left, is dropped: that move's
// own load attached what was missing. Behind the rest the water follows as behind the move (MoveWater,
// CheckForExteriorWater, RefreshExteriorWaterHeights); the water's depth map looks at the inner cells alone and the
// distant water at the player's cell (read), which a move's new cells never are.
// Measured 2027-01-02: with all six of a corner's other cells in the next frame that frame was the longest of the flight
// (27 to 33 ms, the rest alone 10.5 to 11.1); so a rest leaves a rest again.
// The distant land: its shader leaves out one rectangle, the loaded area, which the player's update sets from the grid's
// centre every step (TESTerrainLODManager::UpdateLODTerrainManager 0x004EA160, the call of BSShaderManager::SetLoadedRange
// 0x007B4520 at 0x004EA256). With cells still missing that is a hole: seen 2027-01-02 in a film of the flight (run fon,
// the far bank gone for two pictures, in run foff, without the route, never). So while a rest waits the rectangle is what
// the grid covered before the move and covers now (Common): there is land for sure; round it the distant land stays.
// Class B: the same calls for the same cells, some of them one or two frames later, two cells from the player.
// 64-bit clean: cells and worlds are handles.
#include <cstdint>

namespace obng::engine::world::grid_load_spread {

constexpr int Shipped() { return 0; }

constexpr std::uint32_t kMostFirst = 8;     // a corner has nine: with nine in the first frame there is no rest
constexpr std::uint32_t kMostMissing = 16;  // a move's most (13 of 7 x 7); more is a new grid
constexpr std::uint32_t kMostWaits = 6;     // steps a rest waits for a loader in a task

constexpr std::uint32_t FirstOf(int value) {
	return value <= 0 ? 0u : static_cast<std::uint32_t>(value) > kMostFirst ? kMostFirst : static_cast<std::uint32_t>(value);
}

constexpr std::uint8_t kStateLoaded = 3, kStateAttached = 6;

// A place of the grid when the load begins: whether the cell for it is attached there, else whether it waits ready.
struct Place {
	bool attached = false;
	bool ready = false;  // an exterior cell in the buffer, state 3
};

struct Plan {
	std::uint32_t missing = 0;
	bool allReady = true;

	constexpr void See(Place place) {
		if (!place.attached) {
			++missing;
			allReady = allReady && place.ready;
		}
	}
	// How many new cells are left for the next step.
	constexpr std::uint32_t Left(std::uint32_t first) const {
		return first != 0 && allReady && missing > first && missing <= kMostMissing ? missing - first : 0;
	}
};

struct Where {
	std::int32_t x = 0, y = 0;
	std::uint32_t world = 0;
	bool interior = false;
};

// A loaded area as the game has it (tagRECT): y grows upwards, so top is above bottom.
struct Area {
	std::int32_t left = 0, top = 0, right = 0, bottom = 0;
	constexpr bool operator==(const Area&) const = default;
	constexpr bool Empty() const { return left >= right || bottom >= top; }
};

// What the distant land leaves out while cells are missing: the part both areas have; without one the area now.
constexpr Area Common(const Area& before, const Area& now) {
	const Area both{before.left > now.left ? before.left : now.left, before.top < now.top ? before.top : now.top,
	                before.right < now.right ? before.right : now.right, before.bottom > now.bottom ? before.bottom : now.bottom};
	return before.Empty() || both.Empty() ? now : both;
}

constexpr bool SameGrid(const Where& a, const Where& b) {
	return a.x == b.x && a.y == b.y && a.world != 0 && a.world == b.world && !a.interior && !b.interior;
}

enum class Next : std::uint8_t { Nothing, Wait, Load, Drop };

// At a step's start, `steps` the steps the rest has waited already.
constexpr Next Decide(bool pending, const Where& kept, const Where& now, bool loaderBusy, std::uint32_t steps) {
	if (!pending) {
		return Next::Nothing;
	}
	if (!SameGrid(kept, now)) {
		return Next::Drop;
	}
	return loaderBusy && steps < kMostWaits ? Next::Wait : Next::Load;
}

struct Counts {
	unsigned long long loads = 0, spread = 0, cellsLater = 0, notReady = 0, rests = 0, dropped = 0, narrowed = 0, waits = 0;
	double restMs = 0.0, longestMs = 0.0;
};

}  // namespace obng::engine::world::grid_load_spread
