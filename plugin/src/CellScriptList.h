#pragma once
// [Route] CellScriptList=n (n above 1): each loaded cell's script loop (TESObjectCELL::RunScripts 0x004CB8C0, as the frame's
// TES::RunScripts calls it) looks through the cell's whole reference list in one frame of n and keeps the references that can
// have something to run; the other frames run those, in the list's order (the lists of engine/scene/CellAnimListLogic.h).
//
// The game asks every reference of the 25 cells every frame. TESObjectREFR::RunScript 0x004D7190 does nothing for one that has
// neither a script in its extra data nor an inventory (a container, an NPC, a creature: scripts on the items), so only those are
// kept. A reference put into a cell stands in front of its list and is seen at once. Class C: one that gets its script while it
// already stands in the cell runs it for the first time up to n - 1 frames late.
//
// CellScriptListCheck=1 looks through the whole list after each short one and counts what was missed; CellScriptListAlternate=1
// switches the route by summary window for a measurement. Takes the loop's entry and one hook of ReferenceTeardown.h.
#include "ShadowTimeInfo.h"

namespace obng::plugin {

// Reads its keys from the INI at iniPath; installs nothing when off.
void InstallCellScriptList(const char* iniPath, LogFn log);
void LogCellScriptListSummary();

}  // namespace obng::plugin
