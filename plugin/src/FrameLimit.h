#pragma once

#include "ShadowTimeInfo.h"

namespace obng::plugin {

// [Display] FrameLimit (FrameLimitLogic.h). Off without a line in the INI. It
// stands aside while a headset is in use, whose runtime paces the frames.
void InstallFrameLimit(const char* iniPath, LogFn log);

}  // namespace obng::plugin
