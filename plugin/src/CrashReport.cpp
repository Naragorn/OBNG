#include "CrashReport.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>

#include "CrashReportLogic.h"
#include "HangWatch.h"
#include "StepHooks.h"
#include "engine/diagnostics/HangWatchLogic.h"

namespace obng::plugin {

namespace {

namespace cr = crash_report;

constexpr unsigned kStackWords = 2048, kStackTop = 16, kReturns = 28;
constexpr DWORD kWaitMs = 3000;  // another thread's crash waits this long for the report; a report takes milliseconds

LogFn g_log = nullptr;
cr::Gate g_gate;
std::atomic<bool> g_written{false};
LPTOP_LEVEL_EXCEPTION_FILTER g_early = nullptr;
LPTOP_LEVEL_EXCEPTION_FILTER g_late = nullptr;
ULONGLONG g_loadedMs = 0;
std::atomic<ULONGLONG> g_stepMs{0};  // the last update step's begin; 0 before the first
DWORD g_mainThread = 0;
UInt32 g_stack[kStackWords];  // the reporting thread's only: a crashed thread may have little stack left

UInt32 AddressOf(const void* pointer) {
	return static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(pointer));
}

void NameCode(UInt32 address, char* out, std::size_t size) {
	if (!DescribeCodeAddress(address, out, size)) {
		std::snprintf(out, size, "%08X (no module's code)", address);
	}
}

bool Read(UInt32 at, void* out, std::size_t size) {
	return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(static_cast<std::uintptr_t>(at)), out, size, nullptr) != 0;
}

bool IsReturnAddress(UInt32 word, UInt32 esp) {
	std::uint8_t before[cr::kBytesBefore];
	return obng::engine::diagnostics::hang_watch::MayBeCode(word, esp) && Read(word - cr::kBytesBefore, before, sizeof(before)) && cr::EndsInCall(before);
}

// The words from esp up, a page at a time; the read fails on a page that is not there instead of faulting.
unsigned ReadStack(UInt32 esp) {
	constexpr UInt32 kPage = 0x1000;
	unsigned count = 0;
	for (UInt32 at = esp & ~3u; count < kStackWords;) {
		const UInt32 toPageEnd = (kPage - (at & (kPage - 1))) / 4;
		const UInt32 words = toPageEnd < kStackWords - count ? toPageEnd : kStackWords - count;
		if (!Read(at, g_stack + count, words * 4)) {
			break;
		}
		count += words;
		at += words * 4;
	}
	return count;
}

// A 32-bit game with many mods can run out of addresses; what is left tells that crash from the others.
void WriteState() {
	// Summed here: Wine's GlobalMemoryStatusEx takes only the working set off. Too low under Wine, which may call
	// addresses taken that it only has not set aside.
	SIZE_T largest = 0, free = 0;
	std::uintptr_t end = 0;
	MEMORY_BASIC_INFORMATION region;
	while (VirtualQuery(reinterpret_cast<const void*>(end), &region, sizeof(region)) != 0) {
		if (region.State == MEM_FREE) {
			free += region.RegionSize;
			largest = region.RegionSize > largest ? region.RegionSize : largest;
		}
		const std::uintptr_t next = reinterpret_cast<std::uintptr_t>(region.BaseAddress) + region.RegionSize;
		if (next <= end) {
			break;
		}
		end = next;
	}
	const ULONGLONG now = GetTickCount64(), step = g_stepMs.load(std::memory_order_relaxed);
	char since[64] = "before the first update step";
	if (step != 0) {
		std::snprintf(since, sizeof(since), "%.1f s after the last update step began", static_cast<double>(now - step) / 1000.0);
	}
	g_log("CRASH: OBNG %s, %.0f s after it was loaded, %s; %u of %u MB of addresses free, the largest piece %u MB", OBNG_VERSION,
	      static_cast<double>(now - g_loadedMs) / 1000.0, since, static_cast<UInt32>(free >> 20), static_cast<UInt32>(end >> 20),
	      static_cast<UInt32>(largest >> 20));
}

void WriteStack(UInt32 esp) {
	const unsigned count = ReadStack(esp);
	char line[1600], one[96];
	int at = 0;
	line[0] = '\0';
	for (unsigned i = 0; i < count && i < kStackTop; ++i) {
		at += std::snprintf(line + at, sizeof(line) - at, " %08X", g_stack[i]);
	}
	g_log("CRASH: the stack from esp:%s", count == 0 ? " not readable" : line);
	at = 0;
	line[0] = '\0';
	unsigned shown = 0;
	UInt32 last = 0;
	for (unsigned i = 0; i < count && shown < kReturns && static_cast<std::size_t>(at) < sizeof(line) - sizeof(one); ++i) {
		if (g_stack[i] == last || !IsReturnAddress(g_stack[i], esp) || !DescribeCodeAddress(g_stack[i], one, sizeof(one))) {
			continue;
		}
		last = g_stack[i];
		at += std::snprintf(line + at, sizeof(line) - at, " %s", one);
		++shown;
	}
	g_log("CRASH: return addresses on the stack, the nearest first (stale ones among them):%s", shown == 0 ? " none" : line);
}

void Report(const EXCEPTION_POINTERS* pointers) {
	const EXCEPTION_RECORD& record = *pointers->ExceptionRecord;
	const CONTEXT& context = *pointers->ContextRecord;
	char what[96], where[96];
	cr::DescribeException(record.ExceptionCode, record.NumberParameters, static_cast<UInt32>(record.ExceptionInformation[0]),
	                      static_cast<UInt32>(record.ExceptionInformation[1]), what, sizeof(what));
	NameCode(AddressOf(record.ExceptionAddress), where, sizeof(where));
	const DWORD thread = GetCurrentThreadId();
	g_log("CRASH: %s at %s (code %08X, thread %lu%s)", what, where, static_cast<UInt32>(record.ExceptionCode), thread,
	      thread == g_mainThread ? ", the main thread" : "");
	g_log("CRASH: eax %08X ebx %08X ecx %08X edx %08X esi %08X edi %08X ebp %08X esp %08X eip %08X", context.Eax, context.Ebx, context.Ecx,
	      context.Edx, context.Esi, context.Edi, context.Ebp, context.Esp, context.Eip);
	WriteStack(context.Esp);
	WriteState();
}

// A fault in the report itself must not keep the crash from the filter behind it.
void ReportGuarded(const EXCEPTION_POINTERS* pointers) {
	__try {
		Report(pointers);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		g_log("CRASH: the report ended early (exception %08X in it)", static_cast<UInt32>(GetExceptionCode()));
	}
}

LONG WINAPI Filter(EXCEPTION_POINTERS* pointers) {
	const cr::Turn turn = cr::Arrive(g_gate, GetCurrentThreadId());
	const auto next = reinterpret_cast<LPTOP_LEVEL_EXCEPTION_FILTER>(
	    cr::Next(turn.visit, reinterpret_cast<std::uintptr_t>(g_late), reinterpret_cast<std::uintptr_t>(g_early)));
	if (turn.task == cr::Task::kReport) {
		ReportGuarded(pointers);
		char name[96] = "nobody";
		if (next != nullptr) {
			NameCode(AddressOf(reinterpret_cast<const void*>(next)), name, sizeof(name));
		}
		g_log("CRASH: handed on to %s. Please send this file with your report; the game's next start moves it to the folder OBNG-logs", name);
		g_written.store(true, std::memory_order_release);
	} else if (turn.task == cr::Task::kWait) {
		for (DWORD waited = 0; waited < kWaitMs && !g_written.load(std::memory_order_acquire); waited += 10) {
			Sleep(10);
		}
	}
	return next != nullptr ? next(pointers) : EXCEPTION_CONTINUE_SEARCH;
}

// Whether OBNG's filter is the process's now. A crash logger may have closed SetUnhandledExceptionFilter to others.
bool Holds() {
	return SetUnhandledExceptionFilter(&Filter) == &Filter;
}

void Step() {
	const bool first = g_stepMs.load(std::memory_order_relaxed) == 0;
	g_stepMs.store(GetTickCount64(), std::memory_order_relaxed);
	if (!first) {
		return;
	}
	g_mainThread = GetCurrentThreadId();
	const LPTOP_LEVEL_EXCEPTION_FILTER found = SetUnhandledExceptionFilter(&Filter);
	if (found == &Filter) {
		return;
	}
	g_late = found;
	char name[96] = "none";
	if (found != nullptr) {
		NameCode(AddressOf(reinterpret_cast<const void*>(found)), name, sizeof(name));
	}
	g_log("Crash report: another filter stood over OBNG's at the first update step (%s) - %s", name,
	      Holds() ? "OBNG's is before it again and hands on to it" : "it stays, OBNG writes only what it hands on");
}

}  // namespace

void InstallCrashReport(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	if (GetPrivateProfileIntA("Log", "CrashReport", 1, iniPath) == 0) {
		log("Crash report: off ([Log] CrashReport)");
		return;
	}
	g_log = log;
	g_loadedMs = GetTickCount64();
	g_early = SetUnhandledExceptionFilter(&Filter);
	char name[96] = "none";
	if (g_early != nullptr) {
		NameCode(AddressOf(reinterpret_cast<const void*>(g_early)), name, sizeof(name));
	}
	log("Crash report: %s; the filter before it: %s", Holds() ? "on, a crash is written into this file" : "another plugin keeps the crash filter to itself", name);
	if (!AddStepHook(&Step, "the crash report's clock", log)) {
		log("Crash report: no step hook - a plugin that sets its own filter after OBNG hides the crash from it");
	}
}

}  // namespace obng::plugin
