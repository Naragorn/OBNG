#pragma once
// [Route] WavFill=2 (src/engine/sound/WavFillLogic.h has the reading and the measurement): the WAV reader
// 0x006AABD0 copies a sound's bytes into its DirectSound buffer window by window instead of byte by byte. One
// jump patched over the loop's head at 0x006AAFB2. 0 = the game's loop.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallWavFill(const char* iniPath, LogFn log);
void LogWavFillSummary();

}  // namespace obng::plugin
