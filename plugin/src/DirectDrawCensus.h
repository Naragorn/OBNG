#pragma once
// [Probe] DirectDrawCensus=1 (DirectDrawCensusLogic.h): how many direct draws of an eye pass could be one instanced draw. The
// pass's begin and end come through DrawKindCensus.cpp, the draws from RouteStereoDraw.cpp's direct route. Off by default.

#include "ShadowTimeInfo.h"
#include "Types.h"

namespace obng::plugin {

void InstallDirectDrawCensus(const char* iniPath, LogFn log);
void LogDirectDrawCensusSummary();

// The render thread's calls.
void DirectDrawCensusPassBegin(UInt32 frame);
void DirectDrawCensusPassEnd();
extern bool g_directDrawCensusActive;
void DirectDrawCensusRead(void* renderer, UInt32 geometry, bool strips);
inline void DirectDrawCensusNote(void* renderer, UInt32 geometry, bool strips) {
	if (g_directDrawCensusActive) { DirectDrawCensusRead(renderer, geometry, strips); }
}

}  // namespace obng::plugin
