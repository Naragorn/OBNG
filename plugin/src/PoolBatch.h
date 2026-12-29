#pragma once
#include "ShadowTimeInfo.h"

namespace obng::plugin {
void InstallPoolBatch(const char* iniPath, LogFn log, bool original);
void LogPoolBatchSummary();
}  // namespace obng::plugin
