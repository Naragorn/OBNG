#pragma once
// [Route] WanderSearch=0|1|2|3 (WanderSearchLogic.h has the reading and the
// rules): the wander's search for furniture at 0x0063910A - the game's own
// (0), counted and timed (1), none after the frame's wander decision is taken
// (2), or the summary's windows in turn as 1 and 2 (3). One call site.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallWanderSearch(const char* iniPath, LogFn log);
void LogWanderSearchSummary();

}  // namespace obng::plugin
