#pragma once

// [Route] MusicAsync=1 lets the initialized worker build the DirectShow
// graph and apply pending requests. Before startup or on failure, keep
// the game's own graph factory. Zero leaves all seven calls untouched.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallMusicAsync(const char* iniPath, LogFn log);
void LogMusicAsyncSummary();

}  // namespace obng::plugin
