#include "WanderSearch.h"

#include <windows.h>

#include <cstring>

#include "Memory.h"
#include "StepHooks.h"
#include "Types.h"
#include "WanderSearchLogic.h"

namespace obng::plugin {

namespace {

namespace ws = obng::plugin::wander_search;

// Read 2026-11-30: in the wander 0x006384B0 the call at 0x0063910A (E8 81 DA E0 FF) runs the reference search
// 0x00446B90 - ECX the TES object [0x00B33A98], seven arguments, callee cleans (ret 1Ch) - with the furniture
// callback 0x0062EAA0; its result is not read, the callback leaves the piece found at 0x00B3B928. The frame's
// decision flag is the byte at 0x00B3B935 (cleared at 0x00677EC0's start).
constexpr UInt32 kCallSite = 0x0063910A;
constexpr UInt8 kCallBytes[] = {0xE8, 0x81, 0xDA, 0xE0, 0xFF};
constexpr UInt32 kSearch = 0x00446B90;
constexpr UInt32 kDecidedFlag = 0x00B3B935;

using SearchFn = UInt32(__fastcall*)(void* tes, void* edx, UInt32 cell, const float* at, float radius, const float* other, float otherRadius,
                                     void* callback, UInt32 context);

ws::State g_state;
ws::Counts g_last;
LogFn g_log = nullptr;
bool g_installed = false;
double g_ticksPerMs = 0.0;
volatile LONG g_frames = 0;
LONG g_lastFrames = 0;

void BeforeStep() { InterlockedIncrement(&g_frames); }

UInt32 __fastcall Search(void* tes, void* /*edx*/, UInt32 cell, const float* at, float radius, const float* other, float otherRadius, void* callback,
                         UInt32 context) {
	const bool decided = *reinterpret_cast<volatile const UInt8*>(static_cast<std::uintptr_t>(kDecidedFlag)) != 0;
	if (!g_state.Runs(decided)) {
		return 0;  // nothing found: the wander goes on as it does when the search finds no piece and the decision is taken
	}
	LARGE_INTEGER from;
	LARGE_INTEGER to;
	QueryPerformanceCounter(&from);
	const UInt32 result = reinterpret_cast<SearchFn>(static_cast<std::uintptr_t>(kSearch))(tes, nullptr, cell, at, radius, other, otherRadius, callback, context);
	QueryPerformanceCounter(&to);
	g_state.Took(static_cast<unsigned long long>(to.QuadPart - from.QuadPart));
	return result;
}

}  // namespace

void InstallWanderSearch(const char* iniPath, LogFn log) {
	const ws::Rule rule = iniPath != nullptr ? ws::RuleFromIni(static_cast<int>(GetPrivateProfileIntA("Route", "WanderSearch", 0, iniPath))) : ws::Rule::kOff;
	if (g_installed || rule == ws::Rule::kOff) {
		return;
	}
	if (!Verify(kCallSite, kCallBytes, sizeof(kCallBytes))) {
		char bytes[32];
		DescribeBytes(kCallSite, bytes, sizeof(bytes));
		log("Route wander search: the call at %08X reads %s, not the game's own bytes; the wander stays as it is", kCallSite, bytes);
		return;
	}
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	g_state.Set(rule);
	g_log = log;
	UInt8 patch[5] = {0xE8, 0, 0, 0, 0};
	const UInt32 rel = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&Search)) - (kCallSite + 5);
	std::memcpy(patch + 1, &rel, 4);
	if (!SafeWrite(kCallSite, patch, sizeof(patch))) {
		log("Route wander search: the call at %08X could not be patched; the wander stays as it is", kCallSite);
		return;
	}
	g_installed = true;
	AddStepHook(&BeforeStep, "the wander search's frame count", log);
	log("Route wander search: on (%s) - the wander's search for furniture at %08X", ws::RuleName(rule), kCallSite);
}

void LogWanderSearchSummary() {
	if (!g_installed || g_log == nullptr) {
		return;
	}
	const ws::Counts now = g_state.Total();  // read while the main thread counts: a window may be a search apart
	const LONG frames = g_frames;
	char line[400];
	ws::FormatSummary(ws::Window(now, g_last), g_state.Now(), static_cast<std::uint64_t>(frames - g_lastFrames), g_ticksPerMs, line, sizeof(line));
	g_last = now;
	g_lastFrames = frames;
	g_state.NextWindow();
	g_log("%s", line);
}

}  // namespace obng::plugin
