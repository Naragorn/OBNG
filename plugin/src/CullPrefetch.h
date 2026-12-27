#pragma once
// [Route] CullPrefetch=n: while NiNode::OnVisible 0x0070AB40 walks a node's children, the child n places further on is asked for
// from memory: its flags +0x18 and bound +0x20..+0x2F, what the visit of a child reads first, and its own children +0xB0. At the
// first child the ones up to that distance are asked for together, since most nodes hold fewer than n. 0 = off.
//
// Read 2026-12-27: the loop at 0x0070AB60 calls NiAVObject::Cull 0x007073D0 for each child, whose first instruction reads the
// child's flags; outdoors a cell's nodes hold a hundred and more children each, every one an object of its own in memory.
// Measured the same day on the Steam Deck: that function alone 1.6 % of the samples, about 0.44 ms a frame.
//
// Class A: nothing is computed differently, a line of memory is only asked for earlier. CullPrefetchAlternate=1 switches it by
// summary window for a measurement. Takes the call at 0x0070AB6E.
#include "ShadowTimeInfo.h"

namespace obng::plugin {

// Reads its keys from the INI at iniPath; installs nothing when off.
void InstallCullPrefetch(const char* iniPath, LogFn log);
void LogCullPrefetchSummary();

}  // namespace obng::plugin
