#pragma once
// [Route] StreamCleanupNoWait=2 (src/engine/streaming/StreamCleanupLogic.h has the reading and the measurement):
// NiStream's cleanup lock 0x00B3FC00 is not waited for by a stream with no top objects (the entry of
// NiStream::RemoveAllObjects 0x00712930) nor by a stream's destructor on the main thread (the lock's enter call at
// 0x00713CC2: its top objects are let go of on a later frame), nor by a texture linked with its renderer data
// already there (the entry of NiSourceTexture::PostLinkObject 0x007203F0). Two entry detours, one call patched, one
// step hook.
// 0 = the game's waits.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallStreamCleanupNoWait(const char* iniPath, LogFn log);
void LogStreamCleanupNoWaitSummary();

}  // namespace obng::plugin
