#pragma once

#include "ShadowTimeInfo.h"

namespace obng::plugin {
// [Probe] PathQueue=1. Enable periodic summaries for the observation windows.
void InstallPathQueueProbe(const char* iniPath, LogFn log);
void LogPathQueueSummary();
}  // namespace obng::plugin
