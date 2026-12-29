#pragma once

#include <cstddef>
#include <cstdint>

#include "ProbeLogic.h"

// Fixed-width snapshot only. Read the manager's counters at summary time.
// Never follow block pointers or query each virtual page from the game.
namespace obng::plugin::probe {

// MemoryHeap 0x00B02020. The base participates in Allocate 0x00401CE9
// and Free 0x00401D66. The free count changes at 0x0040164C/0x00401711.
// These offsets agree with the PC1.2.1 MemoryHeap layout.
struct HeapRegion {
	static constexpr std::size_t kOffset = 0x0C;
	std::uint32_t size, top, peak, base, blocks, head, tail, freeCount;

	// A sample need not be atomic. Never assign a mapping to a wrapped
	// interval or to a heap the game is not using.
	constexpr bool HasRange() const {
		return base && size && size <= UINT32_MAX - base && top <= size;
	}
};
static_assert(sizeof(HeapRegion) == 0x20 && HeapRegion::kOffset + offsetof(HeapRegion, size) == 0x0C);
static_assert(HeapRegion::kOffset + offsetof(HeapRegion, top) == 0x10 && HeapRegion::kOffset + offsetof(HeapRegion, peak) == 0x14);
static_assert(HeapRegion::kOffset + offsetof(HeapRegion, base) == 0x18 && HeapRegion::kOffset + offsetof(HeapRegion, blocks) == 0x1C);
static_assert(HeapRegion::kOffset + offsetof(HeapRegion, freeCount) == 0x28);

template <class Log, class Clock>
void LogHeapRegion(const HeapRegion& h, Log write, Clock now) {
	char line[256];
	FormatGameHeap({h.size, h.top, h.peak, h.blocks}, line, sizeof(line));
	write("%s", line);
	if (h.HasRange()) {
		write("Probe: heap range %08X..%08X top %u peak %u blocks %u free %u tick %lld",
		      h.base, h.base + h.size, h.top, h.peak, h.blocks, h.freeCount, static_cast<long long>(now()));
	}
}

}  // namespace obng::plugin::probe
