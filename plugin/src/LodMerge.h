#pragma once

// [Route] LodMerge=1: merges the placed copies of each distant cell (one BSFadeNode clone per far object, a few shapes
// of 6 to 20 vertices each) into one shape per look, as slowLODGen's merged meshes do offline, so a cell draws a few
// shapes instead of a hundred. A cell is merged once its count of copies has not changed for LodMergeSettleMs (2000);
// the main thread picks the copies and later swaps them for the merged node, a worker thread builds the merged node
// through the engine's own constructors and PrepareObject. Copies of a kind it does not know stay as they are. No
// code patch; one step hook and a thread. Works on any distant cell, from LodLists or from .lod files.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallLodMerge(const char* iniPath, LogFn log);

}  // namespace obng::plugin
