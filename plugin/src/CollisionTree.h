#pragma once

#include "ShadowTimeInfo.h"

namespace obng::plugin {
// Has the engine build the search tree of a collision mesh that came with an empty one.
bool InstallCollisionTree(LogFn log);
void LogCollisionTree(LogFn log);
}  // namespace obng::plugin
