#pragma once

// [Route] ShadowListByDistance=1 (src/engine/render/ShadowListByDistanceLogic.h): the call of
// ProcessLists::InsertActorCloseToPlayer 0x00674820 at 0x0067812C puts an actor into the shadows' list at its place by
// distance. The game puts it first, and the actor beside the player loses its shadow until the next sort. 2 counts only.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallShadowListByDistance(const char* iniPath, LogFn log);
void LogShadowListByDistanceSummary();

}  // namespace obng::plugin
