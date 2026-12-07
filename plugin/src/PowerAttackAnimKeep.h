#pragma once
// [Route] PowerAttackAnimKeep=0|1|2 (PowerAttackAnimKeepLogic.h has the reading and the rules): a power attack's
// animation file stays in the model loader's KF map at count 0 when its last reference goes, as the loading purge
// already keeps it, so the next power attack does not read it again on the main thread. 0 off, 1 observe (the game's
// own call; the entries it deletes and the names counted), 2 keep. One entry detour on ModelLoader::ReleaseKF
// 0x00438540.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallPowerAttackAnimKeep(const char* iniPath, LogFn log);
void LogPowerAttackAnimKeepSummary();

}  // namespace obng::plugin
