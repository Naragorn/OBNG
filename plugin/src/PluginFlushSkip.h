#pragma once
// [Route] PluginFlushSkip=2 (src/engine/io/ImportSlotLogic.h has the reading and the measurement): the OBSE
// plugins' calls of FlushFileBuffers - a log line written through to the disk, inside the game's load and save
// paths and under its locks - are answered at once. 1 = the real flush, timed and counted. 0 = nothing patched.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallPluginFlushSkip(const char* iniPath, LogFn log);
void LogPluginFlushSkipSummary();

}  // namespace obng::plugin
