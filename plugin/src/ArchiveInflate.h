#pragma once

#include "ShadowTimeInfo.h"

namespace obng::plugin {

// [Route] ArchiveInflate: 0 off, 1 the game's zlib with ours beside it and compared, 2 ours. Unpacks the
// packed files of BSA archives and the packed records of plugins in one go (src/engine/io/Inflate.h).
// 2 was run in the game for the files that fit the buffers; for the big ones only 1 was, so far (2026-12-22).
void InstallArchiveInflate(const char* iniPath, LogFn log);
void LogArchiveInflate();

}  // namespace obng::plugin
