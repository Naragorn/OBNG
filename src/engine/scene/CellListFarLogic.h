#pragma once
// How often a cell's reference list is walked, by the cell's distance from the player ([Route] CellListFarEvery in the plugin's
// CellListFar.cpp; the lists: CellAnimListLogic.h).
//
// The walks of [Route] CellAnimList and CellScriptList only look for references that have started to need something; what is known
// to need it is served from the lists in every frame. In a cell that does not touch the player's - more than 4,096 units away - a
// start may be noticed later: the cell is walked in one frame of `farEvery`. At the default grid 16 of 25 cells are far.
//
// 64-bit clean: plain integers.
#include <cstdint>

namespace obng::engine::scene::cell_list_far {

struct Coordinates {
	std::int32_t x = 0, y = 0;
	bool known = false;  // an exterior cell with its place in the world
};

constexpr bool Far(Coordinates cell, Coordinates player) {
	const std::int64_t dx = static_cast<std::int64_t>(cell.x) - player.x, dy = static_cast<std::int64_t>(cell.y) - player.y;
	return cell.known && player.known && (dx > 1 || dx < -1 || dy > 1 || dy < -1);
}

// `every`: the near cells' number, kept when the far one is not larger or the route is off (every 1: the game's own loop).
constexpr std::uint32_t EveryFor(Coordinates cell, Coordinates player, std::uint32_t every, std::uint32_t farEvery) {
	return every > 1 && farEvery > every && Far(cell, player) ? farEvery : every;
}

}  // namespace obng::engine::scene::cell_list_far
