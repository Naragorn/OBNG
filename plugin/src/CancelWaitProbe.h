#pragma once
// [Probe] CancelWaits=1 (CancelWaitLogic.h has the reading): how often and how long the main thread sleeps in the IO
// manager's cancel 0x00432130 while a task it cancels is running or finishing on the IO thread, by the task's type.
// CancelTask's entry detoured, its load of Sleep's address (0x00432147) pointed at OBNG's timed sleep.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallCancelWaitProbe(const char* iniPath, LogFn log);
void LogCancelWaitSummary();

}  // namespace obng::plugin
