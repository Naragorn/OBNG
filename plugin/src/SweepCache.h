#pragma once

// [Route] SweepCache: hk3AxisSweep::calcAabbCache 0x008E5950, the bodies near
// one sight check in the order of their end points, by the rebuild of
// src/engine/havok/SweepCacheLogic.h - the same bodies, values and places
// without the walk of the axis and without the sort. 0 off, 1 the rebuild,
// 2 the check: the original fills the game's cache, the rebuild one of its
// own, both compared (end points of one value may stand in another order,
// which is counted), and every sight check of Actor::LineOfSight 0x005F2820
// that builds a cache is asked twice more, the last time in turn with the
// rebuild's caches and the original's: how often the answer changes is counted
// for both, and the game gets the first answer. One entry detour, two for the check.

#include "ShadowTimeInfo.h"
#include "Types.h"

namespace obng::plugin {

void InstallSweepCache(const char* iniPath, LogFn log);
void LogSweepCacheSummary();

}  // namespace obng::plugin
