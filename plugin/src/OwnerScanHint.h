#pragma once
// [Route] OwnerScanHint=0|1|2|3 (OwnerScanHintLogic.h has the reading): the topic that holds an info, asked first of
// the topic the last call found, while the data handler loads its files. 0 the game's own (nothing patched), 1 the
// game's walk counted and timed, 2 the hint, 3 the walk with the hint compared. One call site, 0x00530DEC in
// TESTopicInfo::ClearData; every other caller of the walk is the game's.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallOwnerScanHint(const char* iniPath, LogFn log);
void LogOwnerScanHintSummary();

}  // namespace obng::plugin
