#include "PluginFlushSkip.h"

#include <windows.h>

#include <tlhelp32.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "StepHooks.h"
#include "engine/io/ImportSlotLogic.h"

namespace obng::plugin {

namespace {

namespace isl = obng::engine::io::import_slot;

using FlushFn = BOOL(WINAPI*)(HANDLE);

constexpr unsigned kMostModules = 64;
// The modules are patched at this update step: every plugin is loaded by then, and a plugin loaded later (none
// does) keeps its own flush.
constexpr unsigned kPatchAtStep = 1;

LogFn g_log = nullptr;
isl::Mode g_mode = isl::Mode::Off;
FlushFn g_real = nullptr;
bool g_patched = false;
std::atomic<unsigned> g_calls{0};
std::atomic<unsigned> g_mainCalls{0};
std::atomic<unsigned long long> g_ticks{0};
std::atomic<unsigned long long> g_longestTicks{0};
DWORD g_mainThread = 0;
double g_ticksPerMs = 10000.0;
unsigned g_summaryCalls = 0;

// In place of a plugin's FlushFileBuffers. Skip: success at once. Measure: the real flush, timed.
BOOL WINAPI Flush(HANDLE file) {
	g_calls.fetch_add(1, std::memory_order_relaxed);
	if (GetCurrentThreadId() == g_mainThread) {
		g_mainCalls.fetch_add(1, std::memory_order_relaxed);
	}
	if (g_mode == isl::Mode::Skip) {
		return TRUE;
	}
	LARGE_INTEGER t0, t1;
	QueryPerformanceCounter(&t0);
	const BOOL result = g_real(file);
	QueryPerformanceCounter(&t1);
	const unsigned long long ticks = static_cast<unsigned long long>(t1.QuadPart - t0.QuadPart);
	g_ticks.fetch_add(ticks, std::memory_order_relaxed);
	unsigned long long longest = g_longestTicks.load(std::memory_order_relaxed);
	while (ticks > longest && !g_longestTicks.compare_exchange_weak(longest, ticks, std::memory_order_relaxed)) {
	}
	return result;
}

// One module's import of the flush pointed at Flush; false when it has none or holds another address there.
bool PatchModule(const MODULEENTRY32& module) {
	const auto* image = reinterpret_cast<const UInt8*>(module.modBaseAddr);
	const UInt32 slot = isl::FindImportSlot(image, module.modBaseSize, "kernel32.dll", "FlushFileBuffers");
	if (slot == isl::kNotFound) {
		return false;
	}
	auto* address = reinterpret_cast<FlushFn*>(module.modBaseAddr + slot);
	if (*address != g_real) {
		return false;  // already somebody else's
	}
	DWORD old = 0;
	if (!VirtualProtect(address, sizeof(*address), PAGE_READWRITE, &old)) {
		return false;
	}
	*address = &Flush;
	VirtualProtect(address, sizeof(*address), old, &old);
	return true;
}

void PatchPlugins() {
	const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, 0);
	if (snapshot == INVALID_HANDLE_VALUE) {
		g_log("Route: plugin flush skip - no module list; nothing patched");
		return;
	}
	char names[900];
	int at = 0;
	unsigned plugins = 0, patched = 0;
	names[0] = '\0';
	MODULEENTRY32 module;
	module.dwSize = sizeof(module);
	for (BOOL more = Module32First(snapshot, &module); more && plugins < kMostModules; more = Module32Next(snapshot, &module)) {
		if (!isl::IsObsePluginPath(module.szExePath)) {
			continue;
		}
		++plugins;
		if (PatchModule(module)) {
			++patched;
			if (static_cast<std::size_t>(at) < sizeof(names) - 80) {
				at += std::snprintf(names + at, sizeof(names) - at, "%s%s", at != 0 ? ", " : "", module.szModule);
			}
		}
	}
	CloseHandle(snapshot);
	g_log("Route: plugin flush skip (%s) - %u of %u OBSE plugins import FlushFileBuffers; theirs is %s: %s",
	      g_mode == isl::Mode::Skip ? "skip" : "measure", patched, plugins,
	      g_mode == isl::Mode::Skip ? "answered at once from now on" : "timed and counted, nothing else changed", names);
}

void Step() {
	static unsigned s_steps = 0;
	if (g_patched) {
		return;
	}
	if (++s_steps >= kPatchAtStep) {
		g_patched = true;
		g_mainThread = GetCurrentThreadId();
		PatchPlugins();
	}
}

}  // namespace

void InstallPluginFlushSkip(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	g_log = log;
	g_mode = isl::ModeOf(GetPrivateProfileIntA("Route", "PluginFlushSkip", 0, iniPath));
	if (g_mode == isl::Mode::Off) {
		return;
	}
	const HMODULE kernel = GetModuleHandleA("kernel32.dll");
	g_real = kernel != nullptr ? reinterpret_cast<FlushFn>(GetProcAddress(kernel, "FlushFileBuffers")) : nullptr;
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	if (g_real == nullptr || !AddStepHook(&Step, "the plugin flush skip's patch at the first step", log)) {
		log("Route: plugin flush skip - not installed (no FlushFileBuffers or no step hook)");
		g_mode = isl::Mode::Off;
	}
}

void LogPluginFlushSkipSummary() {
	const unsigned calls = g_calls.load(std::memory_order_relaxed);
	if (g_mode == isl::Mode::Off || g_log == nullptr || calls == g_summaryCalls) {
		return;
	}
	g_summaryCalls = calls;
	if (g_mode == isl::Mode::Skip) {
		g_log("Route: plugin flush skip (skip) - %u flushes answered at once, %u of them on the main thread (since the start)", calls,
		      g_mainCalls.load(std::memory_order_relaxed));
		return;
	}
	g_log("Route: plugin flush skip (measure) - %u flushes, %u of them on the main thread, %.1f ms in all, the longest %.2f ms (since the start)", calls,
	      g_mainCalls.load(std::memory_order_relaxed), static_cast<double>(g_ticks.load(std::memory_order_relaxed)) / g_ticksPerMs,
	      static_cast<double>(g_longestTicks.load(std::memory_order_relaxed)) / g_ticksPerMs);
}

}  // namespace obng::plugin
