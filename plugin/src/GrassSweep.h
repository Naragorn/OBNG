#pragma once

#include "ShadowTimeInfo.h"
#include "Types.h"

namespace obng::plugin {
bool InstallGrassSweep(const char* iniPath, LogFn log, UInt32 mode);
bool BeginGrassSweep();
void EndGrassSweep();
void LogGrassSweepSummary();
}  // namespace obng::plugin
