#pragma once

// [Route] LightListIndex=1 (src/engine/render/LightGeometryIndexLogic.h): ShadowSceneLight::RemoveTriGeom 0x007D6940
// takes a geometry out of the light's list by NiTPointerList::Remove 0x007D5F80, a walk from the head (its call at
// 0x007D69D8). The route keeps the node AddHead made for each (list, geometry) - the two AddHead calls on that list,
// at 0x007D5935 and 0x007D5F51 - and walks only when it has none and does not name every node the list counts (a leaving
// cell's geometries are asked of every light of the scene, and most never held them). 2 walks as the game does and counts the entries
// that name another node.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallLightListIndex(const char* iniPath, LogFn log);
void LogLightListIndexSummary();

}  // namespace obng::plugin
