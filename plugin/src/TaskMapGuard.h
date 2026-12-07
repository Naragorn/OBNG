#pragma once
// [Fix] TaskMapGuard=0|1|2 (TaskMapGuardLogic.h has the race, the fix and the modes): the lock-free task maps release
// a node's task while another thread may be copying it. 1 counts the removals, retirements and replaces that run with
// another thread's hazard cell on the node, the game's order kept; 2 lets the task wait for the cells. Both map
// families (the IO task queue, 64-bit keys; the 32-bit-key maps) patched each as a whole: DeleteNode's entry, its two
// inlined copies sent to it, RemoveAt's release and SetAt's replace.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallTaskMapGuard(const char* iniPath, LogFn log);
void LogTaskMapGuardSummary();

}  // namespace obng::plugin
