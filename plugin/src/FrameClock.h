#pragma once

#include "ShadowTimeInfo.h"

namespace obng::plugin {

// [Display] PreciseFrameClock (FrameClockLogic.h), on without a line in the
// INI, and [Probe] FrameClockTrace, which also measures with the fix off.
void InstallFrameClock(const char* iniPath, LogFn log);

}  // namespace obng::plugin
