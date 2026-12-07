#pragma once
// [Probe] EditorIdKeys=0|1, EditorIdKeysEvery=<seconds> (EditorIdKeysLogic.h has the reading and the rules): each
// key of TESForm::allFormsByEditorID 0x00B06164 compared with its form's editor ID now, on the main thread at the
// main menu, after a load and every N seconds. No patch: a step hook (StepHooks.h). Changes nothing.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallEditorIdKeys(const char* iniPath, LogFn log);

}  // namespace obng::plugin
