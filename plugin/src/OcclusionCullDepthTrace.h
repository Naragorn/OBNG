#pragma once

// [Probe] OcclusionCullDepthTrace=N (OcclusionCullDepthTrace.cpp, the
// decisions in OcclusionCullDepthTraceLogic.h): in N eye passes (one in
// OcclusionCullDepthTraceEvery, default 300, none before pass
// OcclusionCullDepthTraceFrom) every draw and clear the device runs inside
// the pass's finish is followed by two control rectangles over the left eye's
// port, at depth 0.99 and 1: how many pixels are still that far, and how many
// no draw has written. The calls that changed a count are logged two eye
// passes later with their caller, the geometry the renderer announced last,
// the surfaces and the states - so the call that writes a false cover is
// named, whoever makes it. Needs [Route] OcclusionCull; the device's Clear
// and four draw entries are hooked in its method table at the first eye pass.
// A diagnostic: thousands of queries a traced pass.

#include "OcclusionCullDepthTraceLogic.h"
#include "ShadowTimeInfo.h"
#include "Types.h"

namespace obng::plugin {

void InstallOcclusionCullDepthTrace(const char* iniPath, LogFn log);

// The culler's calls (render thread). Begin before the eye pass's finish with
// the pass's number and the left eye's port, End after it; Geometry for every
// geometry the renderer is about to draw; Release before the device's Reset.
void OcclusionCullDepthTraceBegin(void* device, UInt32 frame, UInt32 x, UInt32 y, UInt32 width, UInt32 height);
void OcclusionCullDepthTraceEnd();
void OcclusionCullDepthTraceGeometry(UInt32 geometry);
void OcclusionCullDepthTraceRelease();

// [Probe] OcclusionCullDepthTraceTargets (OcclusionCullDepthTraceLogic.h,
// the target pass): the pop probe asks for eye pass `frame` to be traced (its
// targets handed over during it, AddTarget); whether it may ask; a target
// added as the culler decides its draw (false: not tracing, or full); and the
// culler's mark that the pass's tests went out (the calls after it cannot
// hide a target from its test).
void OcclusionCullDepthTraceTargetPass(UInt32 frame);
// The same targets again in a later pass (the probe's blinkers were hidden
// by tests of passes 2 to 26 after the change, 2026-12-05 run 3): their
// rectangles as handed over, counted from the pass's first call; a line only
// for a target the pass covered whole when its tests went out, and one line
// for the pass. Asked for every pass; taken when no traced pass waits.
void OcclusionCullDepthTraceTargetPassAgain(UInt32 frame, const occlusion_cull::depth_trace::Target* targets, UInt32 count);
bool OcclusionCullDepthTraceTargetsWanted();
// [Probe] OcclusionCullDepthTraceTargetName: only objects whose name or
// parent's name holds this are targets ("" any) - the probe's blinkers are
// the same each run of a scenario (the Imperial City's walls from the meadow).
const char* OcclusionCullDepthTraceTargetName();
bool OcclusionCullDepthTraceAddTarget(const occlusion_cull::depth_trace::Target& target);
void OcclusionCullDepthTraceTestsOut();

// The culler's own trace line of the device: the render target, the
// depth-stencil and the viewport bound right now.
void OcclusionCullLogSurfaces(void* device, UInt32 frame, const char* when, LogFn log);

}  // namespace obng::plugin
