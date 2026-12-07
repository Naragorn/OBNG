#pragma once
// [Route] CreatureAnimPreload=0|1|2 (CreatureAnimPreloadLogic.h has the reading and the rules): a creature whose
// skeleton is already loaded - the second horse, any creature of a kind seen before - has its animation files queued
// with it, as the first of its kind has. 0 off, 1 observe (the game's own call, counted by kind), 2 force. One call
// site patched: the call of 0x0043D000 inside QueuedCreature::QueueModels 0x0043DD80, at 0x0043DDC0.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallCreatureAnimPreload(const char* iniPath, LogFn log);
void LogCreatureAnimPreloadSummary();

}  // namespace obng::plugin
