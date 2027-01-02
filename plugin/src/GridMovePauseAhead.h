#pragma once
// [Route] GridMovePauseAhead=2 (src/engine/loading/GridMovePauseLogic.h has the reading and the measurement): the
// loader's pause for the grid's move is made by a helper thread while the game runs on; the move runs when the
// pause stands. Two entry detours (TES::UpdateCurrentGridCell 0x00444FB0 - not with a [Timed] line on it -, and
// BSTaskManager::Pause 0x004322B0 - then [Probe] LoaderWaits has no pause line), one thread. 0 = the game's own way.
// [Route] GridMoveWaitCells=1, with it: a move whose cells are still being loaded in the background waits for them.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallGridMovePauseAhead(const char* iniPath, LogFn log);
void LogGridMovePauseAheadSummary();

// Whether the grid's move is this frame's or a few frames away (the last update's position; false while the route is off).
bool GridMoveIsNear();

// Whether a thread of the IO manager is in a task now: a pause would wait for it. Works without the route.
bool LoaderIsBusy();

}  // namespace obng::plugin
