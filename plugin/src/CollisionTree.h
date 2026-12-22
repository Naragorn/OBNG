#pragma once

#include "ShadowTimeInfo.h"

namespace obng::plugin {
// Has the engine build the search tree of a collision mesh that came with an empty one.
// `pretend`: treat every tree as empty, for a test run.
bool InstallCollisionTree(LogFn log, bool pretend);
// How many came out empty on this thread so far. Nothing would collide with such a model.
unsigned CollisionTreesFailed();
void LogCollisionTree(LogFn log);
}  // namespace obng::plugin
