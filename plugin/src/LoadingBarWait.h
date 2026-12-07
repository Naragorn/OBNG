#pragma once
// [Route] LoadingBarWait=0|1|2 (LoadingBarWaitLogic.h has the reading and the rules): the loop of LoadingMenu::WaitForBar
// 0x005ADB40 that runs until the loading bar shows 100 - the game's own (0), the game's, timed and counted (1), or the bar
// brought to the real percentage before its first step (2, the bar jumps). An entry detour on WaitForBar and the loop's
// one call of ChaseBarUpdate 0x005AD980 (at 0x005ADBA4; ChaseBarUpdate's own entry stays free for the shadow).

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallLoadingBarWait(const char* iniPath, LogFn log);
void LogLoadingBarWaitSummary();

}  // namespace obng::plugin
