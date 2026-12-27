#pragma once
// [Route] PassListCull=1 (needs OcclusionCull): the batch renderer's lists of land, tree billboards, leaves and branches
// (0x007F6FC0, 0x007F8DB0, 0x007F86C0, 0x007F7EE0) run without the geometries the occlusion culler hides, instead of setting
// each one up first (engine/render/PassListFilterLogic.h). Class B: the same draws in the same order.
// PassListCullAlternate=1 switches it by summary window for a measurement. Takes the four entries.
#include "ShadowTimeInfo.h"
#include "Types.h"

namespace obng::plugin {

// Reads its keys from the INI at iniPath; installs nothing when off.
void InstallPassListCull(const char* iniPath, LogFn log);
void LogPassListCullSummary();

// For the direct draw entries, in OcclusionCullDraws' place: true = draw. Asks the culler, but for a geometry of a list that
// runs filtered: that one was asked before.
bool DirectDrawWanted(UInt32 geometry, bool strips);

}  // namespace obng::plugin
