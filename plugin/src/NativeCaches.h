#pragma once
#include "ShadowTimeInfo.h"

namespace obng::plugin {
void InstallNativeCaches(const char* ini, LogFn log);
void LogNativeCaches();

namespace native {
bool InstallChildren(UInt32 mode, bool measure, LogFn log);
bool InstallHavok(UInt32 mode, LogFn log);
bool InstallJoin(UInt32 mode);
void LogHavok(LogFn log);
void LogJoin(LogFn log);
}
}  // namespace obng::plugin
