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

// Whether this pass is one of the first `trace` passes after a change
// ([Route] OcclusionCullPopProbeTrace): the culler traces it as it traces
// [Route] OcclusionCullTrace's passes (camera, surfaces, control rectangles,
// the first tests by name).
bool OcclusionCullPopProbeTraceDue(UInt32 frame);

// The occluder log ([Route] OcclusionCullPopProbeOccluders,
// OcclusionCullOccluderLogLogic.h): whether this pass's draws are kept, and a
// draw the culler let through with its rectangles (made by the caller when
// the quick decision made none) and whether the pass's tests were out.
bool OcclusionCullPopProbeLogsDraws();
// `made` and `portArea` (the left eye's): for the depth trace's targets
// ([Probe] OcclusionCullDepthTraceTargets) - far, small objects made in a
// change's pass, handed over as the culler decides their draws.
void OcclusionCullPopProbeDrawn(UInt32 geometry, const occlusion_cull::EyeRects& rects, bool afterTests, bool made, float portArea);

// `lines`: the blips named in the log, a session; 0 the probe off. `trace`:
// the passes after each change traced in full. `occluders`: the occluder log.
void OcclusionCullPopProbeInit(LogFn log, UInt32 lines, UInt32 trace, bool occluders);

}  // namespace obng::plugin
