#pragma once
// [Fix] InventoryScriptWalk=0|1|2 (InventoryScriptWalkLogic.h has the fault, the reading and the rules): the item
// script call inside InventoryChanges::RunScripts (0x0048E89B) goes through a stub that runs the script as before
// and then checks the pointers the walk kept. One call site, no entry.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallInventoryScriptWalk(const char* iniPath, LogFn log);
void LogInventoryScriptWalkSummary();

}  // namespace obng::plugin
