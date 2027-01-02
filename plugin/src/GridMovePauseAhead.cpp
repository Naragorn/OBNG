#include "GridMovePauseAhead.h"

#include <windows.h>

#include <intrin.h>

#include <cmath>
#include <cstdint>
#include <cstring>

#include "engine/loading/GridMovePauseLogic.h"

namespace obng::plugin {

namespace {

namespace gmp = obng::engine::loading::grid_move_pause;

// Read 2026-12-09 in Oblivion.exe 1.2.416 (objdump; tes4decomp TES.cpp:2046, IOManager.cpp:882):
//   TES::UpdateCurrentGridCell 0x00444FB0: sub esp,0x10; push ebx; push ebp (five bytes); ESI = the TES; the data
//     handler [0x00B33A98]; iCurrentGridX [esi+0x20], iCurrentGridY [esi+0x24] against 0x7FFFFFFF; the position's
//     x and y through fistp; uGridsToLoad [0x00B06A2C] against 3; RET 8 (0x004451F9); its pause call at 0x0044522E
//     with ECX = [0x00B33A10]. Its six call sites and the one that is held: GridMovePauseLogic.h.
//   BSTaskManager::Pause 0x004322B0, __thiscall(manager) -> bool: push ebp; mov ebp,ecx; lea eax,[ebp+0x20] (six
//     bytes); InterlockedIncrement of [manager+0x20] (the pause count), at 1 it waits for every thread.
//   BSTaskManager::Resume 0x00432350, __thiscall(manager) -> bool.
constexpr UInt32 kUpdateGrid = 0x00444FB0;
constexpr UInt8 kUpdateGridBytes[] = {0x83, 0xEC, 0x10, 0x53, 0x55};
constexpr UInt32 kPause = 0x004322B0;
constexpr UInt8 kPauseBytes[] = {0x55, 0x8B, 0xE9, 0x8D, 0x45, 0x20};
constexpr UInt32 kResume = 0x00432350;
constexpr UInt32 kQueuedCells = 0x004BDDA0, kCellLoader = 0x00B35B90;  // ExteriorCellLoader::QueuedCellCount, __thiscall(loader) (0x0044520D)
constexpr UInt32 kIoManager = 0x00B33A10, kDataHandler = 0x00B33A98, kGridsToLoad = 0x00B06A2C;
constexpr UInt32 kGridX = 0x20, kGridY = 0x24, kPauseCount = 0x20;
//   The manager's threads: their number [manager+0x24], their pointers [manager+0x28] (0x004322DE, 0x004322E4); a
//     thread's pause semaphore: its handle [thread+0x20], waited on without a timeout at 0x00432314 - the thread
//     holds it while it runs a task (BSTaskManagerThread::ThreadUpdate, tes4decomp IOManager.cpp:57).
constexpr UInt32 kThreadCount = 0x24, kThreads = 0x28, kThreadPauseHandle = 0x20;

using UpdateGridFn = SInt32(__thiscall*)(void* tes, const float* position, UInt32 allowPartial);
using PauseFn = bool(__thiscall*)(void* manager);

LogFn g_log = nullptr;
bool g_on = false;
bool g_waitCells = false;  // [Route] GridMoveWaitCells=1
void* g_originalUpdateGrid = nullptr;
void* g_originalPause = nullptr;
volatile DWORD g_mainThread = 0;

CRITICAL_SECTION g_cs;  // the state, and the helper's resume of a pause nobody took
gmp::State g_state = gmp::State::Idle;
bool g_helperPaused = false;  // what the game's pause answered the helper
HANDLE g_request = nullptr, g_acquired = nullptr, g_consumed = nullptr;
void* g_manager = nullptr;  // the IO manager the helper pauses

// The main thread's alone.
float g_before[3] = {};  // the last position from before a crossing
float g_last[2] = {};    // the last update's position
bool g_haveLast = false;
volatile LONG g_near = 0;
bool g_haveBefore = false;
UInt32 g_framesHeld = 0;
bool g_waitsForCells = false;
unsigned long long g_cellWaits = 0, g_cellWaitFrames = 0, g_cellWaitsCut = 0;  // moves that waited for their cells, and those the line ended
SInt32 g_farthestBeyond = 0;
LARGE_INTEGER g_requestedAt = {};

// Counts, under the lock.
bool g_asking = true;
UInt32 g_orphansInARow = 0;
unsigned long long g_requests = 0, g_takenByMove = 0, g_takenByOther = 0, g_orphans = 0, g_waited = 0, g_framesHeldSum = 0, g_ownWay = 0;
unsigned long long g_otherCallers = 0, g_otherCallersBusy = 0;  // moves of a travel, a door, a load; of them those the rule before 2026-12-20 held
unsigned long long g_frameUpdates = 0;  // calls from the loop's own site: 0 in a long session says another plugin holds the entry
double g_waitedMs = 0.0, g_longestWaitMs = 0.0, g_aheadMs = 0.0, g_ticksPerMs = 1.0;

// Whether an IO thread is in a task now: its pause semaphore is not to be had at once. One that is had is given
// straight back (the thread, should it ask in between, waits for it as it waits for a pause).
bool LoaderBusy(const UInt8* manager) {
	UInt32 count, threads;
	std::memcpy(&count, manager + kThreadCount, sizeof(count));
	std::memcpy(&threads, manager + kThreads, sizeof(threads));
	for (UInt32 i = 0; threads != 0 && i < count && i < 16; ++i) {
		const UInt8* thread = *reinterpret_cast<const UInt8* const*>(static_cast<std::uintptr_t>(threads + 4 * i));
		const HANDLE pause = thread != nullptr ? *reinterpret_cast<const HANDLE*>(thread + kThreadPauseHandle) : nullptr;
		if (pause == nullptr) {
			continue;
		}
		if (WaitForSingleObject(pause, 0) != WAIT_OBJECT_0) {
			return true;
		}
		ReleaseSemaphore(pause, 1, nullptr);
	}
	return false;
}

UInt32 At(UInt32 address) { return *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(address)); }
double Ms(const LARGE_INTEGER& from, const LARGE_INTEGER& to) { return static_cast<double>(to.QuadPart - from.QuadPart) / g_ticksPerMs; }

// The helper: the game's own pause on request; a pause nobody takes over is resumed.
DWORD WINAPI Helper(LPVOID) {
	for (;;) {
		WaitForSingleObject(g_request, INFINITE);
		const bool paused = reinterpret_cast<PauseFn>(g_originalPause)(g_manager);
		EnterCriticalSection(&g_cs);
		g_helperPaused = paused;
		g_state = gmp::State::Acquired;
		SetEvent(g_acquired);
		LeaveCriticalSection(&g_cs);
		WaitForSingleObject(g_consumed, gmp::kOrphanMs);
		EnterCriticalSection(&g_cs);
		if (g_state == gmp::State::Acquired) {  // nobody took it: the game's resume, before anyone can ask again
			reinterpret_cast<PauseFn>(static_cast<std::uintptr_t>(kResume))(g_manager);
			ResetEvent(g_acquired);
			g_state = gmp::State::Idle;
			++g_orphans;
			++g_orphansInARow;
			if (g_asking && !gmp::StaysOn(g_orphansInARow)) {
				g_asking = false;
				if (g_log != nullptr) {
					g_log("Route: grid move pause ahead - %u pauses in a row were not taken over by the move; not asking any more this session",
					      static_cast<unsigned>(g_orphansInARow));
				}
			}
		}
		LeaveCriticalSection(&g_cs);
	}
}

// In place of BSTaskManager::Pause: a pause the helper was asked for is waited for and taken over.
// [Probe] PauseWaits=1: the game's own pause on the main thread, timed - how often it waits for the loader's running
// task, how long, and for whom (the caller's address). The loader wait probe cannot have this entry: it is this
// route's. Counted always; a line for a wait of kPauseLineMs or more only with the probe on.
constexpr double kPauseLineMs = 4.0;
constexpr unsigned kMostPauseLines = 120;
bool g_pauseLines = false;
unsigned g_pauseLinesWritten = 0;
unsigned long long g_ownPauses = 0, g_ownPausesOver1 = 0, g_ownPausesOver4 = 0, g_ownPausesOver16 = 0;
double g_ownPauseMs = 0.0, g_ownPauseLongestMs = 0.0;

bool TimedOriginal(void* manager, UInt32 caller) {
	const PauseFn original = reinterpret_cast<PauseFn>(g_originalPause);
	if (manager != g_manager || GetCurrentThreadId() != g_mainThread) {
		return original(manager);
	}
	LARGE_INTEGER t0, t1;
	QueryPerformanceCounter(&t0);
	const bool result = original(manager);
	QueryPerformanceCounter(&t1);
	const double ms = Ms(t0, t1);
	EnterCriticalSection(&g_cs);
	++g_ownPauses;
	g_ownPausesOver1 += ms >= 1.0 ? 1u : 0u;
	g_ownPausesOver4 += ms >= 4.0 ? 1u : 0u;
	g_ownPausesOver16 += ms >= 16.0 ? 1u : 0u;
	g_ownPauseMs += ms;
	g_ownPauseLongestMs = ms > g_ownPauseLongestMs ? ms : g_ownPauseLongestMs;
	const bool line = g_pauseLines && ms >= kPauseLineMs && g_pauseLinesWritten < kMostPauseLines;
	g_pauseLinesWritten += line ? 1u : 0u;
	LeaveCriticalSection(&g_cs);
	if (line && g_log != nullptr) {
		g_log("Probe: pause wait - the main thread's pause of the loader waited %.1f ms, asked for from %08X, ending at tick %lld", ms, caller,
		      static_cast<long long>(t1.QuadPart));
	}
	return result;
}

bool __fastcall Pause(void* manager, void* /*edx*/) {
	const UInt32 caller = reinterpret_cast<UInt32>(_ReturnAddress());
	if (manager != g_manager) {
		return TimedOriginal(manager, caller);
	}
	EnterCriticalSection(&g_cs);
	if (g_state == gmp::State::Idle) {
		LeaveCriticalSection(&g_cs);
		return TimedOriginal(manager, caller);
	}
	const bool waits = g_state == gmp::State::Requested;
	LeaveCriticalSection(&g_cs);
	LARGE_INTEGER t0, t1;
	QueryPerformanceCounter(&t0);
	if (waits) {
		WaitForSingleObject(g_acquired, INFINITE);
	}
	QueryPerformanceCounter(&t1);
	EnterCriticalSection(&g_cs);
	if (g_state != gmp::State::Acquired) {  // the helper gave it back in between
		LeaveCriticalSection(&g_cs);
		return TimedOriginal(manager, caller);
	}
	g_state = gmp::State::Idle;
	ResetEvent(g_acquired);
	SetEvent(g_consumed);
	const bool paused = g_helperPaused;
	g_orphansInARow = 0;
	const bool main = GetCurrentThreadId() == g_mainThread;
	main ? ++g_takenByMove : ++g_takenByOther;
	if (waits) {
		const double ms = Ms(t0, t1);
		++g_waited;
		g_waitedMs += ms;
		g_longestWaitMs = ms > g_longestWaitMs ? ms : g_longestWaitMs;
	}
	if (main) {
		g_aheadMs += Ms(g_requestedAt, t0);
		g_framesHeldSum += g_framesHeld;
	}
	LeaveCriticalSection(&g_cs);
	return paused;
}

bool CellsQueued() {
	using CountFn = UInt32(__thiscall*)(UInt32 loader);
	const UInt32 loader = At(kCellLoader);
	return loader != 0 && reinterpret_cast<CountFn>(static_cast<std::uintptr_t>(kQueuedCells))(loader) != 0;
}

// [Route] GridMoveWaitCells: the counts of a wait, at every update.
void CountCellWait(const gmp::Facts& facts, gmp::Update update) {
	if (update == gmp::Update::HoldForCells) {
		g_cellWaits += g_waitsForCells ? 0u : 1u;
		++g_cellWaitFrames;
		g_farthestBeyond = facts.beyond > g_farthestBeyond ? static_cast<SInt32>(facts.beyond) : g_farthestBeyond;
	} else if (g_waitsForCells) {
		g_cellWaitsCut += facts.cellsQueued ? 1u : 0u;
	}
	g_waitsForCells = update == gmp::Update::HoldForCells;
}

SInt32 __fastcall UpdateGrid(UInt8* tes, void* /*edx*/, const float* position, UInt32 allowPartial) {
	const UpdateGridFn original = reinterpret_cast<UpdateGridFn>(g_originalUpdateGrid);
	const UInt32 caller = reinterpret_cast<UInt32>(_ReturnAddress());
	if (g_mainThread == 0) {
		g_mainThread = GetCurrentThreadId();
	}
	void* manager = reinterpret_cast<void*>(static_cast<std::uintptr_t>(At(kIoManager)));
	if (position == nullptr || GetCurrentThreadId() != g_mainThread || manager == nullptr || At(kDataHandler) == 0) {
		return original(tes, position, allowPartial);
	}
	g_manager = manager;
	SInt32 gridX, gridY;
	std::memcpy(&gridX, tes + kGridX, sizeof(gridX));
	std::memcpy(&gridY, tes + kGridY, sizeof(gridY));
	gmp::Facts facts;
	const SInt32 x = static_cast<SInt32>(std::lrintf(position[0])), y = static_cast<SInt32>(std::lrintf(position[1]));
	const float movedX = g_haveLast ? position[0] - g_last[0] : 0.0f, movedY = g_haveLast ? position[1] - g_last[1] : 0.0f;
	const SInt32 moved = static_cast<SInt32>(std::lrintf(std::fabs(movedX) > std::fabs(movedY) ? std::fabs(movedX) : std::fabs(movedY)));
	g_last[0] = position[0];
	g_last[1] = position[1];
	g_haveLast = true;
	g_near = gmp::Near(gmp::RoomLeft(x, y, gridX, gridY, At(kGridsToLoad)), moved < 2048 ? moved : 0) ? 1 : 0;  // a jump is not a speed
	facts.crossed = gmp::Crossed(x, y, gridX, gridY, At(kGridsToLoad));
	facts.havePosition = g_haveBefore;
	facts.frameUpdate = gmp::IsFrameUpdate(caller);
	facts.framesHeld = g_framesHeld;
	LONG pauseCount;
	std::memcpy(&pauseCount, static_cast<const UInt8*>(manager) + kPauseCount, sizeof(pauseCount));
	facts.pauseFree = pauseCount == 0;
	facts.beyond = -gmp::RoomLeft(x, y, gridX, gridY, At(kGridsToLoad));
	facts.cellsQueued = g_waitCells && facts.crossed && facts.frameUpdate && CellsQueued();
	facts.loaderBusy = facts.crossed && facts.pauseFree && g_haveBefore && LoaderBusy(static_cast<const UInt8*>(manager));
	EnterCriticalSection(&g_cs);
	facts.state = g_state;
	facts.on = g_asking;
	const gmp::Update update = gmp::Decide(facts);
	g_frameUpdates += facts.frameUpdate ? 1u : 0u;
	if (facts.crossed && !facts.frameUpdate) {
		++g_otherCallers;
		g_otherCallersBusy += gmp::OtherCallerWouldHaveHeld(facts) ? 1u : 0u;
	}
	if (update == gmp::Update::RequestAndHold) {
		g_state = gmp::State::Requested;
		ResetEvent(g_consumed);
		++g_requests;
	} else if (facts.crossed && facts.state == gmp::State::Idle) {
		++g_ownWay;
	}
	LeaveCriticalSection(&g_cs);
	CountCellWait(facts, update);
	switch (update) {
	case gmp::Update::HoldForCells:
		return original(tes, g_before, allowPartial);
	case gmp::Update::RequestAndHold:
		g_framesHeld = 1;
		QueryPerformanceCounter(&g_requestedAt);
		SetEvent(g_request);
		return original(tes, g_before, allowPartial);
	case gmp::Update::Hold:
		++g_framesHeld;
		return original(tes, g_before, allowPartial);
	case gmp::Update::Real:
		break;
	}
	if (!facts.crossed) {
		std::memcpy(g_before, position, sizeof(g_before));
		g_haveBefore = true;
	} else {
		g_haveBefore = false;  // the grid moves now: the kept position is no longer one from before a crossing
	}
	return original(tes, position, allowPartial);
}

}  // namespace

void InstallGridMovePauseAhead(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	g_log = log;
	if (GetPrivateProfileIntA("Route", "GridMovePauseAhead", 0, iniPath) != 2) {
		return;
	}
	g_pauseLines = GetPrivateProfileIntA("Probe", "PauseWaits", 0, iniPath) == 1;
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	InitializeCriticalSection(&g_cs);
	g_request = CreateEventA(nullptr, FALSE, FALSE, nullptr);
	g_acquired = CreateEventA(nullptr, TRUE, FALSE, nullptr);
	g_consumed = CreateEventA(nullptr, FALSE, FALSE, nullptr);
	if (g_request == nullptr || g_acquired == nullptr || g_consumed == nullptr) {
		log("Route: grid move pause ahead - not installed: no events");
		return;
	}
	// The pause first: without it a pause the helper holds would never be taken over.
	if (!InstallEntryDetour("BSTaskManager::Pause 0x004322B0 (grid move pause ahead)", kPause, kPauseBytes, sizeof(kPauseBytes),
	                        reinterpret_cast<const void*>(&Pause), &g_originalPause, log, DetourRole::Route)) {
		return;
	}
	const HANDLE thread = CreateThread(nullptr, 0, &Helper, nullptr, 0, nullptr);
	if (thread == nullptr) {
		log("Route: grid move pause ahead - no helper thread; the pause stays the game's (the detour passes every call on)");
		return;
	}
	CloseHandle(thread);
	g_on = InstallEntryDetour("TES::UpdateCurrentGridCell 0x00444FB0 (grid move pause ahead)", kUpdateGrid, kUpdateGridBytes, sizeof(kUpdateGridBytes),
	                          reinterpret_cast<const void*>(&UpdateGrid), &g_originalUpdateGrid, log, DetourRole::Route);
	g_waitCells = g_on && GetPrivateProfileIntA("Route", "GridMoveWaitCells", 0, iniPath) == 1;
	if (g_waitCells) {
		log("Route: grid move wait cells (on) - a move whose cells are still being loaded waits for them, at most %d units past the line",
		    static_cast<int>(gmp::kMostBeyond));
	}
}

bool GridMoveIsNear() { return g_on && g_near != 0; }

bool LoaderIsBusy() {
	const void* manager = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(At(kIoManager)));
	return manager != nullptr && LoaderBusy(static_cast<const UInt8*>(manager));
}

void LogGridMovePauseAheadSummary() {
	if (!g_on || g_log == nullptr) {
		return;
	}
	if (g_waitCells) {
		g_log("Route: grid move wait cells (on) - since the start %llu moves waited for their cells, %llu frames in all, at most %d units past the line; %llu "
		      "of them went on with a cell still queued",
		      g_cellWaits, g_cellWaitFrames, static_cast<int>(g_farthestBeyond), g_cellWaitsCut);
	}
	EnterCriticalSection(&g_cs);
	const unsigned long long requests = g_requests, byMove = g_takenByMove, byOther = g_takenByOther, orphans = g_orphans, waited = g_waited,
	                         held = g_framesHeldSum, ownWay = g_ownWay, others = g_otherCallers, othersBusy = g_otherCallersBusy,
	                         frameUpdates = g_frameUpdates;
	const double waitedMs = g_waitedMs, longest = g_longestWaitMs, ahead = g_aheadMs;
	const bool asking = g_asking;
	const unsigned long long own = g_ownPauses, over1 = g_ownPausesOver1, over4 = g_ownPausesOver4, over16 = g_ownPausesOver16;
	const double ownMs = g_ownPauseMs, ownLongest = g_ownPauseLongestMs;
	LeaveCriticalSection(&g_cs);
	g_log("Route: grid move pause ahead - the main thread's other pauses of the loader since the start: %llu (%.1f ms in all, the longest %.1f); %llu waited "
	      "1 ms or more, %llu 4 ms or more, %llu 16 ms or more",
	      own, ownMs, ownLongest, over1, over4, over16);
	g_log("Route: grid move pause ahead (%s) - since the start %llu pauses asked for ahead of a move: %llu taken over on the main thread (%.1f frames held and "
	      "%.1f ms ahead a move), %llu by another thread, %llu given back untaken; %llu of the take-overs still waited (%.1f ms in all, the longest %.1f); "
	      "%llu moves the game's own way; %llu moves of a travel, a door or a load (never held; in %llu of them the old rule would have held); the frame's own "
	      "update seen %llu times",
	      asking ? "on" : "stopped", requests, byMove, byMove != 0 ? static_cast<double>(held) / static_cast<double>(byMove) : 0.0,
	      byMove != 0 ? ahead / static_cast<double>(byMove) : 0.0, byOther, orphans, waited, waitedMs, longest, ownWay, others, othersBusy, frameUpdates);
}

}  // namespace obng::plugin
