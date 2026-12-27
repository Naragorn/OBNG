#include "CellListAhead.h"

#include <windows.h>

#include <cstdint>
#include <xmmintrin.h>

namespace obng::plugin {

bool g_cellListAhead = false;

namespace {

LogFn g_log = nullptr;
bool g_alternate = false;

struct MemoryPort {
	static const void* Address(UInt32 a) { return reinterpret_cast<const void*>(static_cast<std::uintptr_t>(a)); }
	UInt32 Read32(UInt32 a) const { return *static_cast<const UInt32*>(Address(a)); }
	UInt32 Read16(UInt32 a) const { return *static_cast<const UInt16*>(Address(a)); }
	void Prefetch(UInt32 a) const { _mm_prefetch(static_cast<const char*>(Address(a)), _MM_HINT_T0); }
};

}  // namespace

void WarmCellList(UInt32 place, obng::engine::scene::cell_list_ahead::For what) {
	MemoryPort port;
	obng::engine::scene::cell_list_ahead::Warm(port, place, what);
}

void InstallCellListAhead(const char* iniPath, LogFn log) {
	if (GetPrivateProfileIntA("Route", "CellListAhead", 0, iniPath) == 0) { return; }
	g_log = log;
	g_alternate = GetPrivateProfileIntA("Route", "CellListAheadAlternate", 0, iniPath) != 0;
	g_cellListAhead = true;
	log("Route: cell lists ahead - the walks of the cells' lists ask for %u references' data at a time%s",
	    obng::engine::scene::cell_list_ahead::kBlock, g_alternate ? "; alternating: only in every second summary window" : "");
}

void LogCellListAheadSummary() {
	if (!g_alternate) { return; }
	g_log("Route: cell lists ahead (%s in this window)", g_cellListAhead ? "on" : "off");
	g_cellListAhead = !g_cellListAhead;
}

}  // namespace obng::plugin
