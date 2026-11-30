#pragma once
// [Route] WanderGiveUp=0|1|2|3 (WanderGiveUpLogic.h has the reading and the rules): the path setup an actor asks for
// at the wander's furniture branch (back at 0x006388D2) - the game's own (0), its false returns counted per actor (1),
// a furniture choice dropped after 3 s of them (2), or the summary's windows in turn as 1 and 2 (3). One vtable slot,
// HighProcess's SetupPathFinding.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallWanderGiveUp(const char* iniPath, LogFn log);
void LogWanderGiveUpSummary();

}  // namespace obng::plugin
