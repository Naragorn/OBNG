#include "TreeLodKeyIndex.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

#include "engine/render/TreeLodKeyIndexLogic.h"

namespace obng::plugin {

namespace {

namespace tlk = obng::engine::render::tree_lod_key_index;

// Read 2026-12-09 in Oblivion.exe 1.2.416 (objdump; tes4decomp DistantLODShaderProperty.cpp:521, :613):
//   0x007B3A40, __cdecl(UInt32 cell key): mov ecx,[0x00B2C340] (six bytes) - the map 0x00B2C33C's bucket count
//     +4, its buckets +8 [0x00B2C344], its entry count +0xC [0x00B2C348]; an item {next, key, value}; the value's
//     key list's first node at [value+0x24] (0x007B3AB5), a node {next, previous, key at +8} (0x007B3AC0).
//   DistantLODShaderProperty::AddDistantLOD 0x007B4010, __cdecl(cell chunk, cell key, node, param, positions,
//     colours, count): sub esp,0x14; push ebx; push ebp (five bytes).
constexpr UInt32 kRemove = 0x007B3A40;
constexpr UInt8 kRemoveBytes[] = {0x8B, 0x0D, 0x40, 0xC3, 0xB2, 0x00};
constexpr UInt32 kAdd = 0x007B4010;
constexpr UInt8 kAddBytes[] = {0x83, 0xEC, 0x14, 0x53, 0x55};
constexpr UInt32 kMapBucketCount = 0x00B2C340, kMapBuckets = 0x00B2C344;
constexpr UInt32 kEntryFirstKey = 0x24, kNodeKey = 0x08, kItemValue = 0x08;

using RemoveFn = void(__cdecl*)(UInt32 key);
using AddFn = void(__cdecl*)(UInt32 chunk, UInt32 key, void* node, void* param, void* positions, void* colours, UInt32 count);

LogFn g_log = nullptr;
int g_mode = 0;
void* g_originalRemove = nullptr;
void* g_originalAdd = nullptr;
SRWLOCK g_lock = SRWLOCK_INIT;
tlk::Index g_index;
// The walked removals' time (under g_lock): in all, the longest call, and the longest run of calls less than 2 ms
// apart - one grid move's removals.
long long g_walkTicks = 0, g_walkLongest = 0, g_burstTicks = 0, g_burstLongest = 0, g_lastEnd = 0;

void TimedWalk(RemoveFn original, UInt32 key) {
	LARGE_INTEGER frequency, from, to;
	QueryPerformanceFrequency(&frequency);
	QueryPerformanceCounter(&from);
	original(key);
	QueryPerformanceCounter(&to);
	const long long ticks = to.QuadPart - from.QuadPart;
	AcquireSRWLockExclusive(&g_lock);
	g_walkTicks += ticks;
	g_walkLongest = ticks > g_walkLongest ? ticks : g_walkLongest;
	g_burstTicks = from.QuadPart - g_lastEnd < frequency.QuadPart / 500 ? g_burstTicks + ticks : ticks;
	g_burstLongest = g_burstTicks > g_burstLongest ? g_burstTicks : g_burstLongest;
	g_lastEnd = to.QuadPart;
	ReleaseSRWLockExclusive(&g_lock);
}

UInt32 At(UInt32 address) { return *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(address)); }

// The check's own walk: whether any entry's list holds the key.
bool AListHolds(UInt32 key) {
	const UInt32 buckets = At(kMapBuckets), count = At(kMapBucketCount);
	for (UInt32 b = 0; buckets != 0 && b < count; ++b) {
		for (UInt32 item = At(buckets + 4 * b); item != 0; item = At(item)) {
			const UInt32 entry = At(item + kItemValue);
			for (UInt32 node = entry != 0 ? At(entry + kEntryFirstKey) : 0; node != 0; node = At(node)) {
				if (At(node + kNodeKey) == key) {
					return true;
				}
			}
		}
	}
	return false;
}

void __cdecl Remove(UInt32 key) {
	const RemoveFn original = reinterpret_cast<RemoveFn>(g_originalRemove);
	if (g_mode == 1) {
		const bool held = AListHolds(key);
		AcquireSRWLockExclusive(&g_lock);
		const bool there = g_index.Has(key);
		g_index.Checked(there, held);
		g_index.Removing(key);
		ReleaseSRWLockExclusive(&g_lock);
		original(key);
		return;
	}
	AcquireSRWLockExclusive(&g_lock);
	const bool walk = g_index.Removing(key);
	ReleaseSRWLockExclusive(&g_lock);
	if (walk) {
		TimedWalk(original, key);
	}
}

void __cdecl Add(UInt32 chunk, UInt32 key, void* node, void* param, void* positions, void* colours, UInt32 count) {
	AcquireSRWLockExclusive(&g_lock);
	g_index.Adding(key);  // before the list gets it: the set never says "not there" for a held key
	ReleaseSRWLockExclusive(&g_lock);
	reinterpret_cast<AddFn>(g_originalAdd)(chunk, key, node, param, positions, colours, count);
}

}  // namespace

void InstallTreeLodKeyIndex(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	g_log = log;
	const int mode = static_cast<int>(GetPrivateProfileIntA("Route", "TreeLodKeyIndex", 0, iniPath));
	if (mode != 1 && mode != 2) {
		return;
	}
	// The add first: with only the removal routed the set would stay empty and every removal would be skipped.
	if (!InstallEntryDetour("DistantLODShaderProperty::AddDistantLOD 0x007B4010 (tree LOD key index)", kAdd, kAddBytes, sizeof(kAddBytes),
	                        reinterpret_cast<const void*>(&Add), &g_originalAdd, log, DetourRole::Route)) {
		return;
	}
	g_mode = mode;
	if (!InstallEntryDetour("the distant LOD's cell removal 0x007B3A40 (tree LOD key index)", kRemove, kRemoveBytes, sizeof(kRemoveBytes),
	                        reinterpret_cast<const void*>(&Remove), &g_originalRemove, log, DetourRole::Route)) {
		g_mode = 0;
	}
}

void LogTreeLodKeyIndexSummary() {
	if (g_mode == 0 || g_log == nullptr) {
		return;
	}
	AcquireSRWLockExclusive(&g_lock);
	const tlk::Counts c = g_index.Totals();
	const long long walkTicks = g_walkTicks, walkLongest = g_walkLongest, burstLongest = g_burstLongest;
	ReleaseSRWLockExclusive(&g_lock);
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	const double perMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	g_log("Route: tree LOD key index (%s) - since the start %llu keys added; removals: %llu of a cell without distant trees (%s), %llu walked; "
	      "checked %llu, %llu mismatches; the walks took %.1f ms in all, the longest %.2f, the most in one move %.2f",
	      g_mode == 1 ? "check" : "on", c.added, c.skipped, g_mode == 1 ? "walked all the same" : "no walk", c.walked, c.checked, c.mismatches,
	      static_cast<double>(walkTicks) / perMs, static_cast<double>(walkLongest) / perMs, static_cast<double>(burstLongest) / perMs);
}

}  // namespace obng::plugin
