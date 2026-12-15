#pragma once

// [Route] EquipReloadOnce=1 (src/engine/animation/EquipReloadOnceLogic.h): inside one Actor::AddWornItem 0x005F3140
// the second reload of an animation's targets (Animation::ReloadTargets 0x00473200 with false) is left out when
// nothing it works on moved since the first - the switch from a bow to another weapon binds the actor's sequences
// once instead of twice. 2 runs every reload and checks that the ones it would leave out change nothing.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallEquipReloadOnce(const char* iniPath, LogFn log);
void LogEquipReloadOnceSummary();

}  // namespace obng::plugin
