#pragma once

// [Route] PaletteRows 0 off, 1 compare after the game, 2 replace only
// the three-register palettized loop. PaletteRowsAlternate for timing.
#include "ShadowTimeInfo.h"

namespace obng::plugin {
void InstallPaletteRows(const char* iniPath, LogFn log);
void LogPaletteRowsSummary();
}  // namespace obng::plugin
