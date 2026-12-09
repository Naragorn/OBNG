#pragma once
// [Route] SoundBufferShare=2 (src/engine/sound/SoundBufferShareLogic.h has the why and the measurement): the WAV
// reader 0x006AABD0 is entered through OBNG - a file already made into a buffer is answered with a duplicate of
// that buffer (IDirectSound::DuplicateSoundBuffer, the bytes shared), any other goes to the game's reader and its
// buffer is kept as the master. One entry detour. Not with a [Timed] line on 0x006AABD0. 0 = the game's reader.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallSoundBufferShare(const char* iniPath, LogFn log);
void LogSoundBufferShareSummary();

}  // namespace obng::plugin
