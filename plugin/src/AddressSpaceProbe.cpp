#include "AddressSpaceProbe.h"

#include <windows.h>

#include <cstdint>

namespace obng::plugin {

namespace {

LogFn g_log = nullptr;
DWORD g_everyMs = 0;

// One block reserved and freed at once; its address, or 0 when Windows has none of that size.
UInt32 Try(UInt32 megabytes, DWORD flags) {
	void* block = VirtualAlloc(nullptr, static_cast<SIZE_T>(megabytes) << 20, MEM_RESERVE | flags, PAGE_NOACCESS);
	if (block == nullptr) {
		return 0;
	}
	VirtualFree(block, 0, MEM_RELEASE);
	return static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(block));
}

// The largest block to be had, to 8 MB: halving between a size that fits and one that does not.
UInt32 Largest(DWORD flags, UInt32& address) {
	UInt32 fits = 0, fails = 4096;
	address = 0;
	while (fails - fits > 8) {
		const UInt32 middle = (fits + fails) / 2;
		const UInt32 got = Try(middle, flags);
		if (got != 0) {
			fits = middle;
			address = got;
		} else {
			fails = middle;
		}
	}
	return fits;
}

// What VirtualQuery calls free, as OBVR's Memory line counts it.
void QueriedFree(UInt32& totalMb, UInt32& largestMb) {
	unsigned long long total = 0, largest = 0;
	MEMORY_BASIC_INFORMATION region{};
	for (std::uintptr_t address = 0x10000; VirtualQuery(reinterpret_cast<const void*>(address), &region, sizeof(region)) != 0;) {
		if (region.State == MEM_FREE) {
			total += region.RegionSize;
			largest = region.RegionSize > largest ? region.RegionSize : largest;
		}
		const std::uintptr_t next = reinterpret_cast<std::uintptr_t>(region.BaseAddress) + region.RegionSize;
		if (next <= address) {
			break;
		}
		address = next;
	}
	totalMb = static_cast<UInt32>(total >> 20);
	largestMb = static_cast<UInt32>(largest >> 20);
}

DWORD WINAPI Run(void*) {
	for (;;) {
		Sleep(g_everyMs);
		UInt32 queried = 0, queriedLargest = 0, low = 0, high = 0;
		QueriedFree(queried, queriedLargest);
		const UInt32 anywhere = Largest(0, low);
		const UInt32 topDown = Largest(MEM_TOP_DOWN, high);
		g_log("Probe: address space - VirtualQuery calls %u MB free, the largest block %u MB; VirtualAlloc reserved a block of %u MB at %08X, and "
		      "top down one of %u MB at %08X",
		      queried, queriedLargest, anywhere, low, topDown, high);
	}
}

}  // namespace

void InstallAddressSpaceProbe(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	const UINT seconds = GetPrivateProfileIntA("Probe", "AddressSpaceTry", 0, iniPath);
	if (seconds == 0) {
		return;
	}
	g_log = log;
	g_everyMs = seconds * 1000;
	const HANDLE thread = CreateThread(nullptr, 0, &Run, nullptr, 0, nullptr);
	if (thread != nullptr) {
		CloseHandle(thread);
	}
	log("Probe: address space - every %u s the largest block VirtualAlloc reserves is logged beside what VirtualQuery calls free", seconds);
}

}  // namespace obng::plugin
