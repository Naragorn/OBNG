#pragma once

// [Route] LodLists=1: the distant view's placement lists (which low-poly buildings and tree billboards stand where)
// are worked out from the active plugins at the game's start instead of read from the files a generator
// (TES4LODGen, slowLODGen) left in Data\\DistantLOD. The rules and their check against such a generator's files:
// LodListLogic.h. The lists are kept in memory in the game's own file format, a cell a block. Where the game's
// loader asks whether a cell's file exists (0x004BD59B) it is told by the lists, and where its task loads the cell
// (TESWorldSpace::LoadDistant3DForCell 0x004F1990) the game's own reader (0x004D16D0) is handed the cell's block
// behind a file object's face; which cells have objects (GetCellHasLODObjects 0x004F0DA0) is answered by the lists
// too. No file is written. Built at every start (about half a second), so a changed load order needs no generator
// run. 0 = the game's own files.
//
// Not done here: slowLODGen's merge of a cell's meshes into one (its draw-call saving; MergedLOD.esm is not used
// by these lists).

#include "ShadowTimeInfo.h"

namespace obng::plugin {

bool ActivePluginFingerprint(UInt64& value);
void InstallLodLists(const char* iniPath, LogFn log);

}  // namespace obng::plugin
