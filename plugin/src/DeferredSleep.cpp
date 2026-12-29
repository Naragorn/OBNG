#include "DeferredSleep.h"

#include <windows.h>

#include "DeferredSleepLogic.h"
#include "Types.h"

namespace obng::plugin {

namespace {

namespace ds = obng::plugin::deferred_sleep;

// Read 2026-11-30: mov eax,[0x00B350E8]; test eax,eax; je ret; cmp eax,14h; jbe +0Ah; mov eax,14h;
// mov [0x00B350E8],eax; push eax; call [Sleep]; mov dword [0x00B350E8],0; ret. No arguments, called from the update
// step at 0x0040D893 on the main thread, which is also the only thread that adds to the counter (0x00683420 under
// the process manager's update).
constexpr UInt32 kDeferredSleep = 0x00498F00;
constexpr UInt8 kDeferredSleepBytes[] = {0xA1, 0xE8, 0x50, 0xB3, 0x00};  // mov eax,[0x00B350E8]
constexpr UInt32 kPendingMs = 0x00B350E8;

using SleepFn = void(__cdecl*)();

SleepFn g_original = nullptr;
ds::State g_state;
ds::Counts g_last;
LogFn g_log = nullptr;
bool g_installed = false;
double g_ticksPerMs = 0.0;

void __cdecl Replacement() {
	volatile UInt32* const pending = reinterpret_cast<volatile UInt32*>(static_cast<std::uintptr_t>(kPendingMs));
	const UInt32 asked = *pending;
	if (!g_state.Sleeps(asked)) {
		*pending = 0;  // nothing asked, or no sleep: the counter starts over as the original leaves it
		return;
	}
	LARGE_INTEGER from;
	LARGE_INTEGER to;
	QueryPerformanceCounter(&from);
	g_original();
	QueryPerformanceCounter(&to);
	g_state.Took(static_cast<unsigned long long>(to.QuadPart - from.QuadPart));
}

}  // namespace

void InstallDeferredSleep(const char* iniPath, LogFn log) {
	const ds::Rule rule = iniPath != nullptr ? ds::RuleFromIni(static_cast<int>(GetPrivateProfileIntA("Route", "DeferredSleep", 0, iniPath))) : ds::Rule::kOff;
	if (g_installed || rule == ds::Rule::kOff) {
		return;
	}
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	g_state.Set(rule);
	g_log = log;
	g_installed = InstallEntryDetour("the update step's deferred sleep 0x00498F00", kDeferredSleep, kDeferredSleepBytes, sizeof(kDeferredSleepBytes),
	                                 reinterpret_cast<const void*>(&Replacement), reinterpret_cast<void**>(&g_original), log, DetourRole::Route);
	if (g_installed) {
		log("Route: deferred sleep (%s) - the sleep the update step makes while the path builder's thread has a request", ds::RuleName(rule));
	}
}

bool ClearsDeferredSleep() { return g_installed && g_state.AlwaysClears(); }

void LogDeferredSleepSummary() {
	if (!g_installed || g_log == nullptr) {
		return;
	}
	const ds::Counts now = g_state.Total();  // read while the main thread counts: a window may be one step apart
	char line[400];
	ds::FormatSummary(ds::Window(now, g_last), g_state.Now(), g_ticksPerMs, line, sizeof(line));
	g_last = now;
	g_state.NextWindow();
	g_log("%s", line);
}

}  // namespace obng::plugin
