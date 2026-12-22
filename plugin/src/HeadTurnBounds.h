#pragma once

#include "ShadowTimeInfo.h"

#include <cstdint>

namespace obng::plugin {

// [Route] HeadTurnBounds (src/engine/scene/HeadTurnBoundsLogic.h): 1 = turning a head works out the bounds on the way
// up at most once, 2 = only counts and times the game's own way.
void InstallHeadTurnBounds(const char* iniPath, LogFn log);
void LogHeadTurnBoundsSummary();

// While it lives, the calling thread is inside the flat skeleton run of `root` (FastSceneUpdate.cpp), which rebuilds the
// bounds itself. One run at a time: another thread's turns do not match and keep a pass.
class SkeletonRunMark {
public:
	explicit SkeletonRunMark(std::uint32_t root);
	~SkeletonRunMark();
	SkeletonRunMark(const SkeletonRunMark&) = delete;
	SkeletonRunMark& operator=(const SkeletonRunMark&) = delete;
};

}  // namespace obng::plugin
