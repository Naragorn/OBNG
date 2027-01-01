#pragma once

// [Route] CellAttachOnce=1 (src/engine/world/CellAttachOnceLogic.h): when the grid moves, TES::GridArrayLoad
// 0x00444340 works out each new cell's nodes several times over - its properties twice, the land's once a cell, every
// reference's place a second time. The route keeps the last of each. One entry detour (not with a [Timed] line on
// 0x00444340) and seven calls; only in play. 2 makes the references' updates all the same and counts the nodes they
// changed. 0 = the game's own way.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallCellAttachOnce(const char* iniPath, LogFn log);
void LogCellAttachOnceSummary();

}  // namespace obng::plugin
