#pragma once

#include "ShadowTimeInfo.h"

namespace obng::plugin {
// [Probe] DetectionLookup=1. The game always receives its original return value.
void InstallDetectionProbe(const char* iniPath, LogFn log);
void InstallDetectionCache(const char* iniPath, LogFn log);
void InstallAllyProbe(const char* iniPath, LogFn log);
void InstallPeriodicAllies(const char* iniPath, LogFn log);
void InstallCombatEventTrial(const char* iniPath, LogFn log);
void InstallCombatEvents(const char* iniPath, LogFn log);
void InstallCombatLookup(const char* iniPath, LogFn log);
void InstallCombatStop(const char* iniPath, LogFn log);
}
