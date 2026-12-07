#pragma once

// [Route] CellEvictSplit (plugin/src/CellEvictSplitLogic.h): the cell buffer's eviction split over frames, the port of
// OblivionPerfFix's CellEvictSplit. Built: the observe mode (1) - the eviction's unload 0x00447BA0 timed by part and by
// actor, the split planned, and who looks a split cell's place up within its frames. The split (2) is not built; 2
// observes and says so. Patches when on: the eviction's call at 0x0043FF68, three calls inside the unload (0x00447BC1,
// 0x00447BCC, 0x00447BE4) and the entry of the cell lookup 0x004EFE80 (not with a [Timed] line on it), and a step hook.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallCellEvictSplit(const char* iniPath, LogFn log);
void LogCellEvictSplitSummary();

}  // namespace obng::plugin
