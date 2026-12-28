#pragma once

// Class A. Before the selected downward pass visits a node's children,
// ask for their flags and bounds. No child is carried over to a visit.
// [Route] SelectedPrefetch=0 off, 1 compare live slots, 2 on.
// SelectedPrefetchLimit caps the number per node, SelectedPrefetchAlternate
// switches mode 2 on and off at summary boundaries for measurement.
#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallSelectedPrefetch(const char* iniPath, LogFn log);
void LogSelectedPrefetchSummary();

}  // namespace obng::plugin
