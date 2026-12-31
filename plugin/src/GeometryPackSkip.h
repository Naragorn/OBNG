#pragma once

// [Route] GeometryPackSkip: NiDX9Renderer::PackGeometryBuffer 0x00767B40 left out for a volatile geometry without a
// skin whose sources are those of its last pack (src/engine/render/GeometryPackLogic.h) - the parts of a face, for one,
// which the engine packs at every draw. Such a geometry gets buffers of its own first: its record is moved from the
// dynamic group, whose ring every volatile geometry overwrites, to the unshared one, as [Route] VolatilePack does for
// the skinned heads, once enough packs in a row would have been left out, and back when it changes too often
// (VolatilePackCredit.h). 0 off, 1 the route, 2 the check: the engine packs, and two packs with the same sources in a row
// are compared byte for byte where the declaration writes (needs VolatilePack, whose hook sees the packed bytes).
// One entry detour.

#include "ShadowTimeInfo.h"
#include "Types.h"

namespace obng::plugin {

void InstallGeometryPackSkip(const char* iniPath, LogFn log);
void LogGeometryPackSkipSummary();

}  // namespace obng::plugin
