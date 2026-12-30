#pragma once
#include "ShadowTimeInfo.h"

namespace obng::plugin::attach_world {
extern bool enabled;
void Install(const char* iniPath, LogFn log);
void ReferenceDown(UInt32 root);
void Summary();
}  // namespace obng::plugin::attach_world
