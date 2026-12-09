#pragma once
// [Route] EquipModelKeep=2 (src/engine/loading/EquipModelKeepLogic.h has the reading and the measurement): a model
// that BipedAnim loaded on the main thread (a torch, a weapon, a shield taken in hand) is kept in the model map, and
// the list of them (OBNG-models.txt beside OBNG.log) is loaded at a session's first update step. One entry detour
// (ModelLoader::LoadFile 0x00439EB0 - not with [Probe] SlowCalls' model line or a [Timed] line on it), one step
// hook. 0 = the game's own way.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallEquipModelKeep(const char* iniPath, LogFn log);
void LogEquipModelKeepSummary();

}  // namespace obng::plugin
