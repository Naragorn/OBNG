#pragma once

// [Fix] TrackingBones 0 off, 1 guard with counts, 2 guard only.
#include "ShadowTimeInfo.h"

namespace obng::plugin {
void InstallTrackingBones(const char* iniPath, LogFn log);
void LogTrackingBonesSummary();
}  // namespace obng::plugin
