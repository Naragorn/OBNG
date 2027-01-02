#pragma once

// [Route] GridLoadSpread=n (src/engine/world/GridLoadSpreadLogic.h): a move of the grid attaches n of its new cells in
// its own frame, the others n at a time at the next steps' starts. 0 = the game's own way. Needs [Route] CellAttachOnce, which stands
// at the load's entry. One call patched (0x004443EC), one step hook.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

// Behind InstallCellAttachOnce and before InstallNewCellsHoldBack (its step hook runs before that one's).
void InstallGridLoadSpread(const char* iniPath, LogFn log);
void LogGridLoadSpreadSummary();

// From CellAttachOnce, on the main thread in play, round a load of the grid.
void GridLoadSpreadBegins(void* tes);
void GridLoadSpreadEnds(void* tes);

// Whether the running load is a move's rest: its cells join those of the move.
bool GridLoadGoesOn();
// Whether cells of the last move still wait for their attach.
bool GridLoadRestWaits();

}  // namespace obng::plugin
