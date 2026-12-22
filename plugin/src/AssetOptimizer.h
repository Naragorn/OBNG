#pragma once

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallAssetOptimizer(const char* iniPath, LogFn log);
void StartAssetOptimizer();
void LogAssetOptimizerSummary();

}  // namespace obng::plugin
