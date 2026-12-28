#pragma once

// Class A. [Route] DecalTriangle 0 off, 1 compare and return the
// original decision, 2 use the rebuild. Alternate is for timing.
#include "ShadowTimeInfo.h"

namespace obng::plugin {
void InstallDecalTriangle(const char* iniPath, LogFn log);
void LogDecalTriangleSummary();
}  // namespace obng::plugin
