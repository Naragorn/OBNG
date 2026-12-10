#pragma once

#include "ShadowTimeInfo.h"

namespace obng::plugin {

// [Route] GrassChunkIndex: TallGrassShaderProperty::ContainsChunk answered from a memo of the game's own answers
// (src/engine/render/GrassChunkIndexLogic.h). 1 = verify (every answer also asked of the game and compared), 2 = on.
void InstallGrassChunkIndex(const char* iniPath, LogFn log);
void LogGrassChunkIndexSummary();

}  // namespace obng::plugin
