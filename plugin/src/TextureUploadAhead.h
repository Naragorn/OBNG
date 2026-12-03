#pragma once
// [Route] TextureUploadAhead=1|2 (TextureUploadAheadLogic.h): managed textures uploaded to the GPU ahead of their
// first draw - 1 counts what the engine's loader creates, 2 pre-loads them at each step's start within
// [Route] TextureUploadAheadKB (4096) and TextureUploadAheadMs (1.5), from TextureUploadAheadAgeSteps (2) steps
// after their creation. Class B. Off by default.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallTextureUploadAhead(const char* iniPath, LogFn log);
void LogTextureUploadAheadSummary();

}  // namespace obng::plugin
