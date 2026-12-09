#pragma once
// [Route] MenuTextureKeep=2 (src/engine/interface/MenuTextureKeepLogic.h has the reading and the measurement): a
// menu tile's texture the main thread read slowly in play is held, and the list of them (OBNG-menu-textures.txt
// beside OBNG.log) is made at a session's first update step. One call patched (0x0059147C in
// TileImage::AddToTesTextures), one step hook. 0 = the game's own way.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallMenuTextureKeep(const char* iniPath, LogFn log);
void LogMenuTextureKeepSummary();

}  // namespace obng::plugin
