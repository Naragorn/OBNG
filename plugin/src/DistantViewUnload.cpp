#include "DistantViewUnload.h"

#include <windows.h>

#include <cstring>

#include "StepHooks.h"

namespace obng::plugin {

namespace {

// Read in the shipped bytes (re/export/rea-all) and in the reconstructed source (re/tes4decomp-public), which agree:
// the TES singleton's pointer 0x00B333A0, its distant grid +0x04, its interior cell +0x34; GridArray's dimension
// +0x0C, GridDistantArray's slots +0x10 (a slot 0x10 bytes, its node +0x04).
constexpr UInt32 kTesPointer = 0x00B333A0;
constexpr UInt32 kRemoveAll = 0x007B3DB0;                                    // cdecl(), RET
constexpr UInt8 kRemoveAllBytes[] = {0x8B, 0x15, 0x40, 0xC3, 0xB2, 0x00};    // mov edx,[0x00B2C340] (read)
constexpr UInt32 kDetachAll = 0x00481E20;                                    // __thiscall(), RET
constexpr UInt8 kDetachAllBytes[] = {0x53, 0x56, 0x8B, 0xF1, 0x8B, 0x46, 0x0C};  // push ebx; push esi; mov esi,ecx; mov eax,[esi+0Ch] (read)

LogFn g_log = nullptr;
bool g_wasInside = false;
UInt32 g_unloads = 0;

UInt32 At(UInt32 address) {
	return *reinterpret_cast<const UInt32*>(address);
}

UInt32 NodesHeld(UInt32 grid) {
	const UInt32 dimension = At(grid + 0x0C);
	const UInt32 slots = At(grid + 0x10);
	UInt32 nodes = 0;
	for (UInt32 i = 0, n = slots != 0 ? dimension * dimension : 0; i < n; ++i) {
		nodes += At(slots + i * 0x10 + 0x04) != 0;
	}
	return nodes;
}

// One read a step; the grid is walked only on the step the player is first seen inside.
void BeforeStep() {
	const UInt32 tes = At(kTesPointer);
	const bool inside = tes != 0 && At(tes + 0x34) != 0;
	if (inside == g_wasInside) {
		return;
	}
	g_wasInside = inside;
	const UInt32 grid = inside ? At(tes + 0x04) : 0;
	if (grid == 0) {
		return;
	}
	const UInt32 nodes = NodesHeld(grid);
	if (nodes == 0) {
		return;
	}
	LARGE_INTEGER start, end, frequency;
	QueryPerformanceCounter(&start);
	reinterpret_cast<void(__cdecl*)()>(kRemoveAll)();
	reinterpret_cast<void(__fastcall*)(void*, void*)>(kDetachAll)(reinterpret_cast<void*>(grid), nullptr);
	QueryPerformanceCounter(&end);
	QueryPerformanceFrequency(&frequency);
	++g_unloads;
	g_log("Distant view unload: inside - %u slots' nodes and the placed copies dropped in %.2f ms (%u nodes left; unload %u)", nodes,
	      static_cast<double>(end.QuadPart - start.QuadPart) * 1000.0 / static_cast<double>(frequency.QuadPart), NodesHeld(grid), g_unloads);
}

}  // namespace

void InstallDistantViewUnload(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	if (GetPrivateProfileIntA("Route", "DistantViewUnload", 0, iniPath) == 0) {
		return;
	}
	if (std::memcmp(reinterpret_cast<const void*>(kRemoveAll), kRemoveAllBytes, sizeof(kRemoveAllBytes)) != 0 ||
	    std::memcmp(reinterpret_cast<const void*>(kDetachAll), kDetachAllBytes, sizeof(kDetachAllBytes)) != 0) {
		log("Distant view unload: NOT on - 0x007B3DB0 or 0x00481E20 is not the game's own code");
		return;
	}
	g_log = log;
	if (AddStepHook(&BeforeStep, "the distant view's unload inside", log)) {
		log("Distant view unload: on - the distant view is dropped on the first step in an interior and built again by the game outside");
	}
}

}  // namespace obng::plugin
