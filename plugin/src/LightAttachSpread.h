#pragma once
// [Route] LightAttachSpread=2 (src/engine/world/LightAttachSpreadLogic.h has the reading and the measurement): the
// lights of a newly attached exterior cell are added a few frames after the grid's move. Two call sites patched
// (TESObjectCELL::AttachToWorld's and Detach's call of TESObjectCELL::AttachLights 0x004CB670). 0 = the game's own.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallLightAttachSpread(const char* iniPath, LogFn log);
void LogLightAttachSpreadSummary();

}  // namespace obng::plugin
