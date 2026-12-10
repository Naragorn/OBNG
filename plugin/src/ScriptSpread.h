#pragma once

#include "ShadowTimeInfo.h"

namespace obng::plugin {

// [Route] ScriptSpread=2: a quest's script that runs longer than its frame's budget is paused between two lines and
// goes on in the next frame (src/engine/script/ScriptSpreadLogic.h, docs/subsystems/script-spread.md). An
// experiment, off by default. Needs [Route] GridMovePauseAhead=2, whose hook tells it of the grid's move.
void InstallScriptSpread(const char* iniPath, LogFn log);
// Before the grid moves (from GridMovePauseAhead's hook, the main thread): a paused pass runs to its end first.
void ScriptSpreadBeforeGridMove();
void LogScriptSpreadSummary();

}  // namespace obng::plugin
