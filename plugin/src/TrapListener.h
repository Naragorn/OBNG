#pragma once
// [Fix] TrapListener=0|1|2 (TrapListenerLogic.h has the fault, the reading and the rules): a destroyed reference
// taken out of every live trap listener it is still listed in. Two entry detours (the listener's constructor
// 0x00536E10 and destructor 0x00537480) and the reference teardown hook (ReferenceTeardown.h).

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallTrapListener(const char* iniPath, LogFn log);
void LogTrapListenerSummary();

}  // namespace obng::plugin
