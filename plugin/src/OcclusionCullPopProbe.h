#pragma once

// The pop-in probe, the part that reads the game ([Route]
// OcclusionCullPopProbe; OcclusionCullPopProbeLogic.h has the decisions and
// says what it tells apart). Render thread, called by OcclusionCull.cpp; off
// (nothing done) unless the key is above 0.

#include "OcclusionCullLogic.h"
#include "OcclusionProbeLogic.h"
#include "ShadowTimeInfo.h"
#include "Types.h"

namespace obng::plugin {

// At an eye pass's begin, after the results were read: the player's cell,
// the window opened (the far LOD's pieces of the pass before taken from the
// table) or closed (its line written).
void OcclusionCullPopProbePass(UInt32 frame, const occlusion_cull::Table& table);

// A geometry's first decision of its pass, the final one. `tooSmall`: the size
// rule turned it into a skip ([Route] OcclusionCullSmall).
void OcclusionCullPopProbeAsked(UInt32 geometry, const occlusion_cull::Decided& decided, occlusion_cull::Decision final, bool tooSmall,
                                const occlusion::Bound& bound, const occlusion_cull::Camera& camera);

// A test's result read back.
void OcclusionCullPopProbeTested(const occlusion_cull::Test& test, std::uint32_t pixels);

// `lines`: the blips named in the log, a session; 0 the probe off.
void OcclusionCullPopProbeInit(LogFn log, UInt32 lines);

}  // namespace obng::plugin
