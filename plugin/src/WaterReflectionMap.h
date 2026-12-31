#pragma once

#include "ShadowTimeInfo.h"

namespace obng::plugin {

// [Fix] WaterReflectionMapSize (WaterReflectionMapLogic.h). Written before the
// first update step, when every plugin has loaded: OBVR loads after OBNG and
// leaves a size that is not the game's alone, so writing at the load would take
// its own setting away. The game makes the texture later, in its first world.
void InstallWaterReflectionMap(const char* iniPath, LogFn log);

}  // namespace obng::plugin
