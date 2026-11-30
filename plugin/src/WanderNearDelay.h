#pragma once

#include "ShadowTimeInfo.h"
#include "Types.h"

namespace obng::plugin {

// [Route] WanderNearDelay (WanderNearDelayLogic.h): two jumps in the wander rewritten at install; nothing per frame.
void InstallWanderNearDelay(const char* iniPath, LogFn log);

}  // namespace obng::plugin
