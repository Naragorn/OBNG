#pragma once

#include "ShadowTimeInfo.h"

namespace obng::plugin {
// [Route] PathPoll=0 unchanged, 1 count opportunities, 2 extra handoff
// after high actors. Requires DeferredSleep=2 already installed.
void InstallPathPoll(const char* iniPath, LogFn log);
void LogPathPollSummary();
}  // namespace obng::plugin
