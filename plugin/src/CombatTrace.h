#pragma once

#include "ShadowTimeInfo.h"

namespace obng::plugin {
void InstallCombatTrace(const char* iniPath, LogFn log);
void TraceCombatSeed(UInt32 entrant, UInt32 target);
}
