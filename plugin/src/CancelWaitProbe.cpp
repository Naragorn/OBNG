#include "CancelWaitProbe.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>

#include "CancelWaitLogic.h"
#include "Memory.h"
#include "StepHooks.h"

namespace obng::plugin {

namespace {

namespace cw = obng::plugin::cancel_wait;

// Read 2026-12-07 from Oblivion.exe 1.2.416 (and tes4decomp IOManager.cpp:176, BSTaskManager<__int64>::CancelTask):
// __thiscall(manager, task), RET 4; the task's state at +0xC; EBX = [0x00A280DC] (Sleep) at 0x00432147, called with 1
// at 0x004321B2 (state 3) and 0x004321C2 (state 4) and nowhere else in the function.
constexpr UInt32 kCancelTask = 0x00432130;
constexpr UInt8 kCancelEntry[] = {0x51, 0x56, 0x57, 0x8B, 0x7C, 0x24, 0x10};  // push ecx; push esi; push edi; mov edi,[esp+10h]
constexpr UInt32 kSleepLoad = 0x00432147;
constexpr UInt8 kSleepLoadBytes[] = {0x8B, 0x1D, 0xDC, 0x80, 0xA2, 0x00};  // mov ebx,[0x00A280DC]

using CancelFn = void(__thiscall*)(void* manager, void* task);

void* g_cancel = nullptr;
LogFn g_log = nullptr;
bool g_on = false;
double g_ticksPerMs = 0.0;
volatile DWORD g_mainThread = 0;
UInt32 g_sleepCell = 0;  // what the patched load reads: the timed sleep's address
UInt32 g_imageStart = 0;
UInt32 g_imageEnd = 0;

thread_local cw::Stack t_stack;
SRWLOCK g_lock = SRWLOCK_INIT;  // the main thread records, the summary may run on the timer thread
cw::Table<12> g_main;
std::atomic<unsigned long long> g_otherCancels{0};
std::atomic<unsigned long long> g_otherTicks{0};

void __stdcall TimedSleep(DWORD ms) {
	LARGE_INTEGER from;
	LARGE_INTEGER to;
	QueryPerformanceCounter(&from);
	Sleep(ms);
	QueryPerformanceCounter(&to);
	cw::Slept(t_stack, static_cast<std::uint64_t>(to.QuadPart - from.QuadPart));
}

void __fastcall Cancel(void* manager, void*, void* task) {
	cw::Frame frame;
	cw::Enter(t_stack, frame, task != nullptr ? *reinterpret_cast<const UInt32*>(task) : 0);  // the type, read before the cancel lets go of it
	reinterpret_cast<CancelFn>(g_cancel)(manager, task);
	cw::Leave(t_stack, frame);
	if (frame.wait.sleeps == 0) {
		return;
	}
	if (GetCurrentThreadId() == g_mainThread) {
		AcquireSRWLockExclusive(&g_lock);
		g_main.Record(frame.type, frame.wait);
		ReleaseSRWLockExclusive(&g_lock);
		return;
	}
	g_otherCancels.fetch_add(1, std::memory_order_relaxed);
	g_otherTicks.fetch_add(frame.wait.ticks, std::memory_order_relaxed);
}

void NoteMainThread() { g_mainThread = GetCurrentThreadId(); }

bool InImage(UInt32 address) { return address >= g_imageStart && address < g_imageEnd; }

// The type's name from the EXE's RTTI: the vtable's slot -1 is the complete object locator, its +0xC the type
// descriptor, whose name starts at +8 (".?AVQueuedHead@@" for 0x00A36CE4, read).
void NameOf(UInt32 vtable, char* out, std::size_t size) {
	if (vtable == 0) {
		cw::TypeName("other", out, size);
		return;
	}
	const UInt32 locator = InImage(vtable - 4) ? *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(vtable - 4)) : 0;
	const UInt32 descriptor = InImage(locator + 12) ? *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(locator + 12)) : 0;
	if (!InImage(descriptor + 8)) {
		std::snprintf(out, size, "%08X", vtable);
		return;
	}
	cw::TypeName(reinterpret_cast<const char*>(static_cast<std::uintptr_t>(descriptor + 8)), out, size);
}

}  // namespace

void InstallCancelWaitProbe(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	if (!cw::Enabled(static_cast<int>(GetPrivateProfileIntA("Probe", "CancelWaits", 0, iniPath)))) {
		return;
	}
	g_log = log;
	if (!Verify(kSleepLoad, kSleepLoadBytes, sizeof(kSleepLoadBytes))) {
		log("Probe: cancel waits - the cancel's load of Sleep at %08X is not the game's own; not installed", kSleepLoad);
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
	if (!AddStepHook(&NoteMainThread, "cancel waits: the main thread", log)) {
		return;
	}
	if (!InstallEntryDetour("the IO manager's cancel 0x00432130", kCancelTask, kCancelEntry, sizeof(kCancelEntry), reinterpret_cast<const void*>(&Cancel),
	                        &g_cancel, log, DetourRole::Shadow)) {
		return;
	}
	g_sleepCell = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&TimedSleep));
	const UInt32 cell = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&g_sleepCell));
	if (!SafeWrite(kSleepLoad + 2, &cell, sizeof(cell))) {
		log("Probe: cancel waits - the load at %08X could not be written; the cancels are seen, their sleeps not", kSleepLoad);
		return;
	}
	g_on = true;
	log("Probe: cancel waits - the main thread's sleeps in the IO manager's cancel while a task runs or finishes, by the task's type");
}

void LogCancelWaitSummary() {
	if (!g_on || g_log == nullptr) {
		return;
	}
	AcquireSRWLockExclusive(&g_lock);
	const cw::Table<12> window = g_main;
	g_main.Clear();
	ReleaseSRWLockExclusive(&g_lock);
	cw::Row others;
	others.cancels = g_otherCancels.exchange(0, std::memory_order_relaxed);
	others.ticks = g_otherTicks.exchange(0, std::memory_order_relaxed);
	char names[12][48];
	const char* pointers[12];
	for (std::uint32_t i = 0; i < window.Count(); ++i) {
		NameOf(window.Rows()[i].type, names[i], sizeof(names[i]));
		pointers[i] = names[i];
	}
	char line[512];
	cw::FormatSummary(window.Rows(), window.Count(), pointers, others, g_ticksPerMs, line, sizeof(line));
	g_log("%s", line);
}

}  // namespace obng::plugin
