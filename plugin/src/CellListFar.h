#pragma once
// [Route] CellListFarEvery=n: the walks of [Route] CellAnimList and CellScriptList go through a cell that does not touch the
// player's in one frame of n instead of 4 (CellListFarLogic.h). 0 = off. Class C: a reference over there that starts to need its
// animation call, or is given its script, is noticed up to n - 1 frames late. CellListFarAlternate=1 switches it by summary window.
#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallCellListFar(const char* iniPath, LogFn log);
void LogCellListFarSummary();

// How often to walk this cell, where the near ones are walked in one frame of `every`.
UInt32 CellListEvery(UInt32 cell, UInt32 every);

}  // namespace obng::plugin
