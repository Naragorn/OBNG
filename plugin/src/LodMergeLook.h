#pragma once

// [Probe] LodMergeLook=1: once, 15 s after the distant view holds 1000 objects outside, logs the make-up of the distant
// cell with the most placed copies: node and geometry types, the geometry data's arrays, the property list. For the
// question whether LodMerge can read the copies' geometry back. No patch; one step hook.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallLodMergeLook(const char* iniPath, LogFn log);

}  // namespace obng::plugin
