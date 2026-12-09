#include "ScriptRunProbe.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace obng::plugin {

namespace {

// Read 2026-12-09 (objdump; tes4decomp TESScriptRunManager.cpp:62): ScriptRunner::Run 0x00517330,
// __thiscall(runner, Script*, TESObjectREFR* owner, locals, container, bool, bool, bool, float), RET 0x20; the entry
// push -1; push 0x009B735B (seven bytes). A form's id at +0x0C.
constexpr UInt32 kRun = 0x00517330;
constexpr UInt8 kRunBytes[] = {0x6A, 0xFF, 0x68, 0x5B, 0x73, 0x9B, 0x00};
constexpr UInt32 kFormId = 0x0C;
constexpr unsigned kMostLines = 400, kScripts = 512;

using RunFn = bool(__thiscall*)(void* runner, void* script, void* owner, void* locals, void* container, UInt32 a, UInt32 b, UInt32 c, float seconds);

struct Total {
	UInt32 script = 0;
	unsigned long long runs = 0;
	long long ticks = 0, longest = 0;
};

LogFn g_log = nullptr;
bool g_on = false;
void* g_original = nullptr;
double g_ticksPerMs = 1.0, g_leastMs = 2.0;
SRWLOCK g_lock = SRWLOCK_INIT;
Total g_totals[kScripts];
unsigned g_count = 0, g_lines = 0;

UInt32 IdOf(const void* form) {
	UInt32 id = 0;
	if (form != nullptr) {
		std::memcpy(&id, static_cast<const UInt8*>(form) + kFormId, sizeof(id));
	}
	return id;
}

bool __fastcall Run(void* runner, void* /*edx*/, void* script, void* owner, void* locals, void* container, UInt32 a, UInt32 b, UInt32 c, float seconds) {
	LARGE_INTEGER t0, t1;
	QueryPerformanceCounter(&t0);
	const bool result = reinterpret_cast<RunFn>(g_original)(runner, script, owner, locals, container, a, b, c, seconds);
	QueryPerformanceCounter(&t1);
	const long long ticks = t1.QuadPart - t0.QuadPart;
	const UInt32 id = IdOf(script);
	bool line = false;
	AcquireSRWLockExclusive(&g_lock);
	unsigned at = 0;
	while (at < g_count && g_totals[at].script != id) {
		++at;
	}
	if (at == g_count && g_count < kScripts) {
		g_totals[g_count++].script = id;
	}
	if (at < g_count) {
		++g_totals[at].runs;
		g_totals[at].ticks += ticks;
		g_totals[at].longest = std::max(g_totals[at].longest, ticks);
	}
	if (static_cast<double>(ticks) / g_ticksPerMs >= g_leastMs && g_lines < kMostLines) {
		++g_lines;
		line = true;
	}
	ReleaseSRWLockExclusive(&g_lock);
	if (line && g_log != nullptr) {
		g_log("Probe: slow script - script %08X on %08X took %.1f ms, thread %lu, ending at tick %lld", id, IdOf(owner),
		      static_cast<double>(ticks) / g_ticksPerMs, static_cast<unsigned long>(GetCurrentThreadId()), static_cast<long long>(t1.QuadPart));
	}
	return result;
}

}  // namespace

void InstallScriptRunProbe(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	g_log = log;
	const int least = GetPrivateProfileIntA("Probe", "ScriptRuns", 0, iniPath);
	if (least <= 0) {
		return;
	}
	g_leastMs = static_cast<double>(least);
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	g_on = InstallEntryDetour("ScriptRunner::Run 0x00517330 (script run probe)", kRun, kRunBytes, sizeof(kRunBytes), reinterpret_cast<const void*>(&Run),
	                          &g_original, log, DetourRole::Shadow);
}

void LogScriptRunProbeSummary() {
	if (!g_on || g_log == nullptr) {
		return;
	}
	static Total copy[kScripts];
	AcquireSRWLockExclusive(&g_lock);
	const unsigned count = g_count;
	std::memcpy(copy, g_totals, sizeof(Total) * count);
	ReleaseSRWLockExclusive(&g_lock);
	std::sort(copy, copy + count, [](const Total& x, const Total& y) { return x.ticks > y.ticks; });
	for (unsigned i = 0; i < count && i < 12; ++i) {
		g_log("Probe: script runs - script %08X: %llu runs, %.1f ms in all, the longest %.2f ms", copy[i].script, copy[i].runs,
		      static_cast<double>(copy[i].ticks) / g_ticksPerMs, static_cast<double>(copy[i].longest) / g_ticksPerMs);
	}
}

}  // namespace obng::plugin
