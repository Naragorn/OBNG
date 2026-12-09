#pragma once
// [Route] TreeLodKeyIndex (src/engine/render/TreeLodKeyIndexLogic.h has the reading and the measurement): 2 - a
// cell that leaves the far grid without distant trees is not searched for in every tree kind's list; 1 - the
// check (the game's function always runs, the set's answer is compared with a walk of the lists); 0 - off. Two
// entry detours (0x007B3A40 - not with a [Timed] line on it -, 0x007B4010).

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallTreeLodKeyIndex(const char* iniPath, LogFn log);
void LogTreeLodKeyIndexSummary();

}  // namespace obng::plugin
