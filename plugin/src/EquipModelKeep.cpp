#include "EquipModelKeep.h"

#include <windows.h>

#include <intrin.h>

#include <cstdint>
#include <cstring>
#include <string>

#include "StepHooks.h"
#include "engine/loading/EquipModelKeepLogic.h"
#include "engine/loading/PlayGateLogic.h"

namespace obng::plugin {

namespace {

namespace emk = obng::engine::loading::equip_model_keep;

// Read 2026-12-09 in Oblivion.exe 1.2.416 (objdump; tes4decomp ModelLoader.cpp:4466): ModelLoader::LoadFile,
// __thiscall(loader, const char* path, bool marker, LOD fade mult, bool prepare) -> NiNode*, RET 0x10; the entry
// push -1; push 0x009AC908 (seven bytes). The loader: [0x00B33A0C]?? is not needed - the first call's ECX is kept.
constexpr UInt32 kLoadFile = 0x00439EB0;
constexpr UInt8 kLoadFileBytes[] = {0x6A, 0xFF, 0x68, 0x08, 0xC9, 0x9A, 0x00};
constexpr char kListFile[] = "OBNG-models.txt";

using LoadFileFn = void*(__thiscall*)(void* loader, const char* path, UInt32 marker, UInt32 lodMult, UInt32 prepare);

LogFn g_log = nullptr;
bool g_on = false;
void* g_original = nullptr;
volatile DWORD g_mainThread = 0;
void* volatile g_loader = nullptr;  // the loader as LoadFile's first call had it
bool g_startDone = false;
unsigned g_othersNamed = 0;
obng::engine::loading::play_gate::Gate g_play;  // the main thread's alone
emk::List g_list;  // the main thread's alone, after the install
SRWLOCK g_lock = SRWLOCK_INIT;
unsigned long long g_kept = 0, g_atStart = 0, g_atStartFailed = 0, g_seen = 0;
double g_keptMs = 0.0, g_startMs = 0.0, g_ticksPerMs = 1.0;

double Ms(const LARGE_INTEGER& from, const LARGE_INTEGER& to) { return static_cast<double>(to.QuadPart - from.QuadPart) / g_ticksPerMs; }
double NowMs(const LARGE_INTEGER& at) { return static_cast<double>(at.QuadPart) / g_ticksPerMs; }

void WriteList() {
	const HANDLE file = CreateFileA(kListFile, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) {
		return;
	}
	for (std::size_t i = 0; i < g_list.Size(); ++i) {
		char line[emk::kPathSize + 32];
		const int length = emk::FormatLine(g_list.At(i), line, sizeof(line));
		DWORD written = 0;
		if (length > 0) {
			WriteFile(file, line, static_cast<DWORD>(length), &written, nullptr);
		}
	}
	CloseHandle(file);
}

void ReadList() {
	const HANDLE file = CreateFileA(kListFile, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) {
		return;
	}
	char text[16384];
	DWORD read = 0;
	if (ReadFile(file, text, sizeof(text) - 1, &read, nullptr)) {
		text[read] = '\0';
		emk::Parse(text, g_list);
	}
	CloseHandle(file);
}

void* __fastcall LoadFile(void* loader, void* /*edx*/, const char* path, UInt32 marker, UInt32 lodMult, UInt32 prepare) {
	const LoadFileFn original = reinterpret_cast<LoadFileFn>(g_original);
	const UInt32 caller = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(_ReturnAddress()));
	if (g_loader == nullptr) {
		g_loader = loader;
	}
	const bool mainThread = g_mainThread != 0 && GetCurrentThreadId() == g_mainThread;
	if (!mainThread) {
		return original(loader, path, marker, lodMult, prepare);
	}
	if (!emk::FromBiped(caller)) {  // not kept; a slow one in play is named (the first 64), for the next thing to keep
		LARGE_INTEGER t0, t1;
		QueryPerformanceCounter(&t0);
		void* node = original(loader, path, marker, lodMult, prepare);
		QueryPerformanceCounter(&t1);
		if (Ms(t0, t1) >= 3.0 && g_play.InPlay(NowMs(t0)) && g_othersNamed < 64 && g_log != nullptr) {
			++g_othersNamed;
			g_log("Route: equip model keep - not an equip load: \"%s\" loaded on the main thread in %.1f ms (caller %08X)", path != nullptr ? path : "", Ms(t0, t1),
			      caller);
		}
		return node;
	}
	LARGE_INTEGER t0, t1;
	QueryPerformanceCounter(&t0);
	void* node = original(loader, path, marker, lodMult, prepare);
	QueryPerformanceCounter(&t1);
	const double ms = Ms(t0, t1);
	++g_seen;
	if (node != nullptr && g_play.InPlay(NowMs(t0)) && emk::Keeps(g_list, caller, mainThread, ms, path) && g_list.Add(path, (marker & 0xFF) != 0, lodMult, (prepare & 0xFF) != 0)) {
		original(loader, path, marker, lodMult, prepare);  // once more: the reference that keeps the model in the map
		WriteList();
		AcquireSRWLockExclusive(&g_lock);
		++g_kept;
		g_keptMs += ms;
		ReleaseSRWLockExclusive(&g_lock);
		if (g_log != nullptr) {
			g_log("Route: equip model keep - \"%s\" loaded on the main thread in %.1f ms (caller %08X); kept from now on, %zu in the list", path, ms, caller,
			      g_list.Size());
		}
	}
	return node;
}

// The first update step of the session: the list's models loaded, which keeps them.
void Step() {
	if (g_mainThread == 0) {
		g_mainThread = GetCurrentThreadId();
	}
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	g_play.Step(NowMs(now));
	if (g_startDone || g_loader == nullptr) {
		return;  // the loader is known from the game's first own model load
	}
	g_startDone = true;
	LARGE_INTEGER t0, t1;
	QueryPerformanceCounter(&t0);
	unsigned loaded = 0, failed = 0;
	for (std::size_t i = 0; i < g_list.Size(); ++i) {
		const emk::Entry& entry = g_list.At(i);
		reinterpret_cast<LoadFileFn>(g_original)(g_loader, entry.path, entry.marker, entry.lodMult, entry.prepare) != nullptr ? ++loaded : ++failed;
	}
	QueryPerformanceCounter(&t1);
	AcquireSRWLockExclusive(&g_lock);
	g_atStart = loaded;
	g_atStartFailed = failed;
	g_startMs = Ms(t0, t1);
	ReleaseSRWLockExclusive(&g_lock);
	if (g_log != nullptr && g_list.Size() != 0) {
		g_log("Route: equip model keep - %u of the list's %zu models loaded and kept at the session's start (%.1f ms), %u not found", loaded, g_list.Size(),
		      Ms(t0, t1), failed);
	}
}

}  // namespace

void InstallEquipModelKeep(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	g_log = log;
	if (GetPrivateProfileIntA("Route", "EquipModelKeep", 0, iniPath) != 2) {
		return;
	}
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	ReadList();
	if (!AddStepHook(&Step, "the equip models' load at the start", log)) {
		log("Route: equip model keep - not installed: no step hook");
		return;
	}
	g_on = InstallEntryDetour("ModelLoader::LoadFile 0x00439EB0 (equip model keep)", kLoadFile, kLoadFileBytes, sizeof(kLoadFileBytes),
	                          reinterpret_cast<const void*>(&LoadFile), &g_original, log, DetourRole::Route);
	if (g_on) {
		log("Route: equip model keep - on: %zu models in %s; a model BipedAnim loads on the main thread in %.0f ms or more is kept, at most %zu", g_list.Size(),
		    kListFile, emk::kSlowMs, emk::kMostKept);
	}
}

void LogEquipModelKeepSummary() {
	if (!g_on || g_log == nullptr) {
		return;
	}
	AcquireSRWLockExclusive(&g_lock);
	const unsigned long long kept = g_kept, atStart = g_atStart, failed = g_atStartFailed;
	const double keptMs = g_keptMs, startMs = g_startMs;
	ReleaseSRWLockExclusive(&g_lock);
	g_log("Route: equip model keep (on) - since the start %llu models loaded at the start (%.1f ms, %llu not found), %llu loaded on the main thread in "
	      "play and kept (%.1f ms in all); %llu loads from BipedAnim on the main thread seen",
	      atStart, startMs, failed, kept, keptMs, g_seen);
}

}  // namespace obng::plugin
