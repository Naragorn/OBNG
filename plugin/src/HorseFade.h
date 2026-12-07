#pragma once
// [Fix] HorseFade=0|1|2 (HorseFadeLogic.h has the fault, the reading and the rules): the horse fade pointer
// 0x00B3BB00 cleared when the reference it is on is destroyed. No patch of its own: a hook on the reference teardown
// (ReferenceTeardown.h).

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallHorseFade(const char* iniPath, LogFn log);
void LogHorseFadeSummary();

}  // namespace obng::plugin
