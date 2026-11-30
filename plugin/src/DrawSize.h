#pragma once
// [Probe] DrawSizeCensus=1: the eye pass's draws by their bound's radius on
// screen, a line a summary. [Route] OcclusionCullSmall=<pixels> (0 off): a
// draw the culler would draw whose radius on screen is under the limit is
// left out - not a skinned one, not the far LOD; OcclusionCullSmallAlternate=1
// takes the summary's windows in turn without and with it. DrawSizeLogic.h
// has the reasoning; both need [Route] OcclusionCull, which asks.

#include "OcclusionProbeLogic.h"
#include "ShadowTimeInfo.h"
#include "Types.h"

namespace obng::plugin {

void InstallDrawSize(const char* iniPath, LogFn log);
void LogDrawSizeSummary();

// The culler's call for a draw asked about for the first time in this frame
// (render thread): true when the rule leaves it out. `frame` is the eye
// pass's number, `eyeWidth` the eye's port width.
bool DrawSizeSmall(const occlusion::Bound& bound, UInt32 frame, UInt32 eyeWidth, bool skinned, bool lod, bool drawn);

}  // namespace obng::plugin
