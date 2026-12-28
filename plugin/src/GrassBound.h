#pragma once

#include "ShadowTimeInfo.h"

namespace obng::plugin {
void InstallGrassBound(const char* iniPath, LogFn log);
void LogGrassBoundSummary();
}  // namespace obng::plugin
