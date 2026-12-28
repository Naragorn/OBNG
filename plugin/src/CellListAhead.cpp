#include "CellListAhead.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <xmmintrin.h>

#include "Memory.h"

namespace obng::plugin {

bool g_cellListAhead = false;

namespace {

LogFn g_log = nullptr;
bool g_alternate = false;

struct MemoryPort {
	static const void* Address(UInt32 a) { return reinterpret_cast<const void*>(static_cast<std::uintptr_t>(a)); }
	UInt32 Read32(UInt32 a) const { return *static_cast<const UInt32*>(Address(a)); }
	UInt32 Read16(UInt32 a) const { return *static_cast<const UInt16*>(Address(a)); }
	bool Plain(UInt32) const { return true; }  // existing list routes
	void Prefetch(UInt32 a) const { _mm_prefetch(static_cast<const char*>(Address(a)), _MM_HINT_T0); }
};

// Steam 1.2.0416, TESObjectCELL::RunAnimations in TESObjectCELL.cpp.
// The update, its actor gate and the address their callers return to stay
// in the game. The two live loads at 0x004CCC70 still run after warming.
constexpr UInt32 kReadPair = 0x004CCC70;
constexpr UInt32 kPlainReference = 0x00A46C44;  // 0x004D9AA6 and xOBSE EventManager.cpp
constexpr UInt32 kGetter = 0x00422DE0;          // 0x00A46D98 and TESObjectREFR.cpp
constexpr UInt32 kAnimate = 0x004E3F30;         // 0x00A46DA4 and TESObjectREFR.cpp
static_assert(kPlainReference + 0x154 == 0x00A46D98 && kPlainReference + 0x160 == 0x00A46DA4);
using namespace obng::engine::scene::cell_list_ahead;
static_assert(kRef3D == 0x3c && kNodeChildren == 0xb0 && kNodeChildCount == 0xb6);
bool g_compare = false, g_switch = false;
std::atomic<bool> g_enabled{true};
std::atomic<UInt32> g_blocks{}, g_changed{};
// An equality hint, never a source of addresses to read. Re-entrant
// calls or a changed list can only alter which blocks get a hint.
alignas(4) UInt32 g_nextPlace{};

struct PlainPort : MemoryPort {
	bool Plain(UInt32 reference) const { return Read32(reference) == kPlainReference; }
};

UInt32 __fastcall Hint(UInt32 place) {
	if (!g_enabled.load(std::memory_order_relaxed)) return 0;
	PlainPort port;
	if (port.Read32(kPlainReference + 0x154) != kGetter || port.Read32(kPlainReference + 0x160) != kAnimate) return 0;
	const auto* words = static_cast<const volatile UInt32*>(port.Address(place));
	UInt32 ref{}, next{};
	if (g_compare) {
		ref = words[0];
		next = words[1];
	}
	const UInt32 end = Warm(port, place, For::Animation);
	if (g_compare) {
		if (ref != words[0] || next != words[1]) ++g_changed;
		++g_blocks;
	}
	return end;
}

// EBX is the locked cell, EDI the current place at +0x48 or in the list.
// The original loop replaces EAX, ECX and EDX before their next use.
// Aligned dword loads and stores in this stub are the only access to
// g_nextPlace. A stale prediction never replaces EDI or a list link.
__declspec(naked) void ReadPair() {
	__asm {
		lea eax, [ebx+0x48]
		cmp edi, eax
		je ask
		cmp edi, dword ptr [g_nextPlace]
		jne live
	ask:
		mov ecx, edi
		call Hint
		mov dword ptr [g_nextPlace], eax
	live:
		mov esi, dword ptr [edi]
		mov edi, dword ptr [edi+4]
		ret
	}
}

bool OriginalLoop() {
	constexpr UInt8 entry[] = {0x53,0x8b,0xd9,0x53,0xb9,0x80,0x5c,0xb3,0x00,0xe8,0x42,0xa2,0xfc,0xff};
	constexpr UInt8 body[] = {0x57,0x8d,0x7b,0x48,0x85,0xff,0x74,0x43,0x56,0x8d,0x49,0x00,
	                         0x8b,0x37,0x85,0xf6,0x8b,0x7f,0x04,0x74,0x31,0x8b,0x06,0x8b,0x90,0x90,0x01,0x00,0x00};
	constexpr UInt8 tail[] = {0x8b,0x06,0x8b,0x90,0x60,0x01,0x00,0x00,0x8b,0xce,0xff,0xd2,0x85,0xff,0x75,0xc2};
	constexpr UInt8 getter[] = {0x8b,0x41,0x3c,0xc3};
	constexpr UInt8 update[] = {0x51,0x53,0x8b,0xd9,0x8b,0x43,0x08};
	return Verify(0x004CCC50, entry, sizeof(entry)) && Verify(kReadPair - 12, body, sizeof(body)) &&
	       Verify(0x004CCC9E, tail, sizeof(tail)) && Verify(kGetter, getter, sizeof(getter)) && Verify(kAnimate, update, sizeof(update));
}

void InstallFullRate(const char* iniPath, LogFn log) {
	const UINT mode = GetPrivateProfileIntA("Route", "CellAnimPrefetch", 0, iniPath);
	if (!mode) return;
	if (!FullRateAllowed(mode, GetPrivateProfileIntA("Route", "ReferenceAnimEvery", 1, iniPath)) || !OriginalLoop()) {
		log("CellAnimPrefetch: off, unsupported mode, reduced animation rate or changed code");
		return;
	}
	g_compare = mode == 1;
	UInt8 patch[] = {0xe8,0,0,0,0,0x85,0xf6};  // call ReadPair, test esi,esi
	const UInt32 delta = reinterpret_cast<UInt32>(&ReadPair) - (kReadPair + 5);
	std::memcpy(patch + 1, &delta, sizeof(delta));
	if (!SafeWrite(kReadPair, patch, sizeof(patch))) {
		g_compare = false;
		log("CellAnimPrefetch: off, could not patch the list read");
		return;
	}
	g_log = log;
	g_switch = !g_compare && GetPrivateProfileIntA("Route", "CellAnimPrefetchAlternate", 0, iniPath) != 0;
	log("CellAnimPrefetch: %s in the original loop, %u places per block", g_compare ? "check" : g_switch ? "alternating" : "on", kBlock);
}

}  // namespace

void WarmCellList(UInt32 place, obng::engine::scene::cell_list_ahead::For what) {
	MemoryPort port;
	obng::engine::scene::cell_list_ahead::Warm(port, place, what);
}

void InstallCellListAhead(const char* iniPath, LogFn log) {
	InstallFullRate(iniPath, log);
	if (GetPrivateProfileIntA("Route", "CellListAhead", 0, iniPath) == 0) { return; }
	g_log = log;
	g_alternate = GetPrivateProfileIntA("Route", "CellListAheadAlternate", 0, iniPath) != 0;
	g_cellListAhead = true;
	log("Route: cell lists ahead - the walks of the cells' lists ask for %u references' data at a time%s",
	    obng::engine::scene::cell_list_ahead::kBlock, g_alternate ? "; alternating: only in every second summary window" : "");
}

void LogCellListAheadSummary() {
	if (g_switch) {
		LARGE_INTEGER now{};
		QueryPerformanceCounter(&now);
		const bool wasOn = g_enabled.load(std::memory_order_relaxed);
		g_enabled.store(!wasOn, std::memory_order_relaxed);
		g_log("CellAnimPrefetch: %s until tick %lld", wasOn ? "on" : "off", now.QuadPart);
	}
	if (g_compare) g_log("CellAnimPrefetch: checked %u block heads, %u changed", g_blocks.load(), g_changed.load());
	if (!g_alternate) { return; }
	g_log("Route: cell lists ahead (%s in this window)", g_cellListAhead ? "on" : "off");
	g_cellListAhead = !g_cellListAhead;
}

}  // namespace obng::plugin
