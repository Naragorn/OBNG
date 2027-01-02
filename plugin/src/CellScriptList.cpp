#include "CellScriptList.h"

#include <windows.h>

#include <intrin.h>
#include <memory>

#include "CellListAhead.h"
#include "CellListFar.h"
#include "EntryDetour.h"
#include "FurnitureList.h"
#include "ReferenceTeardown.h"
#include "StepHooks.h"
#include "engine/scene/CellAnimListLogic.h"
#include "engine/scene/ReferenceAnimRateLogic.h"

namespace obng::plugin {

namespace {

namespace lists = obng::engine::scene::cell_anim_list;

// Read 2026-12-27 in the instructions of 0x004CB8C0..0x004CB972 and 0x004D7190..0x004D7234 and in tes4decomp
// TESObjectCELL.cpp / TESObjectREFR.cpp, which agree.
constexpr UInt32 kLoop = 0x004CB8C0;       // thiscall(cell, ignore3D, ignoreActors), al: stop, RET 8
constexpr UInt8 kLoopBytes[] = {0x83, 0xEC, 0x08, 0x55, 0x8B, 0xE9};  // sub esp,8; push ebp; mov ebp,ecx
constexpr UInt32 kCellLock = 0x00B35C80;   // the lock over a cell's reference list
constexpr UInt32 kLockEnter = 0x00496EA0;  // thiscall(lock, cell)
constexpr UInt32 kLockLeave = 0x00496F50;  // thiscall(lock, cell)
constexpr UInt32 kCellList = 0x48;         // the list's first place: the item, then the next place at +4
constexpr UInt32 kPlayer = 0x00B333C4;
constexpr UInt32 kParentCell = 0x006ECC80;  // thiscall(player): its cell; a script that moves the player ends the loop
constexpr UInt32 kRunScript = 0x004D7190;   // thiscall(reference), al: the cell's list may have changed
constexpr UInt32 kGetScript = 0x0041E900;   // thiscall(extra data): the script, or null
constexpr UInt32 kRefFlags = 0x08;          // bit 11: disabled
constexpr UInt32 kRefParentCell = 0x40;
constexpr UInt32 kRefExtra = 0x44;
constexpr UInt32 kSlotGet3D = 0x154;
constexpr UInt32 kSlotBase = 0x170;         // the base object
constexpr UInt32 kFormType = 0x04;          // byte
constexpr UInt8 kContainer = 0x17, kNpc = 0x23, kCreature = 0x24;  // the types whose inventory RunScript looks through
constexpr UInt32 kClockMs = 0x00B33EA0;     // TimeInfo's clockMs, moves once a frame (knowledge/frame-clock.md)

using LoopFn = bool(__fastcall*)(UInt32 cell, void* edx, UInt32 ignore3D, UInt32 ignoreActors);
using LockFn = void(__thiscall*)(UInt32 lock, UInt32 cell);
using TestFn = bool(__thiscall*)(UInt32 self);
using GetFn = UInt32(__thiscall*)(UInt32 self);

void* g_original = nullptr;
LogFn g_log = nullptr;
std::unique_ptr<lists::Lists> g_lists;
obng::engine::scene::reference_anim_rate::Clock g_clock;
UInt32 g_every = 1;
volatile DWORD g_thread = 0;  // the main thread, noted at each update step
bool g_serving = false;       // a loop runs here: one that a script starts inside it is the game's
bool g_check = false;
bool g_alternate = false;
volatile LONG g_onNow = 1;
unsigned __int64 g_ticks = 0, g_summaryTsc = 0, g_firstFrame = 0, g_stopped = 0, g_checked = 0, g_missed = 0;
LARGE_INTEGER g_summaryQpc{};

UInt32 Dword(UInt32 address) { return *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(address)); }
template <typename Fn>
Fn At(UInt32 address) { return reinterpret_cast<Fn>(static_cast<std::uintptr_t>(address)); }
UInt32 CallSlot(UInt32 reference, UInt32 slot) { return At<GetFn>(Dword(Dword(reference) + slot))(reference); }
UInt32 PlayerCell() { return At<GetFn>(kParentCell)(Dword(kPlayer)); }

UInt8 TypeOf(UInt32 reference) { return *reinterpret_cast<const UInt8*>(static_cast<std::uintptr_t>(CallSlot(reference, kSlotBase) + kFormType)); }

// Whether RunScript can find anything to do for the reference, whose base object is of this type.
bool HasSomethingToRun(UInt32 reference, UInt8 type) {
	return type == kContainer || type == kNpc || type == kCreature || At<GetFn>(kGetScript)(reference + kRefExtra) != 0;
}

// The loop's body for one reference; true: the loop ends here.
bool RunOne(UInt32 reference, UInt32 playerCell) {
	if (CallSlot(reference, kSlotGet3D) == 0 && ((Dword(reference + kRefFlags) >> 11) & 1) == 0) { return false; }
	return At<TestFn>(kRunScript)(reference) || PlayerCell() != playerCell;
}

bool Walk(UInt32 cell, UInt32 playerCell) {
	UInt32 index = 0;
	FurnitureWalkBegins(cell, {Dword(cell + kCellList), Dword(cell + kCellList + 4)});
	for (UInt32 place = cell + kCellList; place != 0;) {
		CellListAheadAt(index++, place, obng::engine::scene::cell_list_ahead::For::Script);
		const UInt32 reference = Dword(place);
		place = Dword(place + 4);
		if (reference == 0) { continue; }
		++g_lists->counts.walked;
		const UInt8 type = TypeOf(reference);
		if (type == engine::world::furniture_list::kFurniture) { FurnitureSeen(reference, Dword(reference + kRefParentCell)); }
		if (!HasSomethingToRun(reference, type)) { continue; }
		g_lists->Note(reference, Dword(reference + kRefParentCell), false);  // before its script, which may destroy it
		if (RunOne(reference, playerCell)) {
			g_lists->Abort();
			FurnitureWalkEnds(false);
			return true;
		}
	}
	g_lists->End();
	FurnitureWalkEnds(true);
	return false;
}

bool RunNoted(UInt32 playerCell) {
	const std::uint32_t n = g_lists->Size();
	for (std::uint32_t i = 0; i < n; ++i) {
		const lists::Noted noted = g_lists->At(i);
		if (noted.reference == 0) { continue; }
		if (Dword(noted.reference + kRefParentCell) != noted.parent) {
			g_lists->Moved();
			continue;
		}
		++g_lists->counts.listed;
		if (RunOne(noted.reference, playerCell)) {
			g_lists->Moved();  // the cell's list may be another one now
			return true;
		}
	}
	return false;
}

// CellScriptListCheck: what the whole list has to run and the short one does not hold.
void CheckNoted(UInt32 cell) {
	const std::uint32_t n = g_lists->Size();
	for (UInt32 place = cell + kCellList; place != 0; place = Dword(place + 4)) {
		const UInt32 reference = Dword(place);
		if (reference == 0 || !HasSomethingToRun(reference, TypeOf(reference))) { continue; }
		++g_checked;
		bool held = false;
		for (std::uint32_t i = 0; i < n && !held; ++i) { held = g_lists->At(i).reference == reference; }
		g_missed += held ? 0u : 1u;
	}
}

bool Serve(UInt32 cell) {
	const auto original = reinterpret_cast<LoopFn>(g_original);
	At<LockFn>(kLockEnter)(kCellLock, cell);
	const UInt32 playerCell = PlayerCell();
	const lists::Head head{Dword(cell + kCellList), Dword(cell + kCellList + 4)};
	const lists::Serve serve = g_lists->Begin(cell, head, g_clock.frame, g_onNow != 0 ? CellListEvery(cell, g_every) : 1);
	bool stop = false;
	if (serve == lists::Serve::Walk) {
		stop = Walk(cell, playerCell);
	} else if (serve == lists::Serve::List) {
		if (g_check) { CheckNoted(cell); }
		stop = RunNoted(playerCell);
	}
	At<LockFn>(kLockLeave)(kCellLock, cell);
	return serve == lists::Serve::Game ? original(cell, nullptr, 0, 0) : stop;
}

bool __fastcall Loop(UInt32 cell, void*, UInt32 ignore3D, UInt32 ignoreActors) {
	if ((ignore3D & 0xFF) != 0 || (ignoreActors & 0xFF) != 0 || g_serving || GetCurrentThreadId() != g_thread) {
		return reinterpret_cast<LoopFn>(g_original)(cell, nullptr, ignore3D, ignoreActors);
	}
	g_clock.See(Dword(kClockMs));
	const unsigned __int64 t0 = __rdtsc();
	g_serving = true;
	const bool stop = Serve(cell);
	g_serving = false;
	g_stopped += stop ? 1u : 0u;
	g_ticks += __rdtsc() - t0;
	return stop;
}

void Gone(UInt32 reference) { g_lists->Forget(reference); }
void NoteThread() { g_thread = GetCurrentThreadId(); }

}  // namespace

void InstallCellScriptList(const char* iniPath, LogFn log) {
	const UINT every = GetPrivateProfileIntA("Route", "CellScriptList", 0, iniPath);
	if (g_lists != nullptr || every <= 1) { return; }
	g_log = log;
	g_every = every > 64 ? 64 : every;
	g_check = GetPrivateProfileIntA("Route", "CellScriptListCheck", 0, iniPath) != 0;
	g_alternate = GetPrivateProfileIntA("Route", "CellScriptListAlternate", 0, iniPath) != 0;
	g_lists = std::make_unique<lists::Lists>();
	// The end of every reference first: without it a list could call one that is gone.
	if (!AddReferenceTeardownHook(&Gone, "the cell script lists", log)) {
		g_lists.reset();
		return;
	}
	if (!AddStepHook(&NoteThread, "cell script lists: the main thread", log)) { return; }
	if (!InstallEntryDetour("TESObjectCELL::RunScripts 0x004CB8C0", kLoop, kLoopBytes, sizeof(kLoopBytes), reinterpret_cast<const void*>(&Loop), &g_original,
	                        log, DetourRole::Route)) {
		return;  // the hooks stay and find empty lists
	}
	g_summaryTsc = __rdtsc();
	QueryPerformanceCounter(&g_summaryQpc);
	log("Route: cell script lists - each cell's references looked through in one frame of %u, the ones with something to run kept for the others%s%s", g_every,
	    g_check ? "; checked" : "", g_alternate ? "; alternating: only in every second summary window" : "");
}

void LogCellScriptListSummary() {
	if (g_original == nullptr) { return; }
	const lists::Counts c = g_lists->Take();
	const unsigned __int64 ticks = g_ticks, tsc = __rdtsc(), frames = g_clock.frame - g_firstFrame;
	g_ticks = 0, g_firstFrame = g_clock.frame;
	LARGE_INTEGER qpc{}, frequency{};
	QueryPerformanceCounter(&qpc);
	QueryPerformanceFrequency(&frequency);
	const double ms = 1000.0 * static_cast<double>(qpc.QuadPart - g_summaryQpc.QuadPart) / static_cast<double>(frequency.QuadPart);
	const double perMs = ms > 0.0 ? static_cast<double>(tsc - g_summaryTsc) / ms : 0.0;
	g_summaryTsc = tsc, g_summaryQpc = qpc;
	g_log("Route: cell script lists (every %u., %s in this window) - %llu frames, %.3f ms a frame in the cells' loops; cells: %llu from their list, %llu by "
	      "the game; walked %llu on their turn, %llu for a new head, %llu for a move, %llu unknown; references: %llu walked, %llu from lists, %llu noted ones "
	      "destroyed; %llu loops ended by a script; checked %llu, missed %llu",
	      g_every, g_onNow != 0 ? "on" : "off", frames, perMs > 0.0 && frames != 0 ? static_cast<double>(ticks) / perMs / static_cast<double>(frames) : 0.0,
	      c.lists, c.game, c.turn, c.head, c.moved, c.first, c.walked, c.listed, c.forgotten, g_stopped, g_checked, g_missed);
	g_stopped = g_checked = g_missed = 0;
	if (g_alternate) { InterlockedExchange(&g_onNow, g_onNow != 0 ? 0 : 1); }
}

}  // namespace obng::plugin
