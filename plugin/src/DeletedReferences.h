#pragma once

#include "ShadowTimeInfo.h"

namespace obng::plugin {

// [Route] DeletedReferences: 0 off, 1 count only, 2 on. Placed objects that a plugin deletes are hidden instead,
// as TES4Edit's cleaning does it. No file is changed.
void InstallDeletedReferences(const char* iniPath, LogFn log);
void LogDeletedReferences();

}  // namespace obng::plugin
