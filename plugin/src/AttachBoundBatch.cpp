#include "AttachBoundBatch.h"

#include <windows.h>

#include <cstdint>

#include "engine/scene/BoundBatchLogic.h"

namespace obng::plugin {

namespace {

namespace bb = obng::engine::scene::bound_batch;

// Read 2026-12-10 in Oblivion.exe 1.2.416 (objdump): TESObjectCELL::UpdateReferences3DandProcess 0x004CB790,
// __thiscall(cell), RET at 0x004CB7EF: `push esi; push edi; mov edi,ecx; push edi`. NiNode::UpdateUpwardPass
// 0x00709EC0, __thiscall(node), RET: `mov eax,[ecx]; mov edx,[eax+78h]` - it calls the node's UpdateWorldBound
// (vtable +0x78) and jumps to its parent's UpdateUpwardPass (vtable +0x94). A counted object's count at +4, its
// deleting destructor in vtable slot 0 (BodyTexturePremake.cpp).
constexpr UInt32 kCellUpdate = 0x004CB790;
constexpr UInt8 kCellUpdateBytes[] = {0x56, 0x57, 0x8B, 0xF9, 0x57};
constexpr UInt32 kUpwardPass = 0x00709EC0;
constexpr UInt8 kUpwardPassBytes[] = {0x8B, 0x01, 0x8B, 0x50, 0x78};

using CellFn = void(__thiscall*)(void* cell);
using NodeFn = void(__thiscall*)(void* node);
using DeleteFn = void(__thiscall*)(void* object, UInt32 flags);

LogFn g_log = nullptr;
bool g_on = false, g_batching = false;
void* g_cellUpdate = nullptr;
void* g_upwardPass = nullptr;
volatile DWORD g_batchThread = 0;  // the thread inside the cell's update, 0: none
bb::Pending g_pending;             // that thread's alone
double g_ticksPerMs = 1.0;
SRWLOCK g_lock = SRWLOCK_INIT;
unsigned long long g_calls = 0, g_leftOut = 0, g_run = 0, g_noRoom = 0;
double g_ms = 0.0, g_longestMs = 0.0;

void __fastcall UpwardPass(void* node, void* /*edx*/) {
	if (g_batchThread != 0 && GetCurrentThreadId() == g_batchThread) {
		bool isNew = false;
		if (g_pending.Keep(static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(node)), &isNew)) {
			if (isNew) {
				InterlockedIncrement(reinterpret_cast<LONG*>(static_cast<UInt8*>(node) + 4));  // it lives until its pass is run
			}
			++g_leftOut;
			return;
		}
		++g_noRoom;
	}
	reinterpret_cast<NodeFn>(g_upwardPass)(node);
}

void RunPending() {
	for (std::size_t i = 0; i < g_pending.Size(); ++i) {
		void* node = reinterpret_cast<void*>(static_cast<std::uintptr_t>(g_pending.At(i)));
		reinterpret_cast<NodeFn>(g_upwardPass)(node);
		++g_run;
		if (InterlockedDecrement(reinterpret_cast<LONG*>(static_cast<UInt8*>(node) + 4)) == 0) {
			reinterpret_cast<DeleteFn>(**reinterpret_cast<void***>(node))(node, 1);
		}
	}
	g_pending.Clear();
}

void __fastcall CellUpdate(void* cell, void* /*edx*/) {
	const bool batch = g_batching && g_batchThread == 0;  // not inside another cell's update
	LARGE_INTEGER t0, t1;
	QueryPerformanceCounter(&t0);
	if (batch) {
		g_batchThread = GetCurrentThreadId();
	}
	reinterpret_cast<CellFn>(g_cellUpdate)(cell);
	if (batch) {
		g_batchThread = 0;
		RunPending();
	}
	QueryPerformanceCounter(&t1);
	const double ms = static_cast<double>(t1.QuadPart - t0.QuadPart) / g_ticksPerMs;
	AcquireSRWLockExclusive(&g_lock);
	++g_calls;
	g_ms += ms;
	g_longestMs = ms > g_longestMs ? ms : g_longestMs;
	ReleaseSRWLockExclusive(&g_lock);
}

}  // namespace

void InstallAttachBoundBatch(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	g_log = log;
	const int setting = GetPrivateProfileIntA("Route", "AttachBoundBatch", 0, iniPath);
	if (setting != 1 && setting != 2) {
		return;
	}
	g_batching = setting == 2;
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	if (g_batching && !InstallEntryDetour("NiNode::UpdateUpwardPass 0x00709EC0 (attach bound batch)", kUpwardPass, kUpwardPassBytes, sizeof(kUpwardPassBytes),
	                                      reinterpret_cast<const void*>(&UpwardPass), &g_upwardPass, log, DetourRole::Route)) {
		log("Route: attach bound batch - not on: the upward pass could not be hooked");
		return;
	}
	if (!InstallEntryDetour("TESObjectCELL::UpdateReferences3DandProcess 0x004CB790 (attach bound batch)", kCellUpdate, kCellUpdateBytes, sizeof(kCellUpdateBytes),
	                        reinterpret_cast<const void*>(&CellUpdate), &g_cellUpdate, log, g_batching ? DetourRole::Route : DetourRole::Shadow)) {
		log("Route: attach bound batch - not on: the cell's update could not be hooked (the upward pass's hook passes its calls on)");
		return;
	}
	g_on = true;
	log("Route: attach bound batch (%s) - a cell's update of its references' 3D %s", g_batching ? "on" : "timed only",
	    g_batching ? "works out the parents' bounds once at its end" : "is timed, nothing changed");
}

void LogAttachBoundBatchSummary() {
	if (!g_on || g_log == nullptr) {
		return;
	}
	AcquireSRWLockExclusive(&g_lock);
	const unsigned long long calls = g_calls;
	const double ms = g_ms, longest = g_longestMs;
	ReleaseSRWLockExclusive(&g_lock);
	if (calls == 0) {
		return;
	}
	g_log("Route: attach bound batch (%s) - since the start %llu cell updates, %.1f ms in all (%.3f ms each, the longest %.2f); %llu upward passes left out, "
	      "%llu run at the ends, %llu run at once for want of room",
	      g_batching ? "on" : "timed only", calls, ms, ms / static_cast<double>(calls), longest, g_leftOut, g_run, g_noRoom);
}

}  // namespace obng::plugin
