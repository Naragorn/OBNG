#pragma once

// [Log] CrashReport (on without a key, so for players who keep their INI too): a crash writes what it was, where, the
// registers, the free address space and the return addresses on the stack into OBNG.log, then goes on to the filter that
// was there before - a crash logger still writes its own report, and the game ends as it would without OBNG.
// Until 0.1.6 a crash left nothing in OBNG.log, and a player without a crash logger had nothing to send.
//
// Not seen by it: an end without an exception (ExitProcess, a plugin's fast exit), the ends Windows makes without
// asking a filter (heap corruption, a stack buffer overrun), and a filter set after the first update step by a plugin
// that does not call the one it replaced.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallCrashReport(const char* iniPath, LogFn log);

}  // namespace obng::plugin
