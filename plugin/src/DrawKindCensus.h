#pragma once
// [Probe] DrawKindCensus=1 (DrawKindCensusLogic.h): an eye pass's draws by kind, one pass in 30, a line a summary.
// The eye pass's begin and end come from the culler's depth trace calls (OcclusionCullDepthTrace.cpp), the draws from
// OBNG's draw routes (RouteStereoDraw.cpp); needs [Route] OcclusionCull and StereoDraw.

#include "ShadowTimeInfo.h"
#include "Types.h"

namespace obng::plugin {

void InstallDrawKindCensus(const char* iniPath, LogFn log);
void LogDrawKindCensusSummary();

// The render thread's calls.
void DrawKindCensusPassBegin(UInt32 frame);
void DrawKindCensusPassEnd();
// `world` is the draw's NiTransform (translation at +0x24), 0 for a skinned draw.
void DrawKindCensusNote(UInt32 geometry, UInt32 data, UInt32 world, bool skinned);

}  // namespace obng::plugin
