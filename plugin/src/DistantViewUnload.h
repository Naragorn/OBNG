#pragma once

// [Route] DistantViewUnload=1: while the player is in an interior the game on the PC keeps the whole distant view of
// the worldspace left behind - every slot of the distant grid with its node, and the distant shader's placed copies
// (measured 2026-12-18 with [Probe] DistantLod: 2817 of 3025 slots still carry a node inside a house). The Xbox build
// drops it there (GridDistantArray::UnloadAll, empty on the PC, 0x0060D0A0). With 1 OBNG does the same on the first
// update step inside: DistantLODShaderProperty::RemoveAllDistantLOD 0x007B3DB0, then GridArray::DetachAll 0x00481E20
// on the distant grid. The game builds the distant view again by itself at the next exterior load
// (GridDistantArray::UpdateDistant3DForWorld 0x00483D60 queues every slot without a node). 0 = the game's own way.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallDistantViewUnload(const char* iniPath, LogFn log);

}  // namespace obng::plugin
