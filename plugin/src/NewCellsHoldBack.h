#pragma once

// [Route] NewCellsHoldBack=n (src/engine/world/NewCellsHoldBackLogic.h): the cells a grid's move attaches are drawn from
// the next frame on, n of them a frame, instead of all in the move's own frame. 0 = the game's own way. Needs
// [Route] CellAttachOnce, which stands at the load's calls and names the new cells.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

// Before InstallFarGridDefer: its step hook runs behind this one's.
void InstallNewCellsHoldBack(const char* iniPath, LogFn log);
void LogNewCellsHoldBackSummary();

// From CellAttachOnce, on the main thread in play: a load of the grid begins, each newly attached cell's root when
// its references and properties are done, the load's end. `goesOn`: the rest of the move before (GridLoadSpread), whose
// cells join the row.
void NewCellsLoadBegins(bool goesOn);
void NewCellAttached(void* root);
void NewCellsLoadEnds();

// Whether cells wait for their first draw (FarGridDefer keeps the distant models as long).
bool NewCellsHeldBack();

}  // namespace obng::plugin
