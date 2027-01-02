#include "GridLoadSpread.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

#include "GridMovePauseAhead.h"
#include "Memory.h"
#include "StepHooks.h"
#include "engine/world/GridLoadSpreadLogic.h"

namespace obng::plugin {

namespace {

namespace gs = obng::engine::world::grid_load_spread;

// Read 2027-01-02 in Oblivion.exe 1.2.416 (objdump):
constexpr UInt32 kLoadCellCall = 0x004443EC;  // in GridArrayLoad: push cell y, cell x, grid y, grid x; mov ecx,ebp; call
constexpr UInt32 kLoadCell = 0x004441A0;      // TES::LoadGridCell, __thiscall, RET 10h
constexpr UInt32 kGridLoad = 0x00444340;      // TES::GridArrayLoad, __thiscall(tes), RET
constexpr UInt32 kGridSet = 0x00482170;       // GridCellArray::Set, __thiscall(grid, x, y, cell), RET 0Ch
constexpr UInt32 kCellAt = 0x00447740;        // TESDataHandler::GetCellFromCellCoord, __thiscall(handler, x, y, world, create), RET 10h
constexpr UInt32 kMoveWater = 0x00440200, kCheckWater = 0x00440270;  // __thiscall(tes), RET
constexpr UInt32 kWaterHeights = 0x00537D40;  // TESWaterListener::RefreshExteriorWaterHeights, no argument
constexpr UInt32 kPause = 0x004322B0, kResume = 0x00432350;          // BSTaskManager, __thiscall(manager)
constexpr UInt32 kStartAdds = 0x00889E00, kStopAdds = 0x0088D1D0;    // bhkWorld, __thiscall(world) and (world, partial) RET 4
constexpr UInt32 kRangeCall = 0x004EA256, kRange = 0x007B4520;       // BSShaderManager::SetLoadedRange, cdecl(tagRECT*)
constexpr UInt32 kTes = 0x00B333A0, kDataHandler = 0x00B33A98, kIoManager = 0x00B33A10, kExteriorWorld = 0x00B35C24;
constexpr UInt32 kBufferSize = 0x00B051DC;    // the exterior cell buffer's places; the buffer TES +0x3C (0x0043FEA0)
constexpr UInt32 kTesGrid = 0x08, kTesX = 0x20, kTesY = 0x24, kTesInterior = 0x34, kTesBuffer = 0x3C, kTesWorld = 0x74;
constexpr UInt32 kGridSide = 0x0C, kGridPlaces = 0x10;  // GridCellArray: the side, the places {cell, water}, x * side + y
constexpr UInt32 kCellFlags = 0x24, kCellState = 0x26;

using TesFn = void(__thiscall*)(void* tes);
using LoadCellFn = void(__thiscall*)(void* tes, UInt32 gridX, UInt32 gridY, SInt32 cellX, SInt32 cellY);
using GridSetFn = void(__thiscall*)(UInt32 grid, UInt32 x, UInt32 y, UInt32 cell);
using CellAtFn = UInt32(__thiscall*)(UInt32 handler, SInt32 x, SInt32 y, UInt32 world, UInt32 create);
using ManagerFn = bool(__thiscall*)(UInt32 manager);
using WorldFn = void(__thiscall*)(UInt32 world);
using RangeFn = void(__cdecl*)(const gs::Area* area);
using WorldArgFn = void(__thiscall*)(UInt32 world, UInt32 partial);

LogFn g_log = nullptr;
UInt32 g_firstCells = 0;  // 0: off
double g_ticksPerMs = 1.0;
// The main thread's alone, as the counts.
bool g_goesOn = false;     // the rest is being loaded
bool g_spreads = false;    // the running load leaves cells for the next step
UInt32 g_now = 0;          // new cells it still attaches
UInt32 g_later = 0;        // cells it has left
bool g_waits = false;
UInt32 g_steps = 0;
gs::Where g_kept;
gs::Area g_whole;  // the loaded area when the grid last was whole
gs::Counts g_counts;

template <class Fn>
Fn Call(UInt32 address) {
	return reinterpret_cast<Fn>(static_cast<std::uintptr_t>(address));
}

UInt32 At(UInt32 address) {
	return *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(address));
}

UInt8 ByteAt(UInt32 address) {
	return *reinterpret_cast<const UInt8*>(static_cast<std::uintptr_t>(address));
}

gs::Where WhereIs(UInt32 tes) {
	return {static_cast<SInt32>(At(tes + kTesX)), static_cast<SInt32>(At(tes + kTesY)), At(tes + kTesWorld), At(tes + kTesInterior) != 0};
}

bool Attached(UInt32 tes, UInt32 x, UInt32 y) {
	const UInt32 grid = At(tes + kTesGrid);
	const UInt32 cell = At(At(grid + kGridPlaces) + 8 * (At(grid + kGridSide) * x + y));
	return cell != 0 && ByteAt(cell + kCellState) == gs::kStateAttached;
}

UInt32 CellAt(UInt32 tes, SInt32 x, SInt32 y) {
	return Call<CellAtFn>(kCellAt)(At(kDataHandler), x, y, At(tes + kTesWorld), 0);
}

bool Ready(UInt32 tes, UInt32 cell) {
	if (cell == 0 || (ByteAt(cell + kCellFlags) & 1) != 0 || ByteAt(cell + kCellState) != gs::kStateLoaded) {
		return false;
	}
	const UInt32 buffer = At(tes + kTesBuffer), size = At(kBufferSize);
	for (UInt32 i = 0; buffer != 0 && i < size; ++i) {
		if (At(buffer + 4 * i) == cell) {
			return true;
		}
	}
	return false;
}

void __fastcall LoadCell(void* tes, void*, UInt32 gridX, UInt32 gridY, SInt32 cellX, SInt32 cellY) {
	const UInt32 handle = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(tes));
	if (g_spreads && !Attached(handle, gridX, gridY)) {
		if (g_now == 0) {
			if (const UInt32 cell = CellAt(handle, cellX, cellY)) {
				Call<GridSetFn>(kGridSet)(At(handle + kTesGrid), gridX, gridY, cell);
				++g_later;
				return;
			}
		} else {
			--g_now;
		}
	}
	Call<LoadCellFn>(kLoadCell)(tes, gridX, gridY, cellX, cellY);
}

// In place of the player's update's call, every step: what the distant land leaves out.
void __cdecl LoadedRange(const gs::Area* area) {
	if (!g_waits) {
		g_whole = *area;
		Call<RangeFn>(kRange)(area);
		return;
	}
	const gs::Area common = gs::Common(g_whole, *area);
	++g_counts.narrowed;
	Call<RangeFn>(kRange)(&common);
}

bool OwnCall(UInt32 site, UInt32 to) {
	UInt8 call[5] = {0xE8};
	const UInt32 rel = to - (site + 5);
	std::memcpy(call + 1, &rel, 4);
	return Verify(site, call, sizeof(call));
}

bool WriteCall(UInt32 site, const void* to) {
	UInt8 call[5] = {0xE8};
	const UInt32 rel = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(to)) - (site + 5);
	std::memcpy(call + 1, &rel, 4);
	return SafeWrite(site, call, sizeof(call));
}

// The move's load once more, for the cells it left, as the move has it: the loader stands, the collision's adds are
// gathered; then the water.
void LoadRest(UInt32 tes) {
	LARGE_INTEGER t0, t1;
	QueryPerformanceCounter(&t0);
	const UInt32 manager = At(kIoManager), world = At(kExteriorWorld);
	Call<ManagerFn>(kPause)(manager);
	if (world != 0) {
		Call<WorldFn>(kStartAdds)(world);
	}
	g_goesOn = true;
	void* object = reinterpret_cast<void*>(static_cast<std::uintptr_t>(tes));
	Call<TesFn>(kGridLoad)(object);
	g_goesOn = false;
	if (world != 0) {
		Call<WorldArgFn>(kStopAdds)(world, 1);
	}
	Call<TesFn>(kCheckWater)(object);
	Call<TesFn>(kMoveWater)(object);
	Call<void(__cdecl*)()>(kWaterHeights)();
	Call<ManagerFn>(kResume)(manager);
	QueryPerformanceCounter(&t1);
	const double ms = static_cast<double>(t1.QuadPart - t0.QuadPart) / g_ticksPerMs;
	++g_counts.rests;
	g_counts.restMs += ms;
	g_counts.longestMs = ms > g_counts.longestMs ? ms : g_counts.longestMs;
}

void Step() {
	if (!g_waits) {
		return;
	}
	const UInt32 tes = At(kTes);
	const bool there = tes != 0 && At(kDataHandler) != 0 && At(kIoManager) != 0;
	switch (gs::Decide(true, g_kept, there ? WhereIs(tes) : gs::Where{}, there && LoaderIsBusy(), g_steps)) {
	case gs::Next::Wait:
		++g_steps;
		++g_counts.waits;
		return;
	case gs::Next::Load:
		g_waits = false;
		LoadRest(tes);
		return;
	case gs::Next::Drop:
		++g_counts.dropped;
		break;
	case gs::Next::Nothing:
		break;
	}
	g_waits = false;
}

}  // namespace

void GridLoadSpreadBegins(void* object) {
	g_spreads = false;
	if (g_firstCells == 0) {
		return;
	}
	const UInt32 tes = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(object));
	const gs::Where where = WhereIs(tes);
	g_waits = false;  // this load attaches what an earlier one left
	g_counts.loads += g_goesOn ? 0u : 1u;
	if (where.world == 0 || where.interior) {
		return;
	}
	const UInt32 side = At(At(tes + kTesGrid) + kGridSide);
	gs::Plan plan;
	for (UInt32 x = 0; x < side; ++x) {
		for (UInt32 y = 0; y < side; ++y) {
			gs::Place place;
			place.attached = Attached(tes, x, y);
			place.ready = !place.attached &&
			              Ready(tes, CellAt(tes, where.x - static_cast<SInt32>(side >> 1) + static_cast<SInt32>(x), where.y - static_cast<SInt32>(side >> 1) + static_cast<SInt32>(y)));
			plan.See(place);
		}
	}
	g_counts.notReady += plan.allReady || g_goesOn ? 0u : 1u;
	g_later = 0;
	g_now = g_firstCells;
	g_spreads = plan.Left(g_firstCells) != 0;
	g_kept = where;
}

void GridLoadSpreadEnds(void*) {
	if (!g_spreads) {
		return;
	}
	g_spreads = false;
	g_steps = 0;
	g_waits = g_later != 0;
	g_counts.spread += g_waits && !g_goesOn ? 1u : 0u;
	g_counts.cellsLater += g_goesOn ? 0u : g_later;
}

bool GridLoadGoesOn() {
	return g_goesOn;
}

bool GridLoadRestWaits() {
	return g_waits;
}

void InstallGridLoadSpread(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	const UInt32 first = gs::FirstOf(static_cast<int>(GetPrivateProfileIntA("Route", "GridLoadSpread", gs::Shipped(), iniPath)));
	if (first == 0) {
		return;
	}
	if (!OwnCall(kLoadCellCall, kLoadCell) || !OwnCall(kRangeCall, kRange)) {
		log("Route: grid load spread - the call at %08X or %08X is not the game's own; not installed", kLoadCellCall, kRangeCall);
		return;
	}
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	// The distant land's area first: without it a cell left for later stands in a hole.
	if (!AddStepHook(&Step, "the rest of a grid's move", log) || !WriteCall(kRangeCall, reinterpret_cast<const void*>(&LoadedRange)) ||
	    !WriteCall(kLoadCellCall, reinterpret_cast<const void*>(&LoadCell))) {
		log("Route: grid load spread - not installed: no step hook, or a call could not be written");
		return;
	}
	g_log = log;
	g_firstCells = first;
	log("Route: grid load spread (on) - a move of the grid attaches %u of its new cells in its own frame, the others as many at a time at the next steps' starts", first);
}

void LogGridLoadSpreadSummary() {
	if (g_firstCells == 0 || g_counts.loads == 0) {
		return;
	}
	g_log("Route: grid load spread (on) - since the start %llu loads of the grid in play, %llu of them spread: %llu cells attached in later steps in %llu "
	      "rests (%.1f ms in all, the longest %.1f), %llu steps waited for the loader, %llu rests dropped, %llu steps with more distant land; %llu loads with a cell not ready, the game's own way",
	      g_counts.loads, g_counts.spread, g_counts.cellsLater, g_counts.rests, g_counts.restMs, g_counts.longestMs, g_counts.waits, g_counts.dropped,
	      g_counts.narrowed, g_counts.notReady);
}

}  // namespace obng::plugin
