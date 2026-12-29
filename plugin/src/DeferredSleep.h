#pragma once
// [Route] DeferredSleep=0|1|2|3 (DeferredSleepLogic.h has the reading and the
// rules): the sleep the update step makes for the path builder's thread -
// the game's own (0), the game's, counted and timed (1), none (2), or the
// summary windows in turn as 1 and 2 (3). One entry detour on 0x00498F00.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallDeferredSleep(const char* iniPath, LogFn log);
void LogDeferredSleepSummary();
bool ClearsDeferredSleep();

}  // namespace obng::plugin
