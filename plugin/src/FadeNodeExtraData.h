#pragma once
// [Route] FadeNodeExtraData=1|2 (src/engine/scene/ExtraDataFindLogic.h): BSFadeNode::OnVisible's lookup of "MAL"
// in every fade node of every cull walk, without NiObjectNET::GetExtraData's global lock. 1 verifies: the game's own
// search runs, the route's result is compared with it, and the calls at which another thread held the lock are
// counted. Class B. Off by default.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallFadeNodeExtraData(const char* iniPath, LogFn log);
void LogFadeNodeExtraDataSummary();

}  // namespace obng::plugin
