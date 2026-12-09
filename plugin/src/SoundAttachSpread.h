#pragma once
// [Route] SoundAttachSpread=2 (src/engine/sound/SoundAttachSpreadLogic.h has the reading and the measurement): a
// frame's loop sound attaches (TESObjectREFR::AttachSound 0x004D9310) beyond a millisecond are kept and run on the
// next frames. One entry detour, one step hook. Not with a [Timed] line on 0x004D9310. 0 = the game's own way.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallSoundAttachSpread(const char* iniPath, LogFn log);
void LogSoundAttachSpreadSummary();

}  // namespace obng::plugin
