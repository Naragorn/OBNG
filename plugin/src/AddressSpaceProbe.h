#pragma once

// [Probe] AddressSpaceTry=<seconds>: every that many seconds a thread asks Windows for one block of address space
// (reserved, nothing committed) in falling sizes, frees it at once and logs the largest one it got and where. It
// answers what VirtualQuery cannot under Wine: whether the room the host's view shows above 2 GB can be had.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallAddressSpaceProbe(const char* iniPath, LogFn log);

}  // namespace obng::plugin
