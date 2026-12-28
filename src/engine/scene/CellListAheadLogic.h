#pragma once
// What a walk over a cell's reference list reads of each reference, asked for from memory a block of references at a time
// ([Route] CellListAhead in the plugin's CellListAhead.cpp).
//
// TESObjectREFR::UpdateAnimation 0x004E3F30 reads, for a reference that is neither deleted nor disabled: its base form's type,
// its 3D's child count (+0xB6), the first child (through +0xB0) and that child's controller (+0x0C) - each address known only
// when the one before has arrived (read 2026-12-27). On the Steam Deck the three waits are 0.36 of the function's 0.37 ms a frame
// (measured the same day, run sa-1: 757 of its 821 samples on the instructions behind these loads).
//
// Here the waits of a block overlap: first every reference of the block is asked for, then what each points to, and so on. Only
// reads the game's own walk makes, on the same conditions, and no call of the game between them, so nothing read here can go stale;
// the walk that follows reads everything itself again.
//
// 64-bit clean: addresses are std::uint32_t handles behind a port (Read32, Read16, Prefetch).
#include <cstdint>

namespace obng::engine::scene::cell_list_ahead {

constexpr std::uint32_t kBlock = 16;

constexpr std::uint32_t kRefFlags = 0x08;  // bit 5: deleted, bit 11: disabled
constexpr std::uint32_t kOutOfUse = (1u << 5) | (1u << 11);
constexpr std::uint32_t kRefBase = 0x1C;
constexpr std::uint32_t kRef3D = 0x3C;
constexpr std::uint32_t kRefExtraFirst = 0x48;  // the extra data list's first entry (the list is at +0x44)
constexpr std::uint32_t kFormType = 0x04;
constexpr std::uint32_t kNodeChildren = 0xB0;
constexpr std::uint32_t kNodeChildCount = 0xB6;
constexpr std::uint32_t kObjectController = 0x0C;

enum class For : std::uint8_t { Animation, Script };

// Only the full-rate game's own loop is eligible. A zero period is
// treated as one in ReferenceAnimRate.cpp.
constexpr bool FullRateAllowed(std::uint32_t mode, std::uint32_t period) {
	return (mode == 1 || mode == 2) && period <= 1;
}

// The returned place is only a prediction of the next block boundary.
// The game's walk always loads both words again at the time of the visit.
template <class Port>
std::uint32_t Warm(Port& port, std::uint32_t place, For what) {
	std::uint32_t next[kBlock];
	std::uint32_t n = 0;
	for (std::uint32_t i = 0; i < kBlock && place != 0; ++i) {
		const std::uint32_t reference = port.Read32(place);
		place = port.Read32(place + 4);
		if (reference == 0) { continue; }
		port.Prefetch(reference);
		port.Prefetch(reference + kRefExtraFirst);
		next[n++] = reference;
	}
	std::uint32_t kept = 0;
	for (std::uint32_t i = 0; i < n; ++i) {
		const std::uint32_t reference = next[i];
		if (const std::uint32_t base = port.Read32(reference + kRefBase)) { port.Prefetch(base + kFormType); }
		if (what == For::Script) {
			if (const std::uint32_t extra = port.Read32(reference + kRefExtraFirst)) { port.Prefetch(extra); }
			continue;
		}
		if ((port.Read32(reference + kRefFlags) & kOutOfUse) != 0 || !port.Plain(reference)) { continue; }
		const std::uint32_t node = port.Read32(reference + kRef3D);
		if (node == 0) { continue; }
		port.Prefetch(node + kNodeChildren);
		next[kept++] = node;
	}
	n = kept, kept = 0;
	for (std::uint32_t i = 0; i < n; ++i) {
		if (port.Read16(next[i] + kNodeChildCount) == 0) { continue; }
		const std::uint32_t children = port.Read32(next[i] + kNodeChildren);
		if (!children) { continue; }
		port.Prefetch(children);
		next[kept++] = children;
	}
	for (std::uint32_t i = 0; i < kept; ++i) {
		if (const std::uint32_t child = port.Read32(next[i])) { port.Prefetch(child + kObjectController); }
	}
	return place;
}

}  // namespace obng::engine::scene::cell_list_ahead
