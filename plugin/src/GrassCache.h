#pragma once

#include "ShadowTimeInfo.h"

namespace obng::plugin {
void InstallGrassCache(const char* iniPath, LogFn log);
void LogGrassCacheSummary();
}
