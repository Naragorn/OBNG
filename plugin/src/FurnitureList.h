#pragma once

// [Route] FurnitureList=1 (src/engine/world/FurnitureListLogic.h): a person's search for a bed or a chair asks the
// furniture of the cells round them instead of every reference. Takes the entry of TESObjectCELL::
// EnumReferencesCloseToPoint 0x004CBC20 and one hook of ReferenceTeardown.h; the lists come from [Route] CellScriptList's
// walks. Without those (the key off, or Engine Crash Fixes' CellScriptWalk at the same entry 0x004CB8C0) every cell is
// walked, the form type first. 2 = walks as well and counts what the list missed.

#include "ShadowTimeInfo.h"
#include "engine/world/FurnitureListLogic.h"

namespace obng::plugin {

// After InstallCellScriptList.
void InstallFurnitureList(const char* iniPath, LogFn log);
void LogFurnitureListSummary();

// From CellScriptList, on the main thread: its walks over a cell's whole list.
void FurnitureWalkBegins(UInt32 cell, engine::world::furniture_list::Head head);
void FurnitureSeen(UInt32 reference, UInt32 parent);
void FurnitureWalkEnds(bool whole);

}  // namespace obng::plugin
