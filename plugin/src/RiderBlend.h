#pragma once
// [Fix] RiderBlend=0|1|2 (RiderBlendLogic.h has the fault, the reading and the rules): items of rebound sequences
// unbound before a multi-target controller frees the blend array they point into. Four entry detours: the rider
// rebind 0x006C6910, ~NiControllerSequence 0x006CA7C0, ~NiMultiTargetTransformController 0x006CF940 and its
// ClearInterpolators 0x006CFF00.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallRiderBlend(const char* iniPath, LogFn log);
void LogRiderBlendSummary();

}  // namespace obng::plugin
