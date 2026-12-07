#pragma once
// [Route] FormCastCache: FormComponentCollection::InitFormComponentArray 0x00466E80 without its 25 dynamic casts.
//
// The game's function (read 2026-12-07, bytes at 0x00466E80 and the decompile 0x466e80.c; tes4decomp
// FormComponentCollection.cpp "FUNCTION PC1.2.1 0x00466E80"): memset of the collection's 0x68 bytes (26 pointers),
// then slot 0 = the form and slots 1..25 = __RTDynamicCast (0x009832E6) of the form, from TESForm to one component
// class each (TESAIForm, TESActorBaseData, ... TESSoundFile), all with VfDelta 0 and no reference cast.
//
// Why the results depend only on the form's vtable (derived from the MSVC runtime's cast): the cast finds the
// complete object from the vtable's RTTI locator (the COL before the vtable: this's offset in it), then looks the
// target class up in the complete class's hierarchy and returns the complete object's address plus that base's
// offset, or null when the target is not a base or is ambiguous. For every base reached without virtual inheritance
// that offset is a constant of the complete class. A virtual base's offset is read from the object (through the
// vbtable pointer in it), so a class with virtual inheritance is NOT cached: the hierarchy descriptor (COL + 0x10)
// carries an attributes word at +4 whose bit 1 (value 2) says "some base is virtual". Everything else - no virtual
// base - gives the same answer for every object of that vtable, so the first object's results (taken from the game's
// own function, not recomputed) serve all the others as offsets from the form. Mode 3 runs the game's function
// beside the cache on every call after the first of a vtable and compares all 26 slots.

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "StartupModeLogic.h"

namespace obng::plugin::form_cast_cache {

using Handle = std::uint32_t;  // an engine address, as the 32-bit engine holds it

constexpr std::size_t kSlots = 26;  // the collection's pointers: slot 0 the form, slots 1..25 the casts
constexpr std::uint32_t kVirtualInheritance = 2;  // bit of the class hierarchy descriptor's attributes

// What one vtable's casts came to: for each slot 1..25 either null or the form's address plus a fixed offset.
struct Shape {
	std::uint32_t nullMask = 0;      // bit i set: slot i is null
	std::uint32_t offset[kSlots] = {};  // slot i's result minus the form (modulo 2^32), when not null
};

inline Shape ShapeOf(Handle form, const Handle* results) {
	Shape shape;
	for (std::size_t i = 1; i < kSlots; ++i) {
		if (results[i] == 0) {
			shape.nullMask |= 1u << i;
		} else {
			shape.offset[i] = results[i] - form;  // modulo 2^32, as the engine's addresses are
		}
	}
	return shape;
}

// The 26 slots the game's function would write for this form.
inline void Fill(const Shape& shape, Handle form, Handle* out) {
	out[0] = form;
	for (std::size_t i = 1; i < kSlots; ++i) {
		out[i] = (shape.nullMask >> i & 1u) != 0 ? 0 : form + shape.offset[i];
	}
}

// The first slot at which two filled collections differ, or kSlots when they are the same.
inline std::size_t FirstDifference(const Handle* a, const Handle* b) {
	std::size_t i = 0;
	while (i < kSlots && a[i] == b[i]) {
		++i;
	}
	return i;
}

// Whether a class hierarchy descriptor's attributes allow the cache: no virtual inheritance.
constexpr bool Cacheable(std::uint32_t hierarchyAttributes) {
	return (hierarchyAttributes & kVirtualInheritance) == 0;
}

// Whether an address lies in the game's image [low, high): the vtables and locators the caller reads are the exe's.
constexpr bool InImage(std::uint32_t address, std::uint32_t low, std::uint32_t high) {
	return address >= low && address < high;
}

enum class Route {
	Original,          // the game's function, nothing learned
	OriginalAndLearn,  // the game's function, then its result kept for the vtable
	Cache,             // the cache fills the collection
	Check,             // the game's function runs, the cache's fill is compared with it
};

// `cached`: the table has the form's vtable; `usable`: it may be put there (asked only when it is not cached).
inline Route Choose(startup_mode::Mode mode, bool formNull, bool cached, bool usable) {
	if (!startup_mode::RunsRebuilt(mode) || formNull) {
		return Route::Original;
	}
	if (cached) {
		return mode == startup_mode::Mode::Check ? Route::Check : Route::Cache;
	}
	return usable ? Route::OriginalAndLearn : Route::Original;
}

// A table of shapes by vtable address, fixed in size, without a lock: a slot is claimed by its key, filled, then
// published. Nothing is ever removed.
class Table {
public:
	static constexpr std::size_t kCapacity = 512;

	const Shape* Find(Handle vtable) const {
		if (vtable == 0) {
			return nullptr;
		}
		std::size_t at = Start(vtable);
		for (std::size_t n = 0; n < kCapacity; ++n, at = (at + 1) % kCapacity) {
			const Handle key = entries_[at].key.load(std::memory_order_acquire);
			if (key == vtable) {
				return entries_[at].ready.load(std::memory_order_acquire) ? &entries_[at].shape : nullptr;
			}
			if (key == 0) {
				return nullptr;
			}
		}
		return nullptr;
	}

	// True when the vtable is in the table afterwards (stored now or before); false when the table is full or the
	// key is 0.
	bool Insert(Handle vtable, const Shape& shape) {
		if (vtable == 0) {
			return false;
		}
		std::size_t at = Start(vtable);
		for (std::size_t n = 0; n < kCapacity; ++n, at = (at + 1) % kCapacity) {
			Handle key = entries_[at].key.load(std::memory_order_acquire);
			if (key == 0 && entries_[at].key.compare_exchange_strong(key, vtable, std::memory_order_acq_rel)) {
				entries_[at].shape = shape;
				entries_[at].ready.store(true, std::memory_order_release);
				size_.fetch_add(1, std::memory_order_relaxed);
				return true;
			}
			if (key == vtable) {
				return true;  // another thread's (or an earlier) insert: its shape stands
			}
		}
		return false;
	}

	std::size_t Size() const { return size_.load(std::memory_order_relaxed); }

private:
	struct Entry {
		std::atomic<Handle> key{0};
		std::atomic<bool> ready{false};
		Shape shape;
	};

	static std::size_t Start(Handle vtable) { return static_cast<std::size_t>((vtable >> 2) * 2654435761u >> 23) % kCapacity; }

	Entry entries_[kCapacity];
	std::atomic<std::size_t> size_{0};
};

struct Counts {
	std::uint64_t calls = 0;       // calls of the function
	std::uint64_t cached = 0;      // collections filled from the cache (on) or compared against it (check)
	std::uint64_t learned = 0;     // vtables whose casts were kept
	std::uint64_t unusable = 0;    // calls left to the game: a null form, a vtable outside the image, a virtual base, a full table
	std::uint64_t compared = 0;    // check: collections compared
	std::uint64_t mismatches = 0;  // of them with another slot
	std::uint64_t ticks = 0;       // clock ticks in all calls
	std::uint64_t longest = 0;
};

inline int FormatSummary(const Counts& c, const char* mode, double ticksPerMs, char* out, std::size_t size) {
	const double ms = ticksPerMs > 0.0 ? static_cast<double>(c.ticks) / ticksPerMs : 0.0;
	const double longest = ticksPerMs > 0.0 ? static_cast<double>(c.longest) / ticksPerMs : 0.0;
	const double rate = c.calls != 0 ? 100.0 * static_cast<double>(c.cached) / static_cast<double>(c.calls) : 0.0;
	return std::snprintf(out, size,
	                     "Route: form cast cache (%s) - %llu calls: %llu from the cache (%.1f %%), %llu vtables learned, %llu left to the game; "
	                     "compared %llu, other slots %llu; %.2f ms in all (the longest %.2f ms)",
	                     mode, static_cast<unsigned long long>(c.calls), static_cast<unsigned long long>(c.cached), rate,
	                     static_cast<unsigned long long>(c.learned), static_cast<unsigned long long>(c.unusable),
	                     static_cast<unsigned long long>(c.compared), static_cast<unsigned long long>(c.mismatches), ms, longest);
}

}  // namespace obng::plugin::form_cast_cache
