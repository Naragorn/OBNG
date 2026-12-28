#pragma once
// [Route] CellListAhead=1: the walks of [Route] CellAnimList and CellScriptList ask for a block of 16 references' data from memory
// before they visit the block (CellListAheadLogic.h). Class A: the visits stay as they are. Needs one of the two routes.
// CellListAheadAlternate=1 switches it by summary window for a measurement.
// CellAnimPrefetch=2 instead warms the original full-rate animation loop.
// 0 keeps the game, 1 also compares live item and link reads at block heads.
// CellAnimPrefetchAlternate=1 switches mode 2 on and off at each summary.
#include "ShadowTimeInfo.h"
#include "engine/scene/CellListAheadLogic.h"

namespace obng::plugin {

void InstallCellListAhead(const char* iniPath, LogFn log);
void LogCellListAheadSummary();

// Called by a walk at every place of its list, with a counter that starts at 0 for the cell.
extern bool g_cellListAhead;
void WarmCellList(UInt32 place, obng::engine::scene::cell_list_ahead::For what);
inline void CellListAheadAt(UInt32 index, UInt32 place, obng::engine::scene::cell_list_ahead::For what) {
	if (g_cellListAhead && index % obng::engine::scene::cell_list_ahead::kBlock == 0) { WarmCellList(place, what); }
}

}  // namespace obng::plugin
