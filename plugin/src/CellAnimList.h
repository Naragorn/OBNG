#pragma once
// [Route] CellAnimList=1 (needs ReferenceAnimEvery=n above 1): each loaded cell's animation loop (TESObjectCELL::RunAnimations
// 0x004CCC50) walks the cell's whole reference list in one frame of n and calls only the references with something to animate
// in the others (engine/scene/CellAnimListLogic.h). Class C with ReferenceAnimEvery's own tolerance: a reference that starts to
// need its call is noticed up to n - 1 frames late. CellAnimListAlternate=1 switches it by summary window for a measurement.
// Takes the loop's entry and one hook of ReferenceTeardown.h.
#include "ShadowTimeInfo.h"

namespace obng::plugin {

// After InstallReferenceAnimRate. Reads its keys from the INI at iniPath; installs nothing when off.
void InstallCellAnimList(const char* iniPath, LogFn log);
void LogCellAnimListSummary();

}  // namespace obng::plugin
