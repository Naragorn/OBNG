#include "LightAttachSpread.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

#include "GridMovePauseAhead.h"
#include "Memory.h"
#include "StepHooks.h"
#include "engine/loading/PlayGateLogic.h"
#include "engine/world/LightAttachSpreadLogic.h"

namespace obng::plugin {

namespace {

namespace las = obng::engine::world::light_attach_spread;

// Read 2026-12-09 in Oblivion.exe 1.2.416 (objdump): `E8 4C 52 FF FF` at 0x004D641F in TESObjectCELL::AttachToWorld
// (push 1; mov ecx,esi before it) and `E8 E8 51 FF FF` at 0x004D6483 in TESObjectCELL::Detach (push 0) - both
// call TESObjectCELL::AttachLights 0x004CB670, __thiscall(cell, bool), RET 4. A cell: the form id at +0x0C, flags
// +0x24 bit 0 interior (0x004D6488 tests it), the state byte +0x26. TESForm::GetFormByNumericID 0x0046B250.
constexpr UInt32 kAttachLights = 0x004CB670;
constexpr UInt32 kAttachCall = 0x004D641F;
constexpr UInt32 kDetachCall = 0x004D6483;
constexpr UInt32 kFormById = 0x0046B250;
constexpr UInt32 kFormId = 0x0C, kCellFlags = 0x24, kCellState = 0x26;

using AttachLightsFn = void(__thiscall*)(void* cell, UInt32 attach);
using FormByIdFn = void*(__cdecl*)(UInt32 id);

LogFn g_log = nullptr;
bool g_on = false;
DWORD g_mainThread = 0;
las::Queue g_queue;  // the main thread's alone, as everything below but the counts
obng::engine::loading::play_gate::Gate g_gate;
UInt32 g_framesSinceKeep = 0, g_framesStood = 0;
double g_ticksPerMs = 1.0;
LARGE_INTEGER g_waitingSince = {};
SRWLOCK g_lock = SRWLOCK_INIT;
las::Counts g_counts;

double NowMs() {
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	return static_cast<double>(now.QuadPart) / g_ticksPerMs;
}

void Original(void* cell, UInt32 attach) {
	reinterpret_cast<AttachLightsFn>(static_cast<std::uintptr_t>(kAttachLights))(cell, attach);
}

template <class Change>
void Count(Change change) {
	AcquireSRWLockExclusive(&g_lock);
	change(g_counts);
	ReleaseSRWLockExclusive(&g_lock);
}

// In place of AttachToWorld's call: in play an exterior cell's lights are kept for a later frame.
void __fastcall AtAttach(void* cell, void*, UInt32 attach) {
	const UInt8* bytes = static_cast<const UInt8*>(cell);
	const bool mine = g_mainThread != 0 && GetCurrentThreadId() == g_mainThread && g_gate.InPlay(NowMs()) && (bytes[kCellFlags] & 1) == 0;
	las::Kept kept;
	kept.cell = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(cell));
	std::memcpy(&kept.formId, bytes + kFormId, sizeof(kept.formId));
	std::memcpy(&kept.vtable, bytes, sizeof(kept.vtable));
	if (!mine || kept.formId == 0) {
		Count([](las::Counts& c) { ++c.atOnce; });
		Original(cell, attach);
		return;
	}
	const bool wasEmpty = g_queue.Waiting() == 0;
	if (!g_queue.Keep(kept)) {
		Count([](las::Counts& c) { ++c.noRoom; });
		Original(cell, attach);
		return;
	}
	if (wasEmpty) {
		QueryPerformanceCounter(&g_waitingSince);
	}
	g_framesSinceKeep = 0;
	Count([](las::Counts& c) { ++c.kept; });
}

// In place of Detach's call: a kept cell is taken out, then the game's own removal.
void __fastcall AtDetach(void* cell, void*, UInt32 attach) {
	if (g_mainThread != 0 && GetCurrentThreadId() == g_mainThread && g_queue.Remove(static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(cell)))) {
		Count([](las::Counts& c) { ++c.detached; });
	}
	Original(cell, attach);
}

// Each frame on the main thread: the kept cells' lights under the frame's budget.
void Step() {
	if (g_mainThread == 0) {
		g_mainThread = GetCurrentThreadId();
	}
	g_gate.Step(NowMs());
	if (g_queue.Waiting() == 0) {
		g_framesStood = 0;
		return;
	}
	++g_framesSinceKeep;
	const bool moveNear = GridMoveIsNear();
	if (!las::MayRun(g_framesSinceKeep, moveNear, g_framesStood)) {
		if (moveNear && g_framesSinceKeep >= las::kSettleFrames) {
			++g_framesStood;
			Count([](las::Counts& c) { ++c.framesStood; });
		}
		return;
	}
	g_framesStood = 0;
	double spent = 0.0;
	las::Kept kept;
	while (spent < las::kBudgetMs && g_queue.Next(kept)) {
		UInt8* cell = reinterpret_cast<UInt8*>(static_cast<std::uintptr_t>(kept.cell));
		UInt32 vtable = 0;
		const bool there = reinterpret_cast<FormByIdFn>(static_cast<std::uintptr_t>(kFormById))(kept.formId) == cell
		                   && (std::memcpy(&vtable, cell, sizeof(vtable)), vtable == kept.vtable) && las::StateAttachingOrAttached(cell[kCellState]);
		if (!there) {
			Count([](las::Counts& c) { ++c.gone; });
			continue;
		}
		const double t0 = NowMs();
		Original(cell, 1);
		const double ms = NowMs() - t0;
		spent += ms;
		Count([ms](las::Counts& c) {
			++c.later;
			c.longestCellMs = ms > c.longestCellMs ? ms : c.longestCellMs;
		});
	}
	if (g_queue.Waiting() == 0) {
		LARGE_INTEGER now;
		QueryPerformanceCounter(&now);
		const double waited = static_cast<double>(now.QuadPart - g_waitingSince.QuadPart) / g_ticksPerMs;
		Count([waited](las::Counts& c) { c.longestWaitMs = waited > c.longestWaitMs ? waited : c.longestWaitMs; });
	}
}

bool PatchCall(UInt32 site, const void* mine, LogFn log) {
	UInt8 call[5] = {0xE8}, patch[5] = {0xE8};
	const UInt32 toOriginal = kAttachLights - (site + 5);
	const UInt32 toMine = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(mine)) - (site + 5);
	std::memcpy(call + 1, &toOriginal, 4);
	std::memcpy(patch + 1, &toMine, 4);
	if (std::memcmp(reinterpret_cast<const void*>(static_cast<std::uintptr_t>(site)), call, sizeof(call)) != 0) {
		log("Route: light attach spread - the call at %08X is not the game's own; not installed", site);
		return false;
	}
	return SafeWrite(site, patch, sizeof(patch));
}

}  // namespace

void InstallLightAttachSpread(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	g_log = log;
	if (GetPrivateProfileIntA("Route", "LightAttachSpread", 0, iniPath) != 2) {
		return;
	}
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	if (!AddStepHook(&Step, "the kept cells' lights", log)) {
		log("Route: light attach spread - not installed: no step hook");
		return;
	}
	// The detach's site first: a cell is never kept without its way out.
	g_on = PatchCall(kDetachCall, reinterpret_cast<const void*>(&AtDetach), log) && PatchCall(kAttachCall, reinterpret_cast<const void*>(&AtAttach), log);
	log(g_on ? "Route: light attach spread (on) - an exterior cell's lights are added from the second frame after its attach on, %.1f ms a frame"
	         : "Route: light attach spread - not installed",
	    las::kBudgetMs);
}

void LogLightAttachSpreadSummary() {
	if (!g_on || g_log == nullptr) {
		return;
	}
	AcquireSRWLockExclusive(&g_lock);
	const las::Counts c = g_counts;
	ReleaseSRWLockExclusive(&g_lock);
	if (c.kept == 0) {
		return;
	}
	g_log("Route: light attach spread (on) - since the start %llu cells' lights kept for later frames (%llu run then, %llu detached before their turn, "
	      "%llu gone by then), %llu added at once (a load, an interior, another thread), %llu the game's way for want of room; the longest cell %.2f ms, "
	      "the longest time from the first kept cell to an empty row %.0f ms; %llu frames stood still for a grid's move",
	      c.kept, c.later, c.detached, c.gone, c.atOnce, c.noRoom, c.longestCellMs, c.longestWaitMs, c.framesStood);
}

}  // namespace obng::plugin
