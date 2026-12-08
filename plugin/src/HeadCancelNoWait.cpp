#include "HeadCancelNoWait.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

#include "CodeWriter.h"
#include "EntryDetour.h"
#include "HeadCancelNoWaitLogic.h"
#include "Memory.h"
#include "StepHooks.h"

namespace obng::plugin {

namespace {

namespace hc = obng::plugin::head_cancel;

// Read 2026-12-08 in Oblivion.exe 1.2.416 (llvm-objdump; tes4decomp ModelLoader.cpp:3280 QueuedFile::Cancel):
// 0x00439303 mov ecx,[0x00B33A10] (the IO manager); 0x00439309 push eax (the child); 0x0043930A call 0x00432130
// (BSTaskManager::CancelTask, __thiscall(manager, task), RET 4); EDI is the parent through the loop.
constexpr UInt32 kChildCancelCall = 0x0043930A;
constexpr UInt8 kChildCancelBytes[] = {0xE8, 0x21, 0x8E, 0xFF, 0xFF};
constexpr UInt32 kCancelTask = 0x00432130;
// A task: the vtable, +0x08 the reference count (the release at 0x0043931E: lea edx,[esi+8]; InterlockedDecrement;
// at 0 vtable slot 0 with 1), +0x0C the state. A QueuedFile: +0x18 its parent. A QueuedHead: +0x20 its TESNPC.
constexpr UInt32 kTaskRefCount = 0x08;
constexpr UInt32 kTaskState = 0x0C;
constexpr UInt32 kFileParent = 0x18;
constexpr UInt32 kHeadNpc = 0x20;
// A TESNPC: +0x0C its form id, +0x1D4 / +0x1D8 the heads it keeps (TESNPC::InitHead 0x00523220 clears both first).
constexpr UInt32 kFormId = 0x0C;
constexpr UInt32 kNpcHeadBiped = 0x1D4;
constexpr UInt32 kNpcHeadSkinned = 0x1D8;
constexpr char kHeadType[] = ".?AVQueuedHead@@";
constexpr char kCharacterType[] = ".?AVQueuedCharacter@@";

using CancelFn = void(__thiscall*)(void* manager, void* task);
using DeleteFn = void(__thiscall*)(void* self, UInt32 flags);

struct Held {
	UInt8* child;
	UInt8* parent;
	void* manager;
	UInt64 since;
};

LogFn g_log = nullptr;
bool g_on = false;
double g_ticksPerMs = 0.0;
volatile DWORD g_mainThread = 0;
UInt32 g_imageStart = 0;
UInt32 g_imageEnd = 0;
UInt32 g_headVtable = 0;       // learned from RTTI at the first sight of each
UInt32 g_characterVtable = 0;
Held g_held[hc::kCapacity];    // the main thread's alone
int g_holding = 0;
bool g_finishing = false;
SRWLOCK g_lock = SRWLOCK_INIT;  // the counts: the main thread writes, the summary may read on the timer thread
hc::Counts g_counts;

UInt32 Read32(const UInt8* object, UInt32 offset) {
	UInt32 value;
	std::memcpy(&value, object + offset, sizeof(value));
	return value;
}

UInt64 Now() {
	LARGE_INTEGER t;
	QueryPerformanceCounter(&t);
	return static_cast<UInt64>(t.QuadPart);
}

bool InImage(UInt32 address) { return address >= g_imageStart && address + 4 <= g_imageEnd; }

// Whether the object's vtable is the named class's own, by the EXE's RTTI (the vtable's slot -1 is the complete
// object locator, its +0xC the type descriptor, the name from +8); the answer kept in *known.
bool IsType(const UInt8* object, const char* name, UInt32* known) {
	const UInt32 vtable = Read32(object, 0);
	if (*known != 0) {
		return vtable == *known;
	}
	if (!InImage(vtable - 4)) {
		return false;
	}
	const UInt32 locator = *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(vtable - 4));
	if (!InImage(locator + 12)) {
		return false;
	}
	const UInt32 descriptor = *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(locator + 12));
	if (!InImage(descriptor + 8) || !InImage(descriptor + 8 + static_cast<UInt32>(std::strlen(name)))) {
		return false;
	}
	if (std::strcmp(reinterpret_cast<const char*>(static_cast<std::uintptr_t>(descriptor + 8)), name) != 0) {
		return false;
	}
	*known = vtable;
	return true;
}

void AddReference(UInt8* task) { InterlockedIncrement(reinterpret_cast<volatile LONG*>(task + kTaskRefCount)); }

// The game's release of a task (as at 0x0043931E): the count down, at 0 the deleting destructor.
void Release(UInt8* task) {
	if (InterlockedDecrement(reinterpret_cast<volatile LONG*>(task + kTaskRefCount)) == 0) {
		const UInt32 vtable = Read32(task, 0);
		reinterpret_cast<DeleteFn>(static_cast<std::uintptr_t>(*reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(vtable))))(task, 1);
	}
}

// The held children the worker is done with get the game's cancel (5 -> 6 and their Cancel); main thread only.
void FinishHeld() {
	if (g_holding == 0 || g_finishing || GetCurrentThreadId() != g_mainThread) {
		return;
	}
	g_finishing = true;  // the game's cancel comes back through the patched call for the child's own children
	for (int i = 0; i < g_holding;) {
		const Held held = g_held[i];
		const hc::Later later = hc::DecideLater(Read32(held.child, kTaskState));
		if (later == hc::Later::kWait) {
			++i;
			continue;
		}
		if (later == hc::Later::kFinish) {
			reinterpret_cast<CancelFn>(static_cast<std::uintptr_t>(kCancelTask))(held.manager, held.child);
		}
		const UInt64 ticks = Now() - held.since;
		Release(held.child);
		Release(held.parent);
		g_held[i] = g_held[--g_holding];
		AcquireSRWLockExclusive(&g_lock);
		++(later == hc::Later::kFinish ? g_counts.finished : g_counts.released);
		g_counts.heldTicks += ticks;
		if (ticks > g_counts.longestTicks) {
			g_counts.longestTicks = ticks;
		}
		ReleaseSRWLockExclusive(&g_lock);
	}
	g_finishing = false;
}

void OnStep() {
	g_mainThread = GetCurrentThreadId();
	FinishHeld();
}

hc::Case Look(UInt8* child, UInt8* parent) {
	hc::Case c;
	c.mainThread = GetCurrentThreadId() == g_mainThread;
	c.childState = Read32(child, kTaskState);
	c.childIsHead = c.mainThread && IsType(child, kHeadType, &g_headVtable);
	if (!c.childIsHead || parent == nullptr) {
		return c;
	}
	c.parentIsCharacter = IsType(parent, kCharacterType, &g_characterVtable);
	c.parentState = Read32(parent, kTaskState);
	c.parentHasParent = Read32(parent, kFileParent) != 0;
	const UInt8* const npc = reinterpret_cast<const UInt8*>(static_cast<std::uintptr_t>(Read32(child, kHeadNpc)));
	if (npc != nullptr) {
		c.npcKnown = true;
		c.npcFormId = Read32(npc, kFormId);
		c.npcHeadKept = Read32(npc, kNpcHeadBiped) != 0 || Read32(npc, kNpcHeadSkinned) != 0;
	}
	c.held = g_holding;
	return c;
}

// In place of the child loop's CancelTask(manager, child); `parent` is the loop's EDI.
void __stdcall CancelChild(void* manager, UInt8* child, UInt8* parent) {
	FinishHeld();
	const hc::Case c = Look(child, parent);
	const hc::Why why = hc::Decide(c);
	if (why == hc::Why::kOtherThread || why == hc::Why::kNotAHead || why == hc::Why::kNotBusy) {
		reinterpret_cast<CancelFn>(static_cast<std::uintptr_t>(kCancelTask))(manager, child);
		return;
	}
	AcquireSRWLockExclusive(&g_lock);
	++g_counts.seen;
	++(why == hc::Why::kHold ? g_counts.held : g_counts.waited[static_cast<int>(why)]);
	ReleaseSRWLockExclusive(&g_lock);
	if (why != hc::Why::kHold) {
		reinterpret_cast<CancelFn>(static_cast<std::uintptr_t>(kCancelTask))(manager, child);
		return;
	}
	AddReference(child);
	AddReference(parent);
	g_held[g_holding++] = Held{child, parent, manager, Now()};
}

// The thunk the patched call reaches: ECX the manager, [esp+4] the child, EDI the parent; it leaves as the game's
// CancelTask would (RET 4).
UInt8* BuildThunk() {
	constexpr UInt32 capacity = 32;
	auto* const memory = static_cast<UInt8*>(AllocExecutable(capacity));
	if (memory == nullptr) {
		return nullptr;
	}
	CodeWriter code(memory, capacity, reinterpret_cast<UInt32>(memory));
	const UInt8 head[] = {0x57,                    // push edi            the parent
	                      0xFF, 0x74, 0x24, 0x08,  // push [esp+8]        the child
	                      0x51};                   // push ecx            the manager
	code.Bytes(head, sizeof(head));
	code.CallRelative(reinterpret_cast<UInt32>(&CancelChild));
	const UInt8 tail[] = {0xC2, 0x04, 0x00};  // ret 4
	code.Bytes(tail, sizeof(tail));
	return code.Overflowed() ? nullptr : memory;
}

}  // namespace

void InstallHeadCancelNoWait(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	if (!hc::Enabled(static_cast<int>(GetPrivateProfileIntA("Route", "HeadCancelNoWait", 0, iniPath)))) {
		return;
	}
	g_log = log;
	if (!Verify(kChildCancelCall, kChildCancelBytes, sizeof(kChildCancelBytes))) {
		log("Route: head cancel no wait - the child loop's call at %08X is not the game's own; not installed", kChildCancelCall);
		return;
	}
	const HMODULE exe = GetModuleHandleA(nullptr);
	const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(exe);
	const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const char*>(exe) + dos->e_lfanew);
	g_imageStart = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(exe));
	g_imageEnd = g_imageStart + nt->OptionalHeader.SizeOfImage;
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	UInt8* const thunk = BuildThunk();
	UInt8 patch[5];
	if (thunk == nullptr || BuildCallPatch(patch, sizeof(patch), kChildCancelCall, reinterpret_cast<UInt32>(thunk), sizeof(patch)) == 0) {
		log("Route: head cancel no wait - the thunk could not be built; not installed");
		return;
	}
	if (!AddStepHook(&OnStep, "head cancel no wait: the held head builds are finished", log)) {
		return;
	}
	if (!SafeWrite(kChildCancelCall, patch, sizeof(patch))) {
		log("Route: head cancel no wait - the call at %08X could not be written; not installed", kChildCancelCall);
		return;
	}
	g_on = true;
	log("Route: head cancel no wait (on) - a cancelled character's head build that is still running is not waited for (the call at 0x0043930A); "
	    "its task gets the game's cancel on a later frame");
}

void LogHeadCancelNoWaitSummary() {
	if (!g_on || g_log == nullptr) {
		return;
	}
	static unsigned long long s_last = ~0ull;
	AcquireSRWLockExclusive(&g_lock);
	const hc::Counts counts = g_counts;
	ReleaseSRWLockExclusive(&g_lock);
	const unsigned long long activity = counts.seen + counts.finished + counts.released;
	if (activity == s_last) {
		return;
	}
	s_last = activity;
	char line[700];
	hc::FormatSummary(counts, g_holding, g_ticksPerMs, line, sizeof(line));
	g_log("%s", line);
}

}  // namespace obng::plugin
