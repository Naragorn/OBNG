#include "CellEvictSplit.h"

#include <windows.h>

#include <intrin.h>

#include <atomic>
#include <cstdint>
#include <cstring>

#include "CellEvictSplitLogic.h"
#include "Memory.h"
#include "StepHooks.h"
#include "engine/world/CellPlaces.h"

namespace obng::plugin {

namespace {

namespace ces = obng::plugin::cell_evict_split;

// All read 2026-12-07 in Oblivion.exe 1.2.416 (the original's bytes through its section table, llvm-objdump) and named
// by tes4decomp (knowledge/background-loading.md, "CellEvictSplit").
constexpr UInt32 kEvictSite = 0x0043FF68;  // TES::AddToExteriorBuffer 0x0043FED0: call TESDataHandler::UnloadCell, ecx = *0x00B33A98
constexpr UInt8 kEvictBytes[] = {0xE8, 0x33, 0x7C, 0x00, 0x00};
constexpr UInt32 kTempSite = 0x00447BC1;  // in UnloadCell: call ProcessLists::RemoveTempEffectsForCell, ecx = 0x00B3BD00, push cell
constexpr UInt8 kTempBytes[] = {0xE8, 0xFA, 0x2C, 0x23, 0x00};
constexpr UInt32 kLoopSite = 0x00447BCC;  // in UnloadCell, after state = 1: call TESObjectCELL::ClearReference3D, ecx = cell
constexpr UInt8 kLoopBytes[] = {0xE8, 0xFF, 0x38, 0x08, 0x00};
constexpr UInt32 kProcessSite = 0x00447BE4;  // in UnloadCell: call TESObjectCELL::ChangeProcessLevel, ecx = cell, push 1
constexpr UInt8 kProcessBytes[] = {0xE8, 0x27, 0x34, 0x08, 0x00};
constexpr UInt32 kLookup = 0x004EFE80;  // TESWorldSpace::GetCellFromCellCoord(x, y): __thiscall(world), RET 8
constexpr UInt8 kLookupBytes[] = {0x8B, 0x44, 0x24, 0x04, 0x3D, 0xFF, 0x7F, 0x00, 0x00};  // mov eax,[esp+4]; cmp eax,7FFFh

constexpr UInt32 kUnload = 0x00447BA0;        // __thiscall(DataHandler, cell), RET 4
constexpr UInt8 kUnloadBytes[] = {0x56, 0x8B, 0x74, 0x24, 0x08};  // push esi; mov esi,[esp+8] (read 2026-12-08)
constexpr UInt32 kProcessLists = 0x00B3BD00;  // the unload's ecx for the temp effects (0x00447BBC: mov ecx,0x00B3BD00)
constexpr UInt32 kCellState = 0x26;           // 1 = unloading (0x00447BC8: mov byte [esi+26h],1)
constexpr UInt32 kTempEffects = 0x0067A8C0;   // __thiscall(ProcessLists, cell), RET 4
constexpr UInt32 kProcessLevel = 0x004CB010;  // __thiscall(cell, bool), RET 4
constexpr UInt32 kOwnerLock = 0x00B35C80;     // TESObjectCELL::CellRefObjectThreadLock (0x004CB4D5)
constexpr UInt32 kOwnerTake = 0x00496EA0;     // __thiscall(lock, object), RET 4
constexpr UInt32 kOwnerGive = 0x00496F50;     // __thiscall(lock, object), RET 4
constexpr UInt32 kPlayer = 0x00B333C4;        // read by 0x004CB4EF at every reference
constexpr UInt32 kSlotSet3D = 0x150;          // TESObjectREFR::Set3D (0x004CB4F9; xOBSE slot 0x54)
constexpr UInt32 kSlotGetNiNode = 0x154;      // GetNiNode (OBVR's GameAddresses.h kActorVtableGetNiNodeOffset)
constexpr UInt32 kCellFlags = 0x24;           // bit 0: interior (0x004C9CF2)
constexpr UInt32 kCellCoords = 0x3C;          // exterior: {x, y} (GetDataX 0x004C9A86 / GetDataY 0x004C9AA6)
constexpr UInt32 kCellReferences = 0x48;      // BSSimpleList {reference, next} (0x004CB4DF)
constexpr UInt32 kCellWorld = 0x50;           // exterior: the worldspace (GetWorldSpace 0x004C9CF8)

using UnloadFn = void(__thiscall*)(void* dataHandler, void* cell);
using CellArgFn = void(__thiscall*)(void* self, void* cell);
using ProcessFn = void(__thiscall*)(void* cell, UInt32 change);
using OwnerFn = void(__thiscall*)(void* lock, void* object);
using Set3DFn = void(__thiscall*)(void* reference, void* node);
using GetNodeFn = void*(__thiscall*)(void* reference);
using LookupFn = void*(__thiscall*)(void* world, SInt32 x, SInt32 y);

LogFn g_log = nullptr;
bool g_on = false;
bool g_watchOn = false;
ces::Mode g_mode = ces::Mode::kOff;

// The split (mode 2): the main thread's alone, but for the other threads' lookup count.
struct HeldCell {
	void* dataHandler;
	UInt32 cell;
	UInt32 world;
	SInt32 x;
	SInt32 y;
	UInt32 steps;
};
void* g_unload = reinterpret_cast<void*>(kUnload);  // the game's unload: its entry's trampoline once the split detours it
HeldCell g_held[ces::kMaxHeld];
UInt32 g_holding = 0;
bool g_busy = false;       // inside a step or an unload of the split's: its own lookups and unloads pass through
DWORD g_lastStepTick = 0;
UInt32 g_frameUsedUs = 0;  // what the split has used since the last update step began
ces::SplitCounts g_split;
// Only the update thread owns the live split, its budget and the cells.
// Worker lookups are diagnostic. They must never follow mutable entries.
struct SplitReport {
	ces::SplitCounts counts;
	UInt32 holding;
};
engine::diagnostics::PublishedWords<SplitReport> g_report;
engine::world::CellPlaces<ces::kMaxHeld> g_places;
std::atomic<UInt32> g_otherThreadLookups{}, g_otherEvictions{};
double g_ticksPerUs = 0.0;
void* g_lookup = nullptr;

// The eviction being timed: its thread's only (the unload runs on the thread that evicts).
bool g_evicting = false;
DWORD g_evictThread = 0;
ces::Eviction g_now;
UInt32 g_actorUs[ces::kMaxActors] = {};
UInt32 g_recorded = 0;
UInt32 g_recordedUs = 0;

// The main loop may start on a different thread from plugin loading.
std::atomic<DWORD> g_mainThread{};
ces::Totals g_totals;
ces::Recent g_recent;
ces::Callers g_callers;
ces::Watch g_watch;
volatile LONG g_otherLookups = 0;
volatile LONG g_otherLast = 0;

LONGLONG Now() {
	LARGE_INTEGER t;
	QueryPerformanceCounter(&t);
	return t.QuadPart;
}

UInt32 UsSince(LONGLONG t0) {
	return static_cast<UInt32>(static_cast<double>(Now() - t0) / g_ticksPerUs);
}

UInt32 At(UInt32 address) {
	return *reinterpret_cast<const UInt32*>(address);
}

bool OnMain() {
	return GetCurrentThreadId() == g_mainThread.load(std::memory_order_relaxed);
}

void SetBusy(bool busy) {
	g_busy = busy;
	g_places.Update(busy, g_holding, g_held);
}

void PublishSplit() {
	g_report.Publish({g_split, g_holding});
}

bool Mine() {
	return g_evicting && GetCurrentThreadId() == g_evictThread;
}

// In place of the unload's call of ClearReference3D 0x004CB4D0: the same walk (OBNG's UnloadRefProbe has run it),
// the eviction's eligible actors timed one by one.
void __fastcall RefLoop(void* cellPointer, void*) {
	const bool mine = Mine();
	const LONGLONG t0 = Now();
	reinterpret_cast<OwnerFn>(kOwnerTake)(reinterpret_cast<void*>(kOwnerLock), cellPointer);
	UInt32 node = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(cellPointer)) + kCellReferences;
	while (node != 0) {
		const UInt32 reference = At(node);
		node = At(node + 4);  // the next first, as the original reads it before the call
		if (reference == 0 || reference == At(kPlayer)) {
			continue;
		}
		void* ref = reinterpret_cast<void*>(reference);
		const UInt32 vtable = At(reference);
		const bool actor = mine && ces::IsActor(*reinterpret_cast<const UInt8*>(reference + 4));
		const bool eligible = actor && reinterpret_cast<GetNodeFn>(At(vtable + kSlotGetNiNode))(ref) != nullptr;
		const LONGLONG ta = eligible ? Now() : 0;
		reinterpret_cast<Set3DFn>(At(vtable + kSlotSet3D))(ref, nullptr);
		if (!eligible) {
			continue;
		}
		const UInt32 us = UsSince(ta);
		++g_now.actors;
		g_now.actorsUs += us;
		g_now.longestActorUs = us > g_now.longestActorUs ? us : g_now.longestActorUs;
		if (g_recorded < ces::kMaxActors) {
			g_actorUs[g_recorded++] = us;
			g_recordedUs += us;
		}
	}
	reinterpret_cast<OwnerFn>(kOwnerGive)(reinterpret_cast<void*>(kOwnerLock), cellPointer);
	const UInt32 us = UsSince(t0);
	if (mine) {
		g_now.loopUs += us;
	} else if (g_mainThread == 0 || GetCurrentThreadId() == g_mainThread) {
		++g_totals.otherLoops;
		g_totals.otherLoopsUs += us;
	}
}

// In place of the unload's call of RemoveTempEffectsForCell 0x0067A8C0.
void __fastcall TempEffects(void* lists, void*, void* cell) {
	const LONGLONG t0 = Now();
	reinterpret_cast<CellArgFn>(kTempEffects)(lists, cell);
	if (Mine()) {
		g_now.tempUs += UsSince(t0);
	}
}

// In place of the unload's call of ChangeProcessLevel 0x004CB010.
void __fastcall ProcessLevel(void* cell, void*, UInt32 change) {
	const LONGLONG t0 = Now();
	reinterpret_cast<ProcessFn>(kProcessLevel)(cell, change);
	if (Mine()) {
		g_now.processUs += UsSince(t0);
	}
}

// ---- the split (mode 2) ----

bool EligibleActor(UInt32 reference) {
	if (reference == 0 || reference == At(kPlayer) || !ces::IsActor(*reinterpret_cast<const UInt8*>(reference + 4))) {
		return false;
	}
	return reinterpret_cast<GetNodeFn>(At(At(reference) + kSlotGetNiNode))(reinterpret_cast<void*>(reference)) != nullptr;
}

// The cell's actors with 3D let go of in the list's order under the cell lock while the frame's budget lasts (with
// `count` only counted). Returns how many are left with 3D. The list is walked anew each time: nothing of it is kept.
UInt32 WalkActors(UInt32 cell, bool count, UInt32* usedUs) {
	UInt32 left = 0;
	reinterpret_cast<OwnerFn>(kOwnerTake)(reinterpret_cast<void*>(kOwnerLock), reinterpret_cast<void*>(cell));
	UInt32 node = cell + kCellReferences;
	while (node != 0) {
		const UInt32 reference = At(node);
		node = At(node + 4);  // the next first, as the game's loop reads it before the call
		if (!EligibleActor(reference)) {
			continue;
		}
		if (count || !ces::MayStartActor(g_frameUsedUs)) {
			++left;
			continue;
		}
		const LONGLONG t0 = Now();
		reinterpret_cast<Set3DFn>(At(At(reference) + kSlotSet3D))(reinterpret_cast<void*>(reference), nullptr);
		const UInt32 us = UsSince(t0);
		g_frameUsedUs += us;
		*usedUs += us;
		++g_split.actorsAhead;
	}
	reinterpret_cast<OwnerFn>(kOwnerGive)(reinterpret_cast<void*>(kOwnerLock), reinterpret_cast<void*>(cell));
	return left;
}

// The game's whole unload of a held cell; the cell may be deleted by it.
void FinishHeld(UInt32 index, ces::End why) {
	const HeldCell held = g_held[index];
	const bool busy = g_busy;
	SetBusy(true);
	g_held[index] = g_held[--g_holding];
	const LONGLONG t0 = Now();
	reinterpret_cast<UnloadFn>(g_unload)(held.dataHandler, reinterpret_cast<void*>(held.cell));
	const UInt32 us = UsSince(t0);
	SetBusy(busy);
	g_frameUsedUs += us;
	g_split.longestFinalUs = us > g_split.longestFinalUs ? us : g_split.longestFinalUs;
	++g_split.ends[static_cast<int>(why)];
	PublishSplit();
}

void FinishAllHeld(ces::End why) {
	while (g_holding != 0) {
		FinishHeld(0, why);
	}
}

// Before every update step: the held cells in their order, each letting go of actors while the frame's budget lasts;
// one that has none left, or has had its frames, gets the game's unload.
void StepHeld() {
	g_frameUsedUs = 0;
	g_lastStepTick = GetTickCount();
	for (UInt32 i = 0; i < g_holding && ces::MayStartActor(g_frameUsedUs);) {
		UInt32 used = 0;
		SetBusy(true);
		const UInt32 left = WalkActors(g_held[i].cell, false, &used);
		SetBusy(false);
		++g_held[i].steps;
		++g_split.steps;
		g_split.longestStepUs = used > g_split.longestStepUs ? used : g_split.longestStepUs;
		if (ces::FinishNow(left, g_held[i].steps)) {
			FinishHeld(i, left == 0 ? ces::End::kDone : ces::End::kMaxSteps);  // the last entry takes this place
			continue;
		}
		++i;
	}
}

// The eviction in mode 2.
void EvictSplit(void* dataHandler, UInt32 cell) {
	++g_split.evictions;
	ces::Arrival arrival;
	arrival.mainThread = true;  // Evict routes only the main loop here.
	arrival.exterior = cell != 0 && (*reinterpret_cast<const UInt8*>(cell + kCellFlags) & 1) == 0;
	arrival.msSinceStep = GetTickCount() - g_lastStepTick;
	arrival.held = g_holding;
	const bool mayLook = arrival.exterior && !g_busy && (At(cell + 8) & 0x20) == 0;  // not a deleted form (0x00447BB0)
	arrival.eligibleActors = mayLook ? WalkActors(cell, true, nullptr) : 0;
	const UInt32 coords = arrival.exterior ? At(cell + kCellCoords) : 0;
	if (!mayLook || coords == 0 || !ces::TakeOver(arrival)) {
		const LONGLONG t0 = Now();
		reinterpret_cast<UnloadFn>(g_unload)(dataHandler, reinterpret_cast<void*>(cell));
		g_frameUsedUs += UsSince(t0);
		return;
	}
	// The unload's head as the game runs it (0x00447BBB - 0x00447BC8), then the first actors.
	SetBusy(true);
	reinterpret_cast<CellArgFn>(kTempEffects)(reinterpret_cast<void*>(kProcessLists), reinterpret_cast<void*>(cell));
	*reinterpret_cast<UInt8*>(cell + kCellState) = 1;
	UInt32 used = 0;
	const UInt32 left = WalkActors(cell, false, &used);
	g_split.longestStepUs = used > g_split.longestStepUs ? used : g_split.longestStepUs;
	if (left == 0) {
		++g_split.atOnce;
		reinterpret_cast<UnloadFn>(g_unload)(dataHandler, reinterpret_cast<void*>(cell));
		SetBusy(false);
		return;
	}
	++g_split.taken;
	g_held[g_holding++] = HeldCell{dataHandler, cell, At(cell + kCellWorld), static_cast<SInt32>(At(coords)), static_cast<SInt32>(At(coords + 4)), 1};
	SetBusy(false);
}

// The game's unload from anywhere but the eviction (a load, a door, the buffers freed), in mode 2: the held cells
// are finished first, so nothing meets a cell half unloaded; a held cell asked for itself has had its unload then.
void __fastcall UnloadEntry(void* dataHandler, void*, void* cellPointer) {
	if (g_places.Available() && OnMain()) {
		const UInt32 cell = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(cellPointer));
		bool wasHeld = false;
		for (UInt32 i = 0; i < g_holding; ++i) {
			wasHeld = wasHeld || g_held[i].cell == cell;
		}
		FinishAllHeld(ces::End::kOtherUnload);
		if (wasHeld) {
			return;
		}
	}
	reinterpret_cast<UnloadFn>(g_unload)(dataHandler, cellPointer);
}

// A lookup of a held cell's place in mode 2: the main thread's finishes that cell first, another thread's is counted.
void SplitLookup(UInt32 world, SInt32 x, SInt32 y) {
	if (!g_places.Available()) return;
	if (!OnMain()) {
		if (g_places.Match({world, x, y})) g_otherThreadLookups.fetch_add(1, std::memory_order_relaxed);
		return;
	}
	for (UInt32 i = 0; i < g_holding; ++i) {
		if (g_held[i].world == world && g_held[i].x == x && g_held[i].y == y) {
			FinishHeld(i, ces::End::kLookup);
			return;
		}
	}
}

void __fastcall Evict(void* dataHandler, void*, void* cellPointer) {
	const UInt32 cell = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(cellPointer));
	if (g_mode == ces::Mode::kSplit) {
		if (!OnMain()) {
			g_otherEvictions.fetch_add(1, std::memory_order_relaxed);
			reinterpret_cast<UnloadFn>(g_unload)(dataHandler, cellPointer);
			return;
		}
		EvictSplit(dataHandler, cell);
		PublishSplit();
		return;
	}
	const bool exterior = cell != 0 && (*reinterpret_cast<const UInt8*>(cell + kCellFlags) & 1) == 0;
	const UInt32 coords = exterior ? At(cell + kCellCoords) : 0;  // read before: the unload may delete the cell
	const UInt32 world = exterior ? At(cell + kCellWorld) : 0;
	g_now = ces::Eviction{};
	g_now.x = coords != 0 ? static_cast<std::int32_t>(At(coords)) : 0;
	g_now.y = coords != 0 ? static_cast<std::int32_t>(At(coords + 4)) : 0;
	g_recorded = 0;
	g_recordedUs = 0;
	g_evictThread = GetCurrentThreadId();
	g_evicting = true;
	const LONGLONG t0 = Now();
	reinterpret_cast<UnloadFn>(kUnload)(dataHandler, cellPointer);
	g_now.unloadUs = UsSince(t0);
	g_evicting = false;
	g_now.plan = ces::PlanSplit(g_actorUs, g_recorded, ces::Less(g_now.unloadUs, g_recordedUs));
	if (g_mainThread != 0 && g_evictThread != g_mainThread) {
		return;  // an eviction off the update step's thread (a loading screen's waits) is not what the split is for
	}
	ces::Add(g_totals, g_now);
	g_recent.Keep(g_now);
	if (g_watchOn && g_now.plan.split && coords != 0) {
		g_watch.Add(world, g_now.x, g_now.y, g_now.plan.steps - 1);
	}
}

// In place of GetCellFromCellCoord: the game's lookup; a split cell's place within its frames counted by caller.
void* __fastcall Lookup(void* world, void*, SInt32 x, SInt32 y) {
	if (g_mode == ces::Mode::kSplit) {
		SplitLookup(static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(world)), x, y);
		return reinterpret_cast<LookupFn>(g_lookup)(world, x, y);
	}
	void* cell = reinterpret_cast<LookupFn>(g_lookup)(world, x, y);
	if (g_watch.Active() == 0 || !g_watch.Match(static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(world)), x, y)) {
		return cell;
	}
	const UInt32 from = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(_ReturnAddress()));
	if (GetCurrentThreadId() == g_mainThread) {
		g_callers.Note(from);
	} else {
		InterlockedIncrement(&g_otherLookups);
		InterlockedExchange(&g_otherLast, static_cast<LONG>(from));
	}
	return cell;
}

void BeforeStep() {
	const DWORD thread = GetCurrentThreadId();
	if (g_mainThread.load(std::memory_order_relaxed) != thread)
		g_mainThread.store(thread, std::memory_order_relaxed);
	if (g_mode == ces::Mode::kSplit) {
		const bool hadWork = g_holding != 0;
		StepHeld();
		if (hadWork) PublishSplit();
		return;
	}
	g_watch.Tick();
}

bool PatchCall(UInt32 site, const UInt8* bytes, const void* target, LogFn log) {
	if (!Verify(site, bytes, 5)) {
		log("Route: cell evict split - the call at %08X is not the game's own; not observed", site);
		return false;
	}
	UInt8 patch[5] = {0xE8};
	const UInt32 rel = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(target)) - (site + 5);
	std::memcpy(patch + 1, &rel, 4);
	return SafeWrite(site, patch, sizeof(patch));
}

}  // namespace

void InstallCellEvictSplit(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	const int value = static_cast<int>(GetPrivateProfileIntA("Route", "CellEvictSplit", 0, iniPath));
	if (ces::ModeOf(value) == ces::Mode::kOff) {
		return;
	}
	g_log = log;
	const bool splitAsked = ces::ModeOf(value) == ces::Mode::kSplit;
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerUs = static_cast<double>(frequency.QuadPart) / 1000000.0;
	const bool sites = Verify(kEvictSite, kEvictBytes, 5) && Verify(kTempSite, kTempBytes, 5) && Verify(kLoopSite, kLoopBytes, 5) &&
	                   Verify(kProcessSite, kProcessBytes, 5);
	if (!sites) {
		log("Route: cell evict split - the unload's calls are not the game's own (another route or plugin on them?); not observed");
		return;
	}
	// The parts inside the unload first, the eviction's call last: nothing is attributed before every part is in.
	if (!PatchCall(kTempSite, kTempBytes, reinterpret_cast<const void*>(&TempEffects), log) ||
	    !PatchCall(kLoopSite, kLoopBytes, reinterpret_cast<const void*>(&RefLoop), log) ||
	    !PatchCall(kProcessSite, kProcessBytes, reinterpret_cast<const void*>(&ProcessLevel), log) ||
	    !PatchCall(kEvictSite, kEvictBytes, reinterpret_cast<const void*>(&Evict), log)) {
		log("Route: cell evict split - a call could not be written; the unload's timing is incomplete");
		return;
	}
	g_on = true;
	g_watchOn = AddStepHook(&BeforeStep, "the cell evict split's lookup watch", log) &&
	            InstallEntryDetour("cell lookup 0x004EFE80", kLookup, kLookupBytes, sizeof(kLookupBytes), reinterpret_cast<const void*>(&Lookup),
	                               &g_lookup, log, DetourRole::Route);
	// The split needs the step, the lookup and every other unload: without one of them it only observes.
	void* unload = nullptr;
	if (splitAsked && g_watchOn &&
	    InstallEntryDetour("TESDataHandler::UnloadCell 0x00447BA0", kUnload, kUnloadBytes, sizeof(kUnloadBytes), reinterpret_cast<const void*>(&UnloadEntry),
	                       &unload, log, DetourRole::Route)) {
		g_unload = unload;
		g_lastStepTick = GetTickCount() - ces::kStepGapMs;  // nothing is held before the first update step
		PublishSplit();
		g_mode = ces::Mode::kSplit;
		log("Route: cell evict split (split) - an evicted exterior cell with %u or more actors with 3D lets go of them over frames, %.1f ms a frame, "
		    "at most %u frames; a lookup of its place or any other unload finishes it at once",
		    ces::kMinActors, static_cast<double>(ces::kStepBudgetUs) / 1000.0, ces::kMaxSteps);
		return;
	}
	g_mode = ces::Mode::kObserve;
	log("Route: cell evict split - observing: the eviction's unload timed by part and by actor, the split planned at %.1f ms a step%s%s",
	    static_cast<double>(ces::kStepBudgetUs) / 1000.0, g_watchOn ? ", lookups of a split cell's place counted" : " (no lookup watch)",
	    splitAsked ? "; the split (2) could not take its step, lookup or unload hook and is off" : "");
}

void LogCellEvictSplitSummary() {
	if (!g_on) {
		return;
	}
	if (g_mode == ces::Mode::kSplit) {
		static std::atomic<UInt32> s_last{};
		SplitReport report;
		if (!g_report.Read(report)) return;
		report.counts.evictions += g_otherEvictions.load(std::memory_order_relaxed);
		report.counts.otherThreadLookups = g_otherThreadLookups.load(std::memory_order_relaxed);
		if (s_last.exchange(report.counts.evictions, std::memory_order_relaxed) == report.counts.evictions) return;
		char text[700];
		ces::FormatSplitRun(report.counts, report.holding, text, sizeof(text));
		g_log("%s (since the start)", text);
		return;
	}
	const ces::Totals totals = g_totals;
	const ces::Recent recent = g_recent;
	const ces::Callers callers = g_callers;
	g_totals = ces::Totals{};
	g_recent = ces::Recent{};
	g_callers = ces::Callers{};
	const UInt32 otherLookups = static_cast<UInt32>(InterlockedExchange(&g_otherLookups, 0));
	const UInt32 otherLast = static_cast<UInt32>(g_otherLast);
	if (totals.evictions == 0 && totals.otherLoops == 0 && callers.Total() == 0 && otherLookups == 0) {
		return;
	}
	char line[640];
	ces::FormatUnloads(totals, line, sizeof(line));
	g_log("%s", line);
	ces::FormatSplits(totals, line, sizeof(line));
	g_log("%s", line);
	if (g_watchOn) {
		ces::FormatLookups(callers, otherLookups, otherLast, line, sizeof(line));
		g_log("%s", line);
	}
	for (UInt32 i = 0; i < recent.count; ++i) {
		ces::FormatEviction(recent.kept[i], line, sizeof(line));
		g_log("%s", line);
	}
	if (recent.dropped != 0) {
		g_log("Route: cell evict split - %u more evictions that would split not listed", recent.dropped);
	}
}

}  // namespace obng::plugin
