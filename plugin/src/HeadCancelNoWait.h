#pragma once
// [Route] HeadCancelNoWait=1 (HeadCancelNoWaitLogic.h has the reading and the gates): the main thread does not wait
// in a cancelled character's child loop for a head build that is still running on the IO thread; the head's task is
// finished with the game's own cancel on a later frame. One call patched (0x0043930A in QueuedFile::Cancel), one
// step hook.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallHeadCancelNoWait(const char* iniPath, LogFn log);
void LogHeadCancelNoWaitSummary();

}  // namespace obng::plugin
