#include "CellAnimList.h"

#include <windows.h>

#include <intrin.h>
#include <memory>

#include "CellListAhead.h"
#include "CellListFar.h"
#include "EntryDetour.h"
#include "ReferenceAnimRate.h"
#include "ReferenceTeardown.h"
#include "engine/scene/CellAnimListLogic.h"
#include "engine/scene/ReferenceAnimRateLogic.h"

namespace obng::plugin {

namespace {

namespace lists = obng::engine::scene::cell_anim_list;

// Read 2026-12-27 in the instructions of 0x004CCC50..0x004CCCBC and in tes4decomp TESObjectCELL.cpp, which agree.
constexpr UInt32 kLoop = 0x004CCC50;       // thiscall(cell), no argument, RET
constexpr UInt8 kLoopBytes[] = {0x53, 0x8B, 0xD9, 0x53, 0xB9, 0x80, 0x5C, 0xB3, 0x00};  // push ebx; mov ebx,ecx; push ebx; mov ecx,00B35C80h
constexpr UInt32 kCellLock = 0x00B35C80;   // the lock over a cell's reference list
constexpr UInt32 kLockEnter = 0x00496EA0;  // thiscall(lock, cell)
constexpr UInt32 kLockLeave = 0x00496F50;  // thiscall(lock, cell)
constexpr UInt32 kCellState = 0x26;        // byte; 6: attached, the only state the loop runs in
constexpr UInt8 kAttached = 6;
constexpr UInt32 kCellList = 0x48;         // the list's first place: the item, then the next place at +4
constexpr UInt32 kSaveLoad = 0x00B33B00;
constexpr UInt32 kIsLoading = 0x0045A500;  // thiscall(*kSaveLoad): al, whether a save is being loaded by this thread or another
constexpr UInt32 kSlotIsActor = 0x190;     // vtable slots of a reference
constexpr UInt32 kSlotUpdateAnimation = 0x160;
constexpr UInt32 kActorProcessed = 0x78;   // byte of an actor, bProcessMe (a console switch); 0: the loop leaves the actor out unless a save is loading
constexpr UInt32 kRefParentCell = 0x40;
constexpr UInt32 kClockMs = 0x00B33EA0;    // TimeInfo's clockMs, moves once a frame (knowledge/frame-clock.md)

using LoopFn = void(__fastcall*)(UInt32 cell, void* edx);
using LockFn = void(__thiscall*)(UInt32 lock, UInt32 cell);
using TestFn = bool(__thiscall*)(UInt32 self);
using UpdateFn = void(__thiscall*)(UInt32 self);

void* g_original = nullptr;
LogFn g_log = nullptr;
std::unique_ptr<lists::Lists> g_lists;
obng::engine::scene::reference_anim_rate::Clock g_clock;
UInt32 g_every = 1;
DWORD g_thread = 0;  // the thread of the first call: the only one served here
bool g_alternate = false;
volatile LONG g_onNow = 1;
unsigned __int64 g_ticks = 0, g_summaryTsc = 0;
unsigned __int64 g_firstFrame = 0;
LARGE_INTEGER g_summaryQpc{};

UInt32 Dword(UInt32 address) { return *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(address)); }
UInt8 Byte(UInt32 address) { return *reinterpret_cast<const UInt8*>(static_cast<std::uintptr_t>(address)); }
template <typename Fn>
Fn At(UInt32 address) { return reinterpret_cast<Fn>(static_cast<std::uintptr_t>(address)); }

void CallUpdate(UInt32 reference) { At<UpdateFn>(Dword(Dword(reference) + kSlotUpdateAnimation))(reference); }

// The game's loop over the whole list, noting what needs a call every frame while its data is warm.
void Walk(UInt32 cell) {
	UInt32 index = 0;
	for (UInt32 place = cell + kCellList; place != 0;) {
		CellListAheadAt(index++, place, obng::engine::scene::cell_list_ahead::For::Animation);
		const UInt32 reference = Dword(place);
		place = Dword(place + 4);
		if (reference == 0) { continue; }
		++g_lists->counts.walked;
		const bool actor = At<TestFn>(Dword(Dword(reference) + kSlotIsActor))(reference);
		if (actor && Byte(reference + kActorProcessed) == 0) {
			g_lists->Note(reference, Dword(reference + kRefParentCell), true);
			continue;
		}
		CallUpdate(reference);
		if (actor || ReferenceNeedsEveryFrame(reference)) { g_lists->Note(reference, Dword(reference + kRefParentCell), actor); }
	}
	g_lists->End();
}

void CallNoted() {
	const std::uint32_t n = g_lists->Size();
	for (std::uint32_t i = 0; i < n; ++i) {
		const lists::Noted noted = g_lists->At(i);
		if (noted.reference == 0) { continue; }
		if (Dword(noted.reference + kRefParentCell) != noted.parent) {
			g_lists->Moved();
			continue;
		}
		++g_lists->counts.listed;
		if (!noted.actor || Byte(noted.reference + kActorProcessed) != 0) { CallUpdate(noted.reference); }
	}
}

void Serve(UInt32 cell) {
	const auto original = reinterpret_cast<LoopFn>(g_original);
	if (Byte(cell + kCellState) != kAttached || Dword(kSaveLoad) == 0 || At<TestFn>(kIsLoading)(Dword(kSaveLoad))) {
		original(cell, nullptr);
		return;
	}
	At<LockFn>(kLockEnter)(kCellLock, cell);
	const lists::Head head{Dword(cell + kCellList), Dword(cell + kCellList + 4)};
	const lists::Serve serve = g_lists->Begin(cell, head, g_clock.frame, g_onNow != 0 ? CellListEvery(cell, g_every) : 1);
	if (serve == lists::Serve::Walk) {
		Walk(cell);
	} else if (serve == lists::Serve::List) {
		CallNoted();
	}
	At<LockFn>(kLockLeave)(kCellLock, cell);
	if (serve == lists::Serve::Game) { original(cell, nullptr); }
}

void __fastcall Loop(UInt32 cell, void*) {
	const DWORD thread = GetCurrentThreadId();
	if (g_thread == 0) { g_thread = thread; }
	if (thread != g_thread) {
		reinterpret_cast<LoopFn>(g_original)(cell, nullptr);
		return;
	}
	g_clock.See(Dword(kClockMs));
	const unsigned __int64 t0 = __rdtsc();
	Serve(cell);
	g_ticks += __rdtsc() - t0;
}

void Gone(UInt32 reference) { g_lists->Forget(reference); }

}  // namespace

void InstallCellAnimList(const char* iniPath, LogFn log) {
	if (g_lists != nullptr || GetPrivateProfileIntA("Route", "CellAnimList", 0, iniPath) == 0) { return; }
	const UINT every = GetPrivateProfileIntA("Route", "ReferenceAnimEvery", 1, iniPath);
	if (every <= 1) {
		log("Route: cell animation lists - off, they need [Route] ReferenceAnimEvery above 1");
		return;
	}
	g_log = log;
	g_every = every > 64 ? 64 : every;
	g_alternate = GetPrivateProfileIntA("Route", "CellAnimListAlternate", 0, iniPath) != 0;
	g_lists = std::make_unique<lists::Lists>();
	// The end of every reference first: without it a list could call one that is gone.
	if (!AddReferenceTeardownHook(&Gone, "the cell animation lists", log)) {
		g_lists.reset();
		return;
	}
	if (!InstallEntryDetour("TESObjectCELL::RunAnimations 0x004CCC50", kLoop, kLoopBytes, sizeof(kLoopBytes), reinterpret_cast<const void*>(&Loop),
	                        &g_original, log, DetourRole::Route)) {
		return;  // the hook stays and finds empty lists
	}
	g_summaryTsc = __rdtsc();
	QueryPerformanceCounter(&g_summaryQpc);
	log("Route: cell animation lists - each cell's references walked in one frame of %u, the ones with something to animate called in the others%s", g_every,
	    g_alternate ? "; alternating: only in every second summary window" : "");
}

void LogCellAnimListSummary() {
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
	g_log("Route: cell animation lists (every %u., %s in this window) - %llu frames, %.3f ms a frame in the cells' loops; cells: %llu from their list, "
	      "%llu by the game; walked %llu on their turn, %llu for a new head, %llu for a move, %llu unknown; references: %llu walked, %llu from lists, "
	      "%llu noted ones destroyed",
	      g_every, g_onNow != 0 ? "on" : "off", frames, perMs > 0.0 && frames != 0 ? static_cast<double>(ticks) / perMs / static_cast<double>(frames) : 0.0,
	      c.lists, c.game, c.turn, c.head, c.moved, c.first, c.walked, c.listed, c.forgotten);
	if (g_alternate) { InterlockedExchange(&g_onNow, g_onNow != 0 ? 0 : 1); }
}

}  // namespace obng::plugin
