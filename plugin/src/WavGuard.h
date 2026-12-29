#pragma once

// Protect the WAV reader's duration divisions and clean up failed buffers.
// [Route] WavGuard 0 off, 1 guard with header counts, 2 guard only.
#include "ShadowTimeInfo.h"

namespace obng::plugin {
void InstallWavGuard(const char* iniPath, LogFn log);
void LogWavGuardSummary();
}  // namespace obng::plugin
