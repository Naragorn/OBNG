#pragma once
// [Probe] ScriptRuns=<ms>: every ScriptRunner::Run 0x00517330 on any thread that takes that long is written with
// the script's and the owner's form ids (the first 400), and at the summary the scripts by their time in all. One
// entry detour, so not with a [Timed] line on 0x00517330.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallScriptRunProbe(const char* iniPath, LogFn log);
void LogScriptRunProbeSummary();

}  // namespace obng::plugin
