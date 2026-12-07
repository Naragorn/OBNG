#pragma once
// [Route] SaveRefIdIndex=0|1|2|3 (SaveRefIdIndexLogic.h has the reading and the rules): the linear walk of the save's form
// id array in TESSaveLoadGame::AddNumericIDToArray 0x0045E0D0 - the game's own (0), the game's, timed and counted (1), an
// index answering (2), or the index's answer compared with the game's (3). Entry detours on 0x0045E0D0 and, to keep the
// index in step with the array, on CleanupMaps 0x00462080 and LoadNumericIDArrays 0x0045E3D0.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallSaveRefIdIndex(const char* iniPath, LogFn log);
void LogSaveRefIdIndexSummary();

}  // namespace obng::plugin
