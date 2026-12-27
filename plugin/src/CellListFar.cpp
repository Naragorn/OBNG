#include "CellListFar.h"

#include <windows.h>

#include <cstdint>

#include "engine/scene/CellListFarLogic.h"

namespace obng::plugin {

namespace {

namespace far_list = obng::engine::scene::cell_list_far;

constexpr UInt32 kPlayer = 0x00B333C4;     // the player's pointer (CellEvictSplit.cpp)
constexpr UInt32 kRefParentCell = 0x40;
constexpr UInt32 kCellFlags = 0x24;        // bit 0: interior
constexpr UInt32 kCellCoordinates = 0x3C;  // exterior: {x, y} (read: GetDataX 0x004C9A80 and GetDataY 0x004C9AA0; tes4decomp TESObjectCELL.h agrees)

LogFn g_log = nullptr;
bool g_alternate = false;
UInt32 g_setting = 0;
UInt32 g_farEvery = 0;

UInt32 Dword(UInt32 address) { return *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(address)); }

far_list::Coordinates CoordinatesOf(UInt32 cell) {
	if (cell == 0 || (Dword(cell + kCellFlags) & 1) != 0) { return {}; }
	const UInt32 at = Dword(cell + kCellCoordinates);
	return at != 0 ? far_list::Coordinates{static_cast<std::int32_t>(Dword(at)), static_cast<std::int32_t>(Dword(at + 4)), true} : far_list::Coordinates{};
}

}  // namespace

UInt32 CellListEvery(UInt32 cell, UInt32 every) {
	if (g_farEvery == 0) { return every; }
	const UInt32 player = Dword(kPlayer);
	return far_list::EveryFor(CoordinatesOf(cell), CoordinatesOf(player != 0 ? Dword(player + kRefParentCell) : 0), every, g_farEvery);
}

void InstallCellListFar(const char* iniPath, LogFn log) {
	const UINT every = GetPrivateProfileIntA("Route", "CellListFarEvery", 0, iniPath);
	if (every == 0) { return; }
	g_log = log;
	g_setting = g_farEvery = every > 64 ? 64 : every;
	g_alternate = GetPrivateProfileIntA("Route", "CellListFarAlternate", 0, iniPath) != 0;
	log("Route: far cells' lists - walked in one frame of %u%s", g_setting, g_alternate ? "; alternating: only in every second summary window" : "");
}

void LogCellListFarSummary() {
	if (!g_alternate) { return; }
	g_log("Route: far cells' lists (%s in this window)", g_farEvery != 0 ? "on" : "off");
	g_farEvery = g_farEvery != 0 ? 0 : g_setting;
}

}  // namespace obng::plugin
