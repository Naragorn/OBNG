#include "CellEvictSplit.h"

#include <windows.h>

#include <intrin.h>

#include <cstdint>
#include <cstring>

#include "CellEvictSplitLogic.h"
#include "Memory.h"
#include "StepHooks.h"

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
bool g_splitAsked = false;
double g_ticksPerUs = 0.0;
void* g_lookup = nullptr;

// The eviction being timed: its thread's only (the unload runs on the thread that evicts).
bool g_evicting = false;
DWORD g_evictThread = 0;
ces::Eviction g_now;
UInt32 g_actorUs[ces::kMaxActors] = {};
UInt32 g_recorded = 0;
UInt32 g_recordedUs = 0;

// The main thread's (the update step's); read by the summary's thread between windows. A summary that reads while an
// eviction is added can tear that one eviction's numbers, as in the other routes' summaries.
DWORD g_mainThread = 0;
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

// In place of the buffer's call of the unload: the game's own unload, timed; then its plan.
void __fastcall Evict(void* dataHandler, void*, void* cellPointer) {
	const UInt32 cell = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(cellPointer));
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
	g_mainThread = GetCurrentThreadId();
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
	g_splitAsked = ces::SplitAsked(value);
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
	log("Route: cell evict split - observing: the eviction's unload timed by part and by actor, the split planned at %.1f ms a step%s%s",
	    static_cast<double>(ces::kStepBudgetUs) / 1000.0, g_watchOn ? ", lookups of a split cell's place counted" : " (no lookup watch)",
	    g_splitAsked ? "; the split itself (2) is not built yet, see knowledge/background-loading.md" : "");
}

void LogCellEvictSplitSummary() {
	if (!g_on) {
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
