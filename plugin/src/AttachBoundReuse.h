#pragma once

#include "ShadowTimeInfo.h"

namespace obng::plugin {
void InstallAttachBoundReuse(const char* iniPath, LogFn log);
void LogAttachBoundReuseSummary();
}
