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

// The culler's own trace line of the device: the render target, the
// depth-stencil and the viewport bound right now.
void OcclusionCullLogSurfaces(void* device, UInt32 frame, const char* when, LogFn log);

}  // namespace obng::plugin
