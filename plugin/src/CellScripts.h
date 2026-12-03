#pragma once
// [Route] CellScripts=1|2 (src/engine/world/CellScriptsLogic.h): the cells' script pass of every frame without the
// visits that do nothing - a reference of the plain class with no inventory and no script, and an inventory with
// no scripted item (its writes of the temporary reference made once for a run of such calls;
// [Route] CellScriptsInventory=0 leaves that part out). 1 verifies: the original's sequence runs and every
// prediction is checked against what it did. Class A. Off by default.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallCellScripts(const char* iniPath, LogFn log);
void LogCellScriptsSummary();

}  // namespace obng::plugin
