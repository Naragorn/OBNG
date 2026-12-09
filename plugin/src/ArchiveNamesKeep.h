#pragma once
// [Route] ArchiveNamesKeep=2 (src/engine/io/ArchiveNamesKeepLogic.h has the reading and the measurement): the
// archives keep their file names in memory after the start, so a folder's listing does not read them from the
// archives' files a byte at a time. One entry detour (ArchiveManager::CleanupArchiveStringsAfterStartup
// 0x0042C970). 0 = the game's own way.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallArchiveNamesKeep(const char* iniPath, LogFn log);

}  // namespace obng::plugin
