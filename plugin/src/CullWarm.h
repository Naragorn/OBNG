#pragma once
// [Route] CullWarm=1|2 (CullWarmLogic.h): geometry the eye pass's cull walk rejects by the frustum is drawn ahead of
// time while it has no renderer buffer yet, a few a frame - the first draw's work off the frame the head turns in.
// 1 verifies the route's frustum test against the walk and warms nothing, 2 is on. [Route] CullWarmAFrame (8),
// CullWarmDistance (10000), CullWarmObjects (4000), CullWarmCleanFrames (240). Class B. Off by default. Needs
// [Route] OcclusionCull with its node cull (the walk's visit is that route's hook).

#include "ShadowTimeInfo.h"
#include "Types.h"

namespace obng::plugin {

using CullVisitOriginal = void(__fastcall*)(void* self, void* edx, UInt32 object);

void InstallCullWarm(const char* iniPath, LogFn log);
void LogCullWarmSummary();

// The cull walk's visit of one object (NiCullingProcess::Process 0x0070DFB0), from the occlusion culler's hook:
// calls `original` and, in the eye pass's walk, looks below what the frustum rejected.
void CullWarmVisit(void* culler, UInt32 object, bool eyeWalk, CullVisitOriginal original);

// The geometry was handed to the culling process by the route this frame: it lies outside the frustum and is to be
// drawn all the same (the occlusion culler asks).
bool CullWarmDraws(UInt32 geometry);

}  // namespace obng::plugin
