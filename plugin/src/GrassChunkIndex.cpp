#include "GrassChunkIndex.h"

#include <windows.h>

#include <cstdint>

#include "engine/render/GrassChunkIndexLogic.h"

namespace obng::plugin {

namespace {

namespace gci = obng::engine::render::grass_chunk_index;

// Read 2026-12-10 in Oblivion.exe 1.2.416 (objdump; names and arguments from tes4decomp BSShaderProperty.h:1713-1740).
// All __cdecl but the destructor; each entry's bytes are whole instructions with nothing relative in them.
constexpr UInt32 kContains = 0x007C2EC0;  // bool (kind, seed): push ecx; mov ecx,[esp+8]
constexpr UInt8 kContainsBytes[] = {0x51, 0x8B, 0x4C, 0x24, 0x08};
constexpr UInt32 kAddGrass = 0x007C4F50;  // void (seed, cell x, cell y, node, param, positions, colours, count): sub esp,18h; push ebx; mov ebx,[esp+3Ch]
constexpr UInt8 kAddGrassBytes[] = {0x83, 0xEC, 0x18, 0x53, 0x8B, 0x5C, 0x24, 0x3C};
constexpr UInt32 kRemoveChunk = 0x007C3980;  // void (seed): mov ecx,[00B2CBC8]
constexpr UInt8 kRemoveChunkBytes[] = {0x8B, 0x0D, 0xC8, 0xCB, 0xB2, 0x00};
constexpr UInt32 kRemoveCell = 0x007C3AB0;  // void (cell x, cell y): mov ecx,[00B2CBC8]
constexpr UInt8 kRemoveCellBytes[] = {0x8B, 0x0D, 0xC8, 0xCB, 0xB2, 0x00};
constexpr UInt32 kRemoveAll = 0x007C4CE0;  // void (): mov edx,[00B2CBC8]
constexpr UInt8 kRemoveAllBytes[] = {0x8B, 0x15, 0xC8, 0xCB, 0xB2, 0x00};
constexpr UInt32 kKindDestructor = 0x007C3850;  // __thiscall(kind's cache): push -1; push 009CE541
constexpr UInt8 kKindDestructorBytes[] = {0x6A, 0xFF, 0x68, 0x41, 0xE5, 0x9C, 0x00};

using ContainsFn = bool(__cdecl*)(UInt32 kind, SInt32 seed);
using AddGrassFn = void(__cdecl*)(SInt32 seed, UInt32 x, UInt32 y, void* node, void* param, void* positions, void* colours, UInt32 count);
using RemoveChunkFn = void(__cdecl*)(SInt32 seed);
using RemoveCellFn = void(__cdecl*)(SInt32 x, SInt32 y);
using RemoveAllFn = void(__cdecl*)();
using DestructorFn = void(__thiscall*)(void* kind);

LogFn g_log = nullptr;
bool g_on = false, g_verify = false;
void* g_contains = nullptr;
void* g_addGrass = nullptr;
void* g_removeChunk = nullptr;
void* g_removeCell = nullptr;
void* g_removeAll = nullptr;
void* g_destructor = nullptr;
SRWLOCK g_lock = SRWLOCK_INIT;
gci::Memo g_memo;  // under g_lock, as the counts
unsigned long long g_asked = 0, g_fromMemo = 0, g_mismatches = 0, g_forgotSeed = 0, g_forgotAll = 0;

bool __cdecl Contains(UInt32 kind, SInt32 seed) {
	AcquireSRWLockExclusive(&g_lock);
	++g_asked;
	const gci::Answer kept = g_memo.Find(kind, seed);
	ReleaseSRWLockExclusive(&g_lock);
	if (kept != gci::Answer::Unknown && !g_verify) {
		AcquireSRWLockExclusive(&g_lock);
		++g_fromMemo;
		ReleaseSRWLockExclusive(&g_lock);
		return kept == gci::Answer::Yes;
	}
	const bool game = reinterpret_cast<ContainsFn>(g_contains)(kind, seed);
	AcquireSRWLockExclusive(&g_lock);
	if (kept != gci::Answer::Unknown) {
		++g_fromMemo;
		if ((kept == gci::Answer::Yes) != game && ++g_mismatches <= 8 && g_log != nullptr) {
			g_log("Route: grass chunk index - MISMATCH: kind %08X, seed %d: the memo says %s, the game %s", kind, seed, kept == gci::Answer::Yes ? "yes" : "no",
			      game ? "yes" : "no");
		}
	}
	g_memo.Keep(kind, seed, game);
	ReleaseSRWLockExclusive(&g_lock);
	return game;
}

void ForgetSeed(SInt32 seed) {
	AcquireSRWLockExclusive(&g_lock);
	g_memo.ForgetSeed(seed);
	++g_forgotSeed;
	ReleaseSRWLockExclusive(&g_lock);
}

void ForgetAll() {
	AcquireSRWLockExclusive(&g_lock);
	g_memo.ForgetAll();
	++g_forgotAll;
	ReleaseSRWLockExclusive(&g_lock);
}

// Forgotten before and after: no answer of a list in the middle of its change is kept.
void __cdecl AddGrass(SInt32 seed, UInt32 x, UInt32 y, void* node, void* param, void* positions, void* colours, UInt32 count) {
	ForgetSeed(seed);
	reinterpret_cast<AddGrassFn>(g_addGrass)(seed, x, y, node, param, positions, colours, count);
	ForgetSeed(seed);
}

void __cdecl RemoveChunk(SInt32 seed) {
	ForgetSeed(seed);
	reinterpret_cast<RemoveChunkFn>(g_removeChunk)(seed);
	ForgetSeed(seed);
}

void __cdecl RemoveCell(SInt32 x, SInt32 y) {
	ForgetAll();
	reinterpret_cast<RemoveCellFn>(g_removeCell)(x, y);
	ForgetAll();
}

void __cdecl RemoveAll() {
	ForgetAll();
	reinterpret_cast<RemoveAllFn>(g_removeAll)();
	ForgetAll();
}

void __fastcall KindDestructor(void* kind, void* /*edx*/) {
	ForgetAll();
	reinterpret_cast<DestructorFn>(g_destructor)(kind);
	ForgetAll();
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

void InstallGrassChunkIndex(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	g_log = log;
	const int setting = GetPrivateProfileIntA("Route", "GrassChunkIndex", 0, iniPath);
	if (setting != 1 && setting != 2) {
		return;
	}
	g_verify = setting == 1;
	// The writers first: once the reader answers from the memo, every change must already be followed.
	const Detour detours[] = {
	    {"TallGrassShaderProperty::AddGrass 0x007C4F50 (grass chunk index)", kAddGrass, kAddGrassBytes, sizeof(kAddGrassBytes), reinterpret_cast<const void*>(&AddGrass), &g_addGrass},
	    {"TallGrassShaderProperty::RemoveFromTerrainChunk 0x007C3980 (grass chunk index)", kRemoveChunk, kRemoveChunkBytes, sizeof(kRemoveChunkBytes), reinterpret_cast<const void*>(&RemoveChunk), &g_removeChunk},
	    {"TallGrassShaderProperty::RemoveFromCell 0x007C3AB0 (grass chunk index)", kRemoveCell, kRemoveCellBytes, sizeof(kRemoveCellBytes), reinterpret_cast<const void*>(&RemoveCell), &g_removeCell},
	    {"TallGrassShaderProperty::RemoveAllGrass 0x007C4CE0 (grass chunk index)", kRemoveAll, kRemoveAllBytes, sizeof(kRemoveAllBytes), reinterpret_cast<const void*>(&RemoveAll), &g_removeAll},
	    {"TallGrassShaderProperty::CachedGrass's destructor 0x007C3850 (grass chunk index)", kKindDestructor, kKindDestructorBytes, sizeof(kKindDestructorBytes), reinterpret_cast<const void*>(&KindDestructor), &g_destructor},
	    {"TallGrassShaderProperty::ContainsChunk 0x007C2EC0 (grass chunk index)", kContains, kContainsBytes, sizeof(kContainsBytes), reinterpret_cast<const void*>(&Contains), &g_contains},
	};
	for (const Detour& d : detours) {
		if (!InstallEntryDetour(d.name, d.address, d.bytes, d.length, d.replacement, d.original, log, g_verify ? DetourRole::Shadow : DetourRole::Route)) {
			log("Route: grass chunk index - not on: %s could not be hooked; the hooks made before it only pass their calls on", d.name);
			return;
		}
	}
	g_on = true;
	log("Route: grass chunk index (%s) - whether a grass kind has a chunk is answered from the game's own earlier answer until the chunk's lists change",
	    g_verify ? "verify: every kept answer is asked of the game again and compared" : "on");
}

void LogGrassChunkIndexSummary() {
	if (!g_on || g_log == nullptr) {
		return;
	}
	AcquireSRWLockExclusive(&g_lock);
	const unsigned long long asked = g_asked, fromMemo = g_fromMemo, mismatches = g_mismatches, seed = g_forgotSeed, all = g_forgotAll;
	ReleaseSRWLockExclusive(&g_lock);
	if (asked == 0) {
		return;
	}
	g_log("Route: grass chunk index (%s) - since the start %llu asked, %llu answered from the memo (%.1f %%); a chunk forgotten %llu times, everything %llu times%s%llu%s",
	      g_verify ? "verify" : "on", asked, fromMemo, 100.0 * static_cast<double>(fromMemo) / static_cast<double>(asked), seed, all,
	      g_verify ? "; " : "", g_verify ? mismatches : 0ull, g_verify ? " MISMATCHES" : "");
}

}  // namespace obng::plugin
