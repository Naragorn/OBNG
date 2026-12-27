#include "CullPrefetch.h"

#include <windows.h>

#include <cstdint>
#include <cstring>
#include <xmmintrin.h>

#include "Memory.h"

namespace obng::plugin {

namespace {

constexpr UInt32 kCullCall = 0x0070AB6E;  // in 0x0070AB40: EDI = the node, ESI = the child's index, ECX = the child
constexpr UInt8 kCullCallBytes[] = {0xE8, 0x5D, 0xC8, 0xFF, 0xFF};  // call 0x007073D0 (read)
UInt32 g_cull = 0x007073D0;               // NiAVObject::Cull(process)
constexpr UInt32 kMostAhead = 32;

LogFn g_log = nullptr;
bool g_installed = false;
bool g_alternate = false;
UInt32 g_setting = 0;
UInt32 g_ahead = 0;  // this window's; kOff: off
constexpr UInt32 kOff = 0x10000;

// The first child's visit: the next ones up to the distance, which the step below never asks for.
void __fastcall AskForFirst(UInt32 node) {
	const auto children = *reinterpret_cast<const UInt32* const*>(static_cast<std::uintptr_t>(node + 0xB0));
	const UInt32 count = *reinterpret_cast<const UInt16*>(static_cast<std::uintptr_t>(node + 0xB6));
	const UInt32 most = g_ahead < count ? g_ahead : count;
	for (UInt32 i = 1; i < most; ++i) {
		const char* child = reinterpret_cast<const char*>(static_cast<std::uintptr_t>(children[i]));
		_mm_prefetch(child + 0x18, _MM_HINT_T0);
		_mm_prefetch(child + 0x2F, _MM_HINT_T0);
		_mm_prefetch(child + 0xB0, _MM_HINT_T0);
	}
}

// The node's children at +0xB0, their number at +0xB6 (a word); a child's own at the same places. EAX and EDX are free here:
// the loop loads both anew. A prefetch of an empty place (0) does nothing.
__declspec(naked) void CullCall() {
	__asm {
		mov edx, dword ptr [g_ahead]
		cmp edx, kOff
		je visit
		test esi, esi
		jne step
		push ecx
		mov ecx, edi
		call AskForFirst
		pop ecx
		mov edx, dword ptr [g_ahead]
	step:
		movzx eax, word ptr [edi + 0xB6]
		add edx, esi
		cmp edx, eax
		jae visit
		mov eax, dword ptr [edi + 0xB0]
		mov eax, dword ptr [eax + edx * 4]
		prefetcht0 byte ptr [eax + 0x18]
		prefetcht0 byte ptr [eax + 0x2F]
		prefetcht0 byte ptr [eax + 0xB0]
	visit:
		jmp dword ptr [g_cull]
	}
}

}  // namespace

void InstallCullPrefetch(const char* iniPath, LogFn log) {
	const UINT ahead = GetPrivateProfileIntA("Route", "CullPrefetch", 0, iniPath);
	if (g_installed || ahead == 0 || ahead > kMostAhead) { return; }
	if (!Verify(kCullCall, kCullCallBytes, sizeof(kCullCallBytes))) {
		log("Route: cull prefetch - the call at %08X is not the game's own; not routed", kCullCall);
		return;
	}
	g_log = log;
	g_setting = g_ahead = ahead;
	g_alternate = GetPrivateProfileIntA("Route", "CullPrefetchAlternate", 0, iniPath) != 0;
	UInt8 patch[5] = {0xE8};
	const UInt32 rel = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&CullCall)) - (kCullCall + 5);
	std::memcpy(patch + 1, &rel, 4);
	g_installed = SafeWrite(kCullCall, patch, sizeof(patch));
	log(g_installed ? "Route: cull prefetch - a node's child is asked for from memory %u places ahead of its visit%s"
	                : "Route: cull prefetch (%u) - the call could not be written; not routed%s",
	    ahead, g_alternate ? "; alternating: only in every second summary window" : "");
}

void LogCullPrefetchSummary() {
	if (!g_installed || !g_alternate) { return; }
	g_log("Route: cull prefetch (%s in this window)", g_ahead == kOff ? "off" : "on");
	g_ahead = g_ahead == kOff ? g_setting : kOff;
}

}  // namespace obng::plugin
