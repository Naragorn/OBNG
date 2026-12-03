#pragma once

// NiObjectNET::GetExtraData 0x006FF9C0 without its lock, for the one caller that asks every fade node in every cull
// walk: BSFadeNode::OnVisible 0x004A0920 looks up "MAL" (the call at 0x004A0B65, the key the string at 0x00A3FA90).
// Class B: the same search, the same result; the global critical section 0x00B3F600 (entered at 0x006FF9D8 with the
// owner's thread id and count kept at 0x00B3F678 / 0x00B3F67C, left at 0x006FFA77 or 0x006FFA9E) is not taken.
//
// Read 2026-12-03 in the instructions (0x006FF9C0 - 0x006FFAB1): a null key returns 0 before the lock. The count
// is the 16-bit word at object +0x14, the array of entries at +0x10; top = count - 1 and bottom = 0 as signed 16-bit
// values, the loop runs while bottom <= top (a count of 0, or one above 0x8000, finds nothing); the middle is
// (bottom + top) >> 1; the entry's name is its dword +0x08 (0x00452A60); the key is compared with it byte for
// byte, unsigned: equal returns the entry, a larger key goes on above the middle, a smaller one below.
//
// Why the lock can go here (derived): the lock guards an object's array against another thread that inserts into
// or removes from the same object. The cull walk runs on the main thread, which is also the thread the game's own
// code changes a placed object's extra data on; the loader's thread works on objects not yet in the scene. The
// verify mode counts how often another thread holds the lock at the call - for any object - as the bound of that.

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace obng::engine::scene::extra_data_find {

using Handle = std::uint32_t;

enum class Mode : std::uint8_t { Off, Verify, On };

constexpr Mode ModeOf(int key) {
	return key == 1 ? Mode::Verify : key == 2 ? Mode::On : Mode::Off;
}

// The original's comparison (0x006FFA1D - 0x006FFA43): 0 equal, 1 the key larger, -1 smaller, bytes unsigned.
constexpr int Compare(const char* key, const char* name) {
	for (;; ++key, ++name) {
		const unsigned char a = static_cast<unsigned char>(*key);
		const unsigned char b = static_cast<unsigned char>(*name);
		if (a != b) {
			return a < b ? -1 : 1;
		}
		if (a == 0) {
			return 0;
		}
	}
}

// Port: Count(object) - the 16-bit word as stored -, Entry(object, index), Name(entry).
template <class Port>
Handle Find(Port& port, Handle object, const char* key) {
	if (key == nullptr) {
		return 0;
	}
	std::int16_t bottom = 0;
	std::int16_t top = static_cast<std::int16_t>(static_cast<std::uint16_t>(port.Count(object) - 1u));
	while (bottom <= top) {
		const std::int16_t middle = static_cast<std::int16_t>((static_cast<std::int32_t>(bottom) + static_cast<std::int32_t>(top)) >> 1);
		const Handle entry = port.Entry(object, static_cast<std::uint32_t>(static_cast<std::int32_t>(middle)));
		const int order = Compare(key, port.Name(entry));
		if (order == 0) {
			return entry;
		}
		if (order > 0) {
			bottom = static_cast<std::int16_t>(middle + 1);
		} else {
			top = static_cast<std::int16_t>(middle - 1);
		}
	}
	return 0;
}

struct Counts {
	std::uint64_t calls = 0;
	std::uint64_t found = 0;
	std::uint64_t mismatches = 0;      // verify: the search's result is not the original's
	std::uint64_t lockHeldBeside = 0;  // verify: another thread held the lock at the call
};

constexpr Counts Window(const Counts& now, const Counts& last) {
	return Counts{now.calls - last.calls, now.found - last.found, now.mismatches - last.mismatches, now.lockHeldBeside - last.lockHeldBeside};
}

// Whether another thread is inside the lock: its owner's thread id (0 none) against the caller's.
constexpr bool HeldBeside(std::uint32_t owner, std::uint32_t self) {
	return owner != 0 && owner != self;
}

inline int FormatSummary(const Counts& c, Mode mode, std::uint64_t frames, char* out, std::size_t capacity) {
	const double perFrame = frames != 0 ? static_cast<double>(c.calls) / static_cast<double>(frames) : 0.0;
	if (mode == Mode::Verify) {
		return std::snprintf(out, capacity,
		                     "Route: fade node extra data (verify) - %llu lookups (%.0f a frame), %llu found; %llu MISMATCHES with the game's own "
		                     "search; another thread held the lock at %llu of them",
		                     static_cast<unsigned long long>(c.calls), perFrame, static_cast<unsigned long long>(c.found),
		                     static_cast<unsigned long long>(c.mismatches), static_cast<unsigned long long>(c.lockHeldBeside));
	}
	return std::snprintf(out, capacity, "Route: fade node extra data (on) - %llu lookups without the lock (%.0f a frame), %llu found",
	                     static_cast<unsigned long long>(c.calls), perFrame, static_cast<unsigned long long>(c.found));
}

}  // namespace obng::engine::scene::extra_data_find
