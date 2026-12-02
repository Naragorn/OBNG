#pragma once
// [Route] AlphaGeometryIndex=1|2 (AlphaGeometryIndexLogic.h): BSShaderAccumulator::RenderAlphaGeometry 0x007ACF40
// rebuilt with an index of the particle pass list instead of a walk of it for every sorted blended geometry. 1 verify
// (both searches, the walk's pass drawn, a different answer counted), 2 indexed. [Route] AlphaGeometryIndexAlternate=1
// runs the original in every second summary window, =2 in every second frame, for the timing. Off by default.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallAlphaGeometryIndex(const char* iniPath, LogFn log);
void LogAlphaGeometryIndexSummary();

}  // namespace obng::plugin
