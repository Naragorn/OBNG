#pragma once

#include "ShadowTimeInfo.h"

namespace obng::plugin {

// [Route] AttachBoundBatch (src/engine/scene/BoundBatchLogic.h): 1 = only times the cell's reference update, 2 = the
// parents' bounds once at its end.
void InstallAttachBoundBatch(const char* iniPath, LogFn log);
void LogAttachBoundBatchSummary();

}  // namespace obng::plugin
