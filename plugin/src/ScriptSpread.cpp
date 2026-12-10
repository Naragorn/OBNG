#include "ScriptSpread.h"

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "engine/script/ScriptSpreadLogic.h"

namespace obng::plugin {

namespace {

namespace ss = obng::engine::script::script_spread;

// Read 2026-12-10 in Oblivion.exe 1.2.416 (objdump; names from tes4decomp, re/symbols/tes4decomp.csv). Each entry's
// bytes are whole instructions with nothing relative in them.
// - TES::RunScripts 0x004402F0, __thiscall(tes), RET: `cmp byte [00B33A58],0` - its own flag against re-entry.
// - TESQuest::RunScript 0x00529AA0, __thiscall(quest), RET: `mov eax,ecx; mov ecx,[eax+1C]`. A form's id at +0x0C.
// - ScriptRunner::GetNextLine 0x00516830, __thiscall(runner, six arguments), RET 18h: `push ecx; mov eax,[esp+14]`.
//   Called by ScriptRunner::Run 0x00517330 before every line.
// - ScriptRunManager::Run 0x00517810, __thiscall(manager, eight arguments): `push ebx; push esi; mov esi,ecx;
//   xor ebx,ebx`. Every run of a script goes through it (Script::Run 0x004FBE00 calls it; a busy runner makes it
//   take a new one).
// - TESObjectCELL::AddReference 0x004D35D0 and RemoveReference 0x004CECD0, __thiscall(cell, reference), RET 4.
// - Script::AddPendingDisabledReference 0x004FBB30, __cdecl(reference): `mov ecx,[esp+4]; test ecx,ecx` - the
//   script command Disable keeps the reference in a list that TES::RunScripts disables at its end.
//   TESObjectREFR::Enable 0x004DD850, __thiscall(reference), RET: `push -1; push <handler>`.
// - TESSaveLoadGame::SaveGame 0x00465130 and LoadGame 0x00465860, __thiscall(game, file, name, bool), RET 0Ch:
//   `push -1; push <handler>`.
// - Interface::GetMenuMode 0x00578F60, bool __cdecl() (CellEvictionSpread.cpp uses it).
constexpr UInt32 kPass = 0x004402F0;
constexpr UInt8 kPassBytes[] = {0x80, 0x3D, 0x58, 0x3A, 0xB3, 0x00, 0x00};
constexpr UInt32 kQuestRun = 0x00529AA0;
constexpr UInt8 kQuestRunBytes[] = {0x8B, 0xC1, 0x8B, 0x48, 0x1C};
constexpr UInt32 kNextLine = 0x00516830;
constexpr UInt8 kNextLineBytes[] = {0x51, 0x8B, 0x44, 0x24, 0x14};
constexpr UInt32 kManagerRun = 0x00517810;
constexpr UInt8 kManagerRunBytes[] = {0x53, 0x56, 0x8B, 0xF1, 0x33, 0xDB};
constexpr UInt32 kAddReference = 0x004D35D0;
constexpr UInt8 kAddReferenceBytes[] = {0x56, 0x8B, 0x74, 0x24, 0x08};
constexpr UInt32 kRemoveReference = 0x004CECD0;
constexpr UInt8 kRemoveReferenceBytes[] = {0x56, 0x57, 0x8B, 0x7C, 0x24, 0x0C};
constexpr UInt32 kPendingDisable = 0x004FBB30;
constexpr UInt8 kPendingDisableBytes[] = {0x8B, 0x4C, 0x24, 0x04, 0x85, 0xC9};
constexpr UInt32 kEnable = 0x004DD850;
constexpr UInt8 kEnableBytes[] = {0x6A, 0xFF, 0x68, 0xEB, 0xA7, 0x9C, 0x00};
constexpr UInt32 kSaveGame = 0x00465130;
constexpr UInt8 kSaveGameBytes[] = {0x6A, 0xFF, 0x68, 0x4B, 0xE7, 0x9A, 0x00};
constexpr UInt32 kLoadGame = 0x00465860;
constexpr UInt8 kLoadGameBytes[] = {0x6A, 0xFF, 0x68, 0x97, 0xE7, 0x9A, 0x00};
constexpr UInt32 kIsMenuMode = 0x00578F60;
constexpr UInt32 kFormId = 0x0C;
constexpr unsigned kLinesAClockRead = 4, kMostLines = 80;
constexpr SIZE_T kFiberStackCommit = 0x10000, kFiberStackReserve = 0x200000;

using PassFn = void(__thiscall*)(void* tes);
using QuestRunFn = void(__thiscall*)(void* quest);
using NextLineFn = bool(__thiscall*)(void* runner, UInt32 a, UInt32 b, UInt32 c, UInt32 d, UInt32 e, UInt32 f);
using ManagerRunFn = bool(__thiscall*)(void* manager, void* script, void* owner, void* locals, void* container, UInt32 a, UInt32 b, UInt32 c, float seconds);
using CellListFn = UInt32(__thiscall*)(void* cell, void* reference);
using PendingDisableFn = void(__cdecl*)(void* reference);
using EnableFn = void(__thiscall*)(void* reference);
using SaveLoadFn = bool(__thiscall*)(void* game, void* file, const char* name, UInt32 logStats);
using MenuFn = bool(__cdecl*)();

LogFn g_log = nullptr;
bool g_on = false, g_nested = false;
void* g_originalPass = nullptr;
void* g_originalQuestRun = nullptr;
void* g_originalNextLine = nullptr;
void* g_originalManagerRun = nullptr;
void* g_originalAdd = nullptr;
void* g_originalRemove = nullptr;
void* g_originalPendingDisable = nullptr;
void* g_originalEnable = nullptr;
void* g_originalSave = nullptr;
void* g_originalLoad = nullptr;

// Everything below is the main thread's alone, but the counts' copy for the summary.
DWORD g_mainThread = 0;
void* g_mainFiber = nullptr;
void* g_passFiber = nullptr;
bool g_inFiber = false;       // the main thread runs on the pass's fiber
void* g_tes = nullptr;
ss::Spread g_spread;
UInt32 g_questDepth = 0, g_quest = 0, g_pausedQuest = 0;
UInt32 g_mainScripts = 0;  // script runs under way on the main fiber
UInt32 g_endScript = 0, g_endOwner = 0;  // the other script whose run ended the paused pass, and what it ran on
unsigned g_lineCountdown = kLinesAClockRead, g_lines = 0;
double g_ticksPerMs = 1.0, g_passMs = 0.0, g_turnStartMs = 0.0;
SRWLOCK g_lock = SRWLOCK_INIT;
ss::Counts g_counts;

UInt32 IdOf(const void* form) {
	UInt32 id = 0;
	std::memcpy(&id, static_cast<const UInt8*>(form) + kFormId, sizeof(id));
	return id;
}

double NowMs() {
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	return static_cast<double>(now.QuadPart) / g_ticksPerMs;
}

bool OnMainThread() {
	return g_mainThread != 0 && GetCurrentThreadId() == g_mainThread;
}

// The main fiber gives the thread to the pass's fiber and has it back when the pass is paused or done.
void EnterFiber() {
	g_turnStartMs = NowMs();
	g_inFiber = true;
	SwitchToFiber(g_passFiber);
	g_inFiber = false;
	g_passMs += NowMs() - g_turnStartMs;
}

// On the pass's fiber, at the pass's end; the running turn's time is not in g_passMs yet.
void WritePass(const ss::Finished& pass) {
	const double passMs = g_passMs + (NowMs() - g_turnStartMs);
	AcquireSRWLockExclusive(&g_lock);
	g_counts = g_spread.counts();
	ReleaseSRWLockExclusive(&g_lock);
	if (!pass.spread || g_log == nullptr || g_lines >= kMostLines) {
		return;
	}
	++g_lines;
	char other[64] = "";
	if (pass.ended && pass.cause == ss::Cause::OtherScript) {
		std::snprintf(other, sizeof(other), " (script %08X on %08X)", g_endScript, g_endOwner);
	}
	g_log("Route: script spread - a pass of %.1f ms ran in %u frames (%u pauses, inside quest %08X's script)%s%s%s", passMs, pass.frames, pass.pauses, g_pausedQuest,
	      pass.ended ? "; run to its end early before " : "", pass.ended ? ss::CauseName(pass.cause) : "", other);
}

void CALLBACK PassFiber(void* /*parameter*/) {
	for (;;) {
		reinterpret_cast<PassFn>(g_originalPass)(g_tes);
		WritePass(g_spread.PassDone());
		SwitchToFiber(g_mainFiber);
	}
}

bool HaveFibers() {
	if (g_passFiber != nullptr) {
		return true;
	}
	g_mainFiber = IsThreadAFiber() ? GetCurrentFiber() : ConvertThreadToFiber(nullptr);
	if (g_mainFiber != nullptr) {
		g_passFiber = CreateFiberEx(kFiberStackCommit, kFiberStackReserve, 0, &PassFiber, nullptr);
	}
	if (g_passFiber == nullptr && g_log != nullptr && g_lines < kMostLines) {
		++g_lines;
		g_log("Route: script spread - no fiber (error %lu); the pass runs the game's way", static_cast<unsigned long>(GetLastError()));
	}
	return g_passFiber != nullptr;
}

void __fastcall Pass(void* tes, void* /*edx*/) {
	if (g_mainThread == 0) {
		g_mainThread = GetCurrentThreadId();  // the main loop's call is the first
	}
	const ss::PassCall call = g_spread.OnPassCall(true, OnMainThread(), g_inFiber);
	if (call == ss::PassCall::Original || !HaveFibers()) {
		reinterpret_cast<PassFn>(g_originalPass)(tes);
		return;
	}
	if (call == ss::PassCall::Start) {
		g_tes = tes;
		g_passMs = 0.0;
	}
	g_spread.BeginTurn(NowMs(), reinterpret_cast<MenuFn>(kIsMenuMode)());
	EnterFiber();
}

void __fastcall QuestRun(void* quest, void* /*edx*/) {
	const bool mine = OnMainThread();
	if (mine) {
		++g_questDepth;
		std::memcpy(&g_quest, static_cast<const UInt8*>(quest) + kFormId, sizeof(g_quest));
	}
	reinterpret_cast<QuestRunFn>(g_originalQuestRun)(quest);
	if (mine) {
		--g_questDepth;
	}
}

bool __fastcall NextLine(void* runner, void* /*edx*/, UInt32 a, UInt32 b, UInt32 c, UInt32 d, UInt32 e, UInt32 f) {
	if (g_inFiber && g_questDepth != 0 && OnMainThread() && --g_lineCountdown == 0) {
		g_lineCountdown = kLinesAClockRead;
		if (g_spread.PauseHere(NowMs(), g_questDepth)) {
			g_pausedQuest = g_quest;
			SwitchToFiber(g_mainFiber);  // back here in a later frame, or when the pass must end
		}
	}
	return reinterpret_cast<NextLineFn>(g_originalNextLine)(runner, a, b, c, d, e, f);
}

// A paused pass runs to its end now, on its fiber, before what the caller is about to do.
void EndPaused(ss::Cause cause) {
	if (g_on && g_spread.MustEnd(OnMainThread(), g_inFiber, cause, g_mainScripts)) {
		EnterFiber();
	}
}

bool __fastcall ManagerRun(void* manager, void* /*edx*/, void* script, void* owner, void* locals, void* container, UInt32 a, UInt32 b, UInt32 c, float seconds) {
	const bool mainSide = !g_inFiber && OnMainThread();
	if (mainSide && g_spread.state() == ss::State::Paused) {
		g_endScript = script != nullptr ? IdOf(script) : 0;
		g_endOwner = owner != nullptr ? IdOf(owner) : 0;
	}
	EndPaused(ss::Cause::OtherScript);
	if (mainSide) {
		++g_mainScripts;
	}
	const bool result = reinterpret_cast<ManagerRunFn>(g_originalManagerRun)(manager, script, owner, locals, container, a, b, c, seconds);
	if (mainSide) {
		--g_mainScripts;
	}
	return result;
}

// The pass itself, on its fiber, changes a reference the game draws: no pause from here on (rule 4).
bool ChangedByThePass() {
	if (g_on && g_inFiber && OnMainThread()) {
		g_spread.WorldChanged();
		return true;
	}
	return false;
}

UInt32 __fastcall AddReference(void* cell, void* /*edx*/, void* reference) {
	if (!ChangedByThePass()) {
		EndPaused(ss::Cause::CellList);
	}
	return reinterpret_cast<CellListFn>(g_originalAdd)(cell, reference);
}

UInt32 __fastcall RemoveReference(void* cell, void* /*edx*/, void* reference) {
	if (!ChangedByThePass()) {
		EndPaused(ss::Cause::CellList);
	}
	return reinterpret_cast<CellListFn>(g_originalRemove)(cell, reference);
}

void __cdecl PendingDisable(void* reference) {
	ChangedByThePass();
	reinterpret_cast<PendingDisableFn>(g_originalPendingDisable)(reference);
}

void __fastcall Enable(void* reference, void* /*edx*/) {
	ChangedByThePass();
	reinterpret_cast<EnableFn>(g_originalEnable)(reference);
}

bool __fastcall SaveGame(void* game, void* /*edx*/, void* file, const char* name, UInt32 logStats) {
	EndPaused(ss::Cause::Save);
	return reinterpret_cast<SaveLoadFn>(g_originalSave)(game, file, name, logStats);
}

bool __fastcall LoadGame(void* game, void* /*edx*/, void* file, const char* name, UInt32 logStats) {
	EndPaused(ss::Cause::Load);
	return reinterpret_cast<SaveLoadFn>(g_originalLoad)(game, file, name, logStats);
}

struct Detour {
	const char* name;
	UInt32 address;
	const UInt8* bytes;
	UInt32 length;
	const void* replacement;
	void** original;
};

}  // namespace

void ScriptSpreadBeforeGridMove() {
	EndPaused(ss::Cause::GridMove);
}

void InstallScriptSpread(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	g_log = log;
	const int setting = GetPrivateProfileIntA("Route", "ScriptSpread", 0, iniPath);
	if (setting != 2 && setting != 3) {
		return;
	}
	if (GetPrivateProfileIntA("Route", "GridMovePauseAhead", 0, iniPath) != 2) {
		log("Route: script spread - not installed: it needs [Route] GridMovePauseAhead=2, whose hook tells it of the grid's move");
		return;
	}
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	g_spread = ss::Spread(ss::BudgetOf(GetPrivateProfileIntA("Route", "ScriptSpreadBudgetMs", 2, iniPath)), setting == 3 ? ss::Mode::Nested : ss::Mode::Strict);
	g_nested = setting == 3;
	// The pass's own detour last: until it is in, nothing is ever paused, and the others only pass their calls on.
	const Detour detours[] = {
	    {"ScriptRunManager::Run 0x00517810 (script spread)", kManagerRun, kManagerRunBytes, sizeof(kManagerRunBytes), reinterpret_cast<const void*>(&ManagerRun), &g_originalManagerRun},
	    {"TESObjectCELL::AddReference 0x004D35D0 (script spread)", kAddReference, kAddReferenceBytes, sizeof(kAddReferenceBytes), reinterpret_cast<const void*>(&AddReference), &g_originalAdd},
	    {"TESObjectCELL::RemoveReference 0x004CECD0 (script spread)", kRemoveReference, kRemoveReferenceBytes, sizeof(kRemoveReferenceBytes), reinterpret_cast<const void*>(&RemoveReference), &g_originalRemove},
	    {"Script::AddPendingDisabledReference 0x004FBB30 (script spread)", kPendingDisable, kPendingDisableBytes, sizeof(kPendingDisableBytes), reinterpret_cast<const void*>(&PendingDisable), &g_originalPendingDisable},
	    {"TESObjectREFR::Enable 0x004DD850 (script spread)", kEnable, kEnableBytes, sizeof(kEnableBytes), reinterpret_cast<const void*>(&Enable), &g_originalEnable},
	    {"TESSaveLoadGame::SaveGame 0x00465130 (script spread)", kSaveGame, kSaveGameBytes, sizeof(kSaveGameBytes), reinterpret_cast<const void*>(&SaveGame), &g_originalSave},
	    {"TESSaveLoadGame::LoadGame 0x00465860 (script spread)", kLoadGame, kLoadGameBytes, sizeof(kLoadGameBytes), reinterpret_cast<const void*>(&LoadGame), &g_originalLoad},
	    {"TESQuest::RunScript 0x00529AA0 (script spread)", kQuestRun, kQuestRunBytes, sizeof(kQuestRunBytes), reinterpret_cast<const void*>(&QuestRun), &g_originalQuestRun},
	    {"ScriptRunner::GetNextLine 0x00516830 (script spread)", kNextLine, kNextLineBytes, sizeof(kNextLineBytes), reinterpret_cast<const void*>(&NextLine), &g_originalNextLine},
	    {"TES::RunScripts 0x004402F0 (script spread)", kPass, kPassBytes, sizeof(kPassBytes), reinterpret_cast<const void*>(&Pass), &g_originalPass},
	};
	for (const Detour& d : detours) {
		if (!InstallEntryDetour(d.name, d.address, d.bytes, d.length, d.replacement, d.original, log, DetourRole::Route)) {
			log("Route: script spread - not on: %s could not be hooked; the hooks made before it pass their calls on", d.name);
			return;
		}
	}
	g_on = true;
	log("Route: script spread (on, an experiment) - a quest's script that runs longer than %.1f ms of its frame is paused between two lines and goes on in the "
	    "next frame - until it changes a reference the game draws; a paused one runs to its end before %sa cell's reference list changes, the grid moves, a "
	    "save, a load, and in menu mode%s",
	    g_spread.budgetMs(), g_nested ? "" : "another script runs, ", g_nested ? "; other scripts' runs go ahead beside it" : "");
}

void LogScriptSpreadSummary() {
	if (!g_on || g_log == nullptr) {
		return;
	}
	AcquireSRWLockExclusive(&g_lock);
	const ss::Counts c = g_counts;
	ReleaseSRWLockExclusive(&g_lock);
	if (c.spread == 0) {
		return;
	}
	const auto ended = [&c](ss::Cause cause) { return c.ended[static_cast<std::uint8_t>(cause)]; };
	g_log("Route: script spread (on) - since the start %llu of %llu script passes spread over frames (%llu pauses, the longest over %u frames); run to their end "
	      "early: %llu before another script's run, %llu before a cell's list changed, %llu before the grid's move, %llu before a save, %llu before a load, %llu in "
	      "menu mode; %llu other scripts' runs went ahead beside a paused pass, %llu changes inside such a run let through; %llu passes not paused (again) "
	      "after they changed a drawn reference",
	      c.spread, c.passes, c.pauses, c.mostFrames, ended(ss::Cause::OtherScript), ended(ss::Cause::CellList), ended(ss::Cause::GridMove), ended(ss::Cause::Save),
	      ended(ss::Cause::Load), ended(ss::Cause::Menu), c.nested, c.letThrough, c.closed);
}

}  // namespace obng::plugin
