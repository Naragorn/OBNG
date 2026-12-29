#pragma once

// [Route] PoolOrder 0 original, 1 compare original output, 2 use the
// ordered index. PoolOrderTiming=1 pays for event timing in modes 0 and 2.
#include "ShadowTimeInfo.h"

namespace obng::plugin {
void InstallPoolOrder(const char* iniPath, LogFn log);
void LogPoolOrderSummary();
bool TimingPoolOrder();
}  // namespace obng::plugin
