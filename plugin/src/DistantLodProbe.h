#pragma once

// [Probe] DistantLod=1: logs, whenever it changes (looked at once a second on the main thread), what the game holds of
// the distant view: whether the player is inside, how many slots of the distant grid (TES +0x04, GridDistantArray)
// carry a node, how many are marked attached and how many objects hang under those nodes, and how many entries the two caches of the distant shader hold
// (0x00B2C33C placed copies, 0x00B2C34C loaded shapes). For the question whether the distant view stays in memory
// while the player is in a building. No patch; one step hook.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallDistantLodProbe(const char* iniPath, LogFn log);

}  // namespace obng::plugin
