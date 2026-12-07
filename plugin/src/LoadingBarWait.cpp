#include "LoadingBarWait.h"

#include <windows.h>

#include <intrin.h>
#include <cstring>

#include "LoadingBarWaitLogic.h"
#include "Memory.h"
#include "Types.h"

namespace obng::plugin {

namespace {

namespace lbw = obng::plugin::loading_bar_wait;

// Read 2026-12-07 (Oblivion.exe.Backup, md5 cdd2f0c5...): WaitForBar 0x005ADB40 is cdecl, no arguments, ret: push esi;
// push 3EFh; call 0x00589B70 (the menu's tile by class), mov ecx,esi; call 0x005898F0 (its menu); the real percentage at
// menu+0x3C, the shown one at +0x60, the waiting flag at +0x70; "push 0; call 0x005AD980; add esp,4" at 0x005ADBA4 is the
// loop's one step. ChaseBarUpdate's chased percentage is at menu+0x64 (its reads at 0x005AD9xx).
constexpr UInt32 kWaitForBar = 0x005ADB40;
constexpr UInt8 kWaitForBarBytes[] = {0x56, 0x68, 0xEF, 0x03, 0x00, 0x00};  // push esi; push 0x3EF
constexpr UInt32 kStepSite = 0x005ADBA4;
constexpr UInt8 kStepSiteBytes[] = {0xE8, 0xD7, 0xFD, 0xFF, 0xFF};  // call 0x005AD980
constexpr UInt32 kChaseBarUpdate = 0x005AD980;
constexpr UInt32 kMenuByClass = 0x00589B70;  // __cdecl(class) -> tile
constexpr UInt32 kTileMenu = 0x005898F0;     // __thiscall(tile) -> menu
constexpr UInt32 kLoadingMenuClass = 0x3EF;
constexpr UInt32 kReal = 0x3C;
constexpr UInt32 kShown = 0x60;
constexpr UInt32 kChased = 0x64;
constexpr UInt32 kWaiting = 0x70;

using WaitFn = void(__cdecl*)();
using StepFn = void(__cdecl*)(UInt32 force);
using MenuByClassFn = void*(__cdecl*)(UInt32 menuClass);
using TileMenuFn = void*(__fastcall*)(void* tile, void* edx);

WaitFn g_original = nullptr;
lbw::Mode g_mode = lbw::Mode::kOff;
lbw::Tally g_tally;
lbw::Counts g_last;
LogFn g_log = nullptr;
bool g_installed = false;
double g_ticksPerMs = 0.0;
DWORD g_waitThread = 0;

UInt8* LoadingMenu() {
	void* const tile = reinterpret_cast<MenuByClassFn>(kMenuByClass)(kLoadingMenuClass);
	return tile != nullptr ? static_cast<UInt8*>(reinterpret_cast<TileMenuFn>(kTileMenu)(tile, nullptr)) : nullptr;
}

template <class T>
T& Field(UInt8* menu, UInt32 offset) {
	return *reinterpret_cast<T*>(menu + offset);
}

UInt64 Now() {
	LARGE_INTEGER t;
	QueryPerformanceCounter(&t);
	return static_cast<UInt64>(t.QuadPart);
}

void __cdecl WaitReplacement() {
	UInt8* const menu = LoadingMenu();
	if (menu == nullptr) {
		g_original();  // the game's own refusal (no loading menu): nothing to time
		return;
	}
	g_waitThread = GetCurrentThreadId();
	g_tally.BeginLoad(lbw::CallerOf(static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(_ReturnAddress()))), Field<int>(menu, kShown));
	const UInt64 from = Now();
	g_original();
	g_tally.EndLoad(Now() - from, Field<int>(menu, kShown));
}

// The loop's call of ChaseBarUpdate: counted and timed, and under "on" the chased percentage brought to the real one first.
void __cdecl StepReplacement(UInt32 force) {
	UInt8* const menu = GetCurrentThreadId() == g_waitThread ? LoadingMenu() : nullptr;
	if (menu == nullptr) {
		reinterpret_cast<StepFn>(kChaseBarUpdate)(force);
		return;
	}
	const int before = Field<int>(menu, kShown);
	const int set = lbw::ChaseToSet(g_mode, Field<UInt8>(menu, kWaiting) != 0, Field<int>(menu, kReal), Field<int>(menu, kChased));
	if (set != lbw::kNoChange) {
		Field<int>(menu, kChased) = set;
	}
	const UInt64 from = Now();
	reinterpret_cast<StepFn>(kChaseBarUpdate)(force);
	const UInt64 took = Now() - from;
	UInt8* const after = LoadingMenu();  // the step may have ended the menu (it does not, but the pointer is not kept across it)
	g_tally.Step(took, after != nullptr && lbw::StepDrew(before, Field<int>(after, kShown)));
}

bool PatchStepSite() {
	if (!Verify(kStepSite, kStepSiteBytes, sizeof(kStepSiteBytes))) {
		return false;
	}
	UInt8 patch[5] = {0xE8};
	const UInt32 rel = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&StepReplacement)) - (kStepSite + 5);
	std::memcpy(patch + 1, &rel, 4);
	return SafeWrite(kStepSite, patch, sizeof(patch));
}

}  // namespace

void InstallLoadingBarWait(const char* iniPath, LogFn log) {
	const lbw::Mode mode = iniPath != nullptr ? lbw::ModeFromIni(static_cast<int>(GetPrivateProfileIntA("Route", "LoadingBarWait", 0, iniPath))) : lbw::Mode::kOff;
	if (g_installed || mode == lbw::Mode::kOff) {
		return;
	}
	if (!Verify(kStepSite, kStepSiteBytes, sizeof(kStepSiteBytes))) {
		log("Route: loading bar wait - the call at %08X is not the game's own; not routed", kStepSite);
		return;
	}
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	g_mode = mode;
	g_log = log;
	if (!InstallEntryDetour("LoadingMenu::WaitForBar 0x005ADB40", kWaitForBar, kWaitForBarBytes, sizeof(kWaitForBarBytes),
	                        reinterpret_cast<const void*>(&WaitReplacement), reinterpret_cast<void**>(&g_original), log, DetourRole::Route)) {
		return;
	}
	g_installed = true;
	if (!PatchStepSite()) {
		log("Route: loading bar wait - the loop's call at %08X could not be taken over: the waits are timed, the steps not counted%s", kStepSite,
		    mode == lbw::Mode::kOn ? " and the bar is not moved" : "");
		return;
	}
	log("Route: loading bar wait (%s) - %s", lbw::ModeName(mode),
	    mode == lbw::Mode::kOn ? "the bar goes to the real percentage before the loop's first step: the loading bar jumps to 100 (a visible change)"
	                           : "the game's own loop, timed and counted per caller");
}

void LogLoadingBarWaitSummary() {
	if (!g_installed || g_log == nullptr) {
		return;
	}
	const lbw::Counts now = g_tally.Total();
	const lbw::Counts window = lbw::Window(now, g_last);
	g_last = now;
	if (window.loads == 0) {
		return;
	}
	char line[500];
	lbw::FormatSummary(window, g_mode, g_ticksPerMs, line, sizeof(line));
	g_log("%s", line);
}

}  // namespace obng::plugin
