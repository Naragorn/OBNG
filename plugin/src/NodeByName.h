#pragma once

#include "ShadowTimeInfo.h"

namespace obng::plugin {

// [Route] NodeByName (src/engine/scene/NodeByNameLogic.h): 1 = OBNG's walk, 2 = the game's own with OBNG's beside it,
// the answers compared.
void InstallNodeByName(const char* iniPath, LogFn log);
void LogNodeByNameSummary();

}  // namespace obng::plugin
