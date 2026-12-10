#include "MenuTextureKeep.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

#include "Memory.h"
#include "StepHooks.h"
#include "engine/interface/MenuTextureKeepLogic.h"
#include "engine/loading/PlayGateLogic.h"

namespace obng::plugin {

namespace {

namespace mtk = obng::engine::interface::menu_texture_keep;

// Read 2026-12-09 in Oblivion.exe 1.2.416 (objdump): inside TileImage::AddToTesTextures 0x00591360 the pushes of
// 1, 0x00B256D0 and the path, then `E8 7F 09 17 00` at 0x0059147C - call NiSourceTexture::Create 0x00701E00 - and
// `add esp, 0xC`: __cdecl(path, prefs, bool) -> NiSourceTexture*, not yet counted (the tile's smart pointer counts
// it at 0x00591489). A counted object's count is at +4 (BodyTexturePremake.cpp's Release). The texture palette
// [0x00B35300] and TES::CreateTextureImage 0x00442890, (out, path, no file ok, archive only), RET 0x10, as
// BodyTexturePreload.cpp calls it.
constexpr UInt32 kCreateCall = 0x0059147C;
constexpr UInt32 kSourceTextureCreate = 0x00701E00;
constexpr UInt32 kCreateImage = 0x00442890;
constexpr UInt32 kTexturePalette = 0x00B35300;
constexpr UInt32 kRefCount = 0x4;
constexpr char kListFile[] = "OBNG-menu-textures.txt";
// Read 2026-12-10 (objdump; LoaderWaitProbe.cpp hooks the same entry): TES::CreateTextureImage's first seven bytes
// are `push -1; push 0x009AD141`. On a miss in the palette a thread that is not the loader's pauses the loader -
// waiting for its running task - and makes the texture itself (knowledge/background-loading.md). Caught on the
// flight round the Imperial City (run obng-profile-ic-flight-quiet/20261210-100207, 11.8 s): from
// MagicShaderHitEffect::Init 0x006A1A07 the main thread stood 36 ms in that pause behind a head's synthesis on the
// loader's thread, a frame of 69 ms; the same frame, 56 ms, in a flight without a probe (-091354).
constexpr UInt8 kCreateImageBytes[] = {0x6A, 0xFF, 0x68, 0x41, 0xD1, 0x9A, 0x00};
constexpr char kPlayListFile[] = "OBNG-textures.txt";

using SourceCreateFn = void*(__cdecl*)(const char* path, void* prefs, UInt32 loadDirect);
using CreateImageFn = void*(__stdcall*)(void** out, const char* path, UInt32 noFileOk, UInt32 archiveOnly);

LogFn g_log = nullptr;
bool g_on = false;
volatile DWORD g_mainThread = 0;
bool g_startDone = false;
obng::engine::loading::play_gate::Gate g_play;  // the main thread's alone
mtk::list::List g_list;                       // the main thread's alone, after the install
void* g_held[mtk::list::kMostKept] = {};      // the start's references, never given back
mtk::list::List g_playList;                   // the textures made through TES::CreateTextureImage in play
void* g_playHeld[mtk::list::kMostKept] = {};
void* g_originalCreateImage = nullptr;
bool g_playOn = false;
unsigned long long g_playKept = 0, g_playAtStart = 0, g_playAtStartMissing = 0;
double g_playKeptMs = 0.0;
SRWLOCK g_lock = SRWLOCK_INIT;
unsigned long long g_kept = 0, g_atStart = 0, g_atStartMissing = 0, g_seen = 0;
double g_keptMs = 0.0, g_startMs = 0.0, g_ticksPerMs = 1.0;

double Ms(const LARGE_INTEGER& from, const LARGE_INTEGER& to) { return static_cast<double>(to.QuadPart - from.QuadPart) / g_ticksPerMs; }
double NowMs(const LARGE_INTEGER& at) { return static_cast<double>(at.QuadPart) / g_ticksPerMs; }

void WriteList(const mtk::list::List& list = g_list, const char* name = kListFile) {
	const HANDLE file = CreateFileA(name, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) {
		return;
	}
	for (std::size_t i = 0; i < list.Size(); ++i) {
		char line[mtk::list::kPathSize + 32];
		const int length = mtk::list::FormatLine(list.At(i), line, sizeof(line));
		DWORD written = 0;
		if (length > 0) {
			WriteFile(file, line, static_cast<DWORD>(length), &written, nullptr);
		}
	}
	CloseHandle(file);
}

void ReadList(mtk::list::List& list = g_list, const char* name = kListFile) {
	const HANDLE file = CreateFileA(name, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) {
		return;
	}
	char text[16384];
	DWORD read = 0;
	if (ReadFile(file, text, sizeof(text) - 1, &read, nullptr)) {
		text[read] = '\0';
		mtk::list::Parse(text, list);
	}
	CloseHandle(file);
}

// In place of the tile's call of NiSourceTexture::Create.
void* __cdecl Create(const char* path, void* prefs, UInt32 loadDirect) {
	const SourceCreateFn original = reinterpret_cast<SourceCreateFn>(static_cast<std::uintptr_t>(kSourceTextureCreate));
	const bool mainThread = g_mainThread != 0 && GetCurrentThreadId() == g_mainThread;
	if (!mainThread) {
		return original(path, prefs, loadDirect);
	}
	LARGE_INTEGER t0, t1;
	QueryPerformanceCounter(&t0);
	void* texture = original(path, prefs, loadDirect);
	QueryPerformanceCounter(&t1);
	const double ms = Ms(t0, t1);
	++g_seen;
	if (texture != nullptr && g_play.InPlay(NowMs(t0)) && mtk::Keeps(g_list, mainThread, ms, path) && g_list.Add(path, false, 0, false)) {
		InterlockedIncrement(reinterpret_cast<LONG*>(static_cast<UInt8*>(texture) + kRefCount));  // held for the session
		WriteList();
		AcquireSRWLockExclusive(&g_lock);
		++g_kept;
		g_keptMs += ms;
		ReleaseSRWLockExclusive(&g_lock);
		if (g_log != nullptr) {
			g_log("Route: menu texture keep - \"%s\" made on the main thread in %.1f ms; held from now on, %zu in the list", path, ms, g_list.Size());
		}
	}
	return texture;
}

// In place of TES::CreateTextureImage: a texture the main thread had to make in play is held and listed, as a
// tile's is.
void* __stdcall CreateImage(void** out, const char* path, UInt32 noFileOk, UInt32 archiveOnly) {
	const CreateImageFn original = reinterpret_cast<CreateImageFn>(g_originalCreateImage);
	if (g_mainThread == 0 || GetCurrentThreadId() != g_mainThread || !g_startDone) {
		return original(out, path, noFileOk, archiveOnly);
	}
	LARGE_INTEGER t0, t1;
	QueryPerformanceCounter(&t0);
	void* result = original(out, path, noFileOk, archiveOnly);
	QueryPerformanceCounter(&t1);
	const double ms = Ms(t0, t1);
	void* texture = out != nullptr ? *out : nullptr;
	if (texture != nullptr && g_play.InPlay(NowMs(t0)) && mtk::Keeps(g_playList, true, ms, path) && !g_list.Has(path) && g_playList.Add(path, false, 0, false)) {
		InterlockedIncrement(reinterpret_cast<LONG*>(static_cast<UInt8*>(texture) + kRefCount));  // held for the session
		WriteList(g_playList, kPlayListFile);
		AcquireSRWLockExclusive(&g_lock);
		++g_playKept;
		g_playKeptMs += ms;
		ReleaseSRWLockExclusive(&g_lock);
		if (g_log != nullptr) {
			g_log("Route: menu texture keep - \"%s\" made on the main thread in play in %.1f ms (TES::CreateTextureImage); held from now on, %zu in %s", path, ms,
			      g_playList.Size(), kPlayListFile);
		}
	}
	return result;
}

// The first update step with the texture palette there: the list's textures made and held.
void Step() {
	if (g_mainThread == 0) {
		g_mainThread = GetCurrentThreadId();
	}
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	g_play.Step(NowMs(now));
	if (g_startDone || *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(kTexturePalette)) == 0) {
		return;
	}
	g_startDone = true;
	LARGE_INTEGER t0, t1;
	QueryPerformanceCounter(&t0);
	unsigned made = 0, missing = 0;
	for (std::size_t i = 0; i < g_list.Size(); ++i) {
		reinterpret_cast<CreateImageFn>(static_cast<std::uintptr_t>(kCreateImage))(&g_held[i], g_list.At(i).path, 1, 0);
		g_held[i] != nullptr ? ++made : ++missing;
	}
	QueryPerformanceCounter(&t1);
	AcquireSRWLockExclusive(&g_lock);
	g_atStart = made;
	g_atStartMissing = missing;
	g_startMs = Ms(t0, t1);
	ReleaseSRWLockExclusive(&g_lock);
	if (g_log != nullptr && g_list.Size() != 0) {
		g_log("Route: menu texture keep - %u of the list's %zu textures made and held at the session's start (%.1f ms), %u not found", made, g_list.Size(),
		      Ms(t0, t1), missing);
	}
	if (!g_playOn) {
		return;
	}
	unsigned playMade = 0, playMissing = 0;
	for (std::size_t i = 0; i < g_playList.Size(); ++i) {
		reinterpret_cast<CreateImageFn>(g_originalCreateImage)(&g_playHeld[i], g_playList.At(i).path, 1, 0);
		g_playHeld[i] != nullptr ? ++playMade : ++playMissing;
	}
	LARGE_INTEGER t2;
	QueryPerformanceCounter(&t2);
	AcquireSRWLockExclusive(&g_lock);
	g_playAtStart = playMade;
	g_playAtStartMissing = playMissing;
	ReleaseSRWLockExclusive(&g_lock);
	if (g_log != nullptr && g_playList.Size() != 0) {
		g_log("Route: menu texture keep - %u of %s's %zu textures made and held at the session's start (%.1f ms), %u not found", playMade, kPlayListFile,
		      g_playList.Size(), Ms(t1, t2), playMissing);
	}
}

}  // namespace

void InstallMenuTextureKeep(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	g_log = log;
	if (GetPrivateProfileIntA("Route", "MenuTextureKeep", 0, iniPath) != 2) {
		return;
	}
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	UInt8 call[5] = {0xE8}, mine[5] = {0xE8};
	const UInt32 toOriginal = kSourceTextureCreate - (kCreateCall + 5);
	const UInt32 toMine = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&Create)) - (kCreateCall + 5);
	std::memcpy(call + 1, &toOriginal, 4);
	std::memcpy(mine + 1, &toMine, 4);
	if (std::memcmp(reinterpret_cast<const void*>(static_cast<std::uintptr_t>(kCreateCall)), call, sizeof(call)) != 0) {
		log("Route: menu texture keep - the tile's call at %08X is not the game's own; not routed", kCreateCall);
		return;
	}
	ReadList();
	if (!AddStepHook(&Step, "the menu textures made at the start", log)) {
		log("Route: menu texture keep - not installed: no step hook");
		return;
	}
	if (!SafeWrite(kCreateCall, mine, sizeof(mine))) {
		log("Route: menu texture keep - the call at %08X could not be written; not routed", kCreateCall);
		return;
	}
	g_on = true;
	log("Route: menu texture keep - on: %zu textures in %s; a tile's texture the main thread makes in %.0f ms or more is held, at most %zu", g_list.Size(),
	    kListFile, mtk::kSlowMs, mtk::list::kMostKept);
	// MenuTextureKeepPlay=0 leaves the textures the game makes in play through TES::CreateTextureImage as they are.
	if (GetPrivateProfileIntA("Route", "MenuTextureKeepPlay", 1, iniPath) != 0) {
		ReadList(g_playList, kPlayListFile);
		g_playOn = InstallEntryDetour("TES::CreateTextureImage 0x00442890 (menu texture keep, play)", kCreateImage, kCreateImageBytes, sizeof(kCreateImageBytes),
		                              reinterpret_cast<const void*>(&CreateImage), &g_originalCreateImage, log, DetourRole::Route);
		log(g_playOn ? "Route: menu texture keep - also any texture the main thread makes in play through TES::CreateTextureImage in %.0f ms or more: %zu in %s"
		             : "Route: menu texture keep - TES::CreateTextureImage is not hooked; only tiles' textures are kept (%.0f ms, %zu, %s)",
		    mtk::kSlowMs, g_playList.Size(), kPlayListFile);
	}
}

void LogMenuTextureKeepSummary() {
	if (!g_on || g_log == nullptr) {
		return;
	}
	AcquireSRWLockExclusive(&g_lock);
	const unsigned long long kept = g_kept, atStart = g_atStart, missing = g_atStartMissing;
	const unsigned long long playKept = g_playKept, playAtStart = g_playAtStart, playMissing = g_playAtStartMissing;
	const double keptMs = g_keptMs, startMs = g_startMs, playKeptMs = g_playKeptMs;
	ReleaseSRWLockExclusive(&g_lock);
	if (g_playOn && (playKept != 0 || playAtStart != 0 || playMissing != 0)) {
		g_log("Route: menu texture keep (on) - textures the game makes in play: %llu made at the start (%llu not found), %llu made on the main thread in play "
		      "and held (%.1f ms in all)",
		      playAtStart, playMissing, playKept, playKeptMs);
	}
	g_log("Route: menu texture keep (on) - since the start %llu textures made at the start (%.1f ms, %llu not found), %llu made on the main thread in play "
	      "and held (%.1f ms in all); %llu tile textures made on the main thread",
	      atStart, startMs, missing, kept, keptMs, g_seen);
}

}  // namespace obng::plugin
