#pragma once
// [Route] SoundAttachSpread: the loop sounds of a newly attached cell's references are started over several frames
// instead of all in the frame of the grid's move (the plugin's SoundAttachSpread.cpp).
//
// Read 2026-12-09 (tes4decomp TESObjectREFR.cpp:7115, Oblivion.exe 1.2.416): TESObjectREFR::AttachSound
// 0x004D9310, __thiscall(reference, bool attach), RET 4. With attach it stops and lets go of the reference's old
// sound and, for an activator, a door or a light with a loop sound, calls AudioManager::SpawnSoundReference
// 0x006AE4B0 and keeps the handle in the reference's extra data; without attach it stops the sound. A cell's attach
// calls it for every reference (TESObjectCELL::AttachModels 0x004D5BD0 -> UpdateReferences3DandProcess ->
// TESObjectREFR::UpdateReference3D).
// Measured ([Timed], the flight round the Imperial City, runs obng-profile-ic-flight/20261209-092009 ... -095909):
// the grid's move at the harbour calls it 846 times, 114 of them spawn a sound, 10.5 - 16 ms with the WAV reader
// already cheap ([Route] WavFill; with [Route] SoundBufferShare too) - DirectSound's own work a sound; other
// crossings 2 - 5 ms.
//
// What changes (class B: the same calls, later): on the main thread a frame's attaches run as the game's until
// they have taken kBudgetMs; the rest are kept - the reference with its form id and its vtable - and run on the
// next frames under the same budget, the oldest first. A reference detached in between is taken out of the kept
// ones and detached as the game does; one that is gone when its turn comes (the form id no longer answers with the
// same object) is dropped. With no room the game's own way.
// 64-bit clean: references are handles of the plugin's.
#include <cstddef>
#include <cstdint>

namespace obng::engine::sound::attach_spread {

constexpr double kBudgetMs = 1.0;        // of a frame, for the attaches run at once and for the kept ones each
constexpr std::size_t kMostKept = 4096;  // a grid's move calls it for some thousand references
// Frames in a row the kept ones may stand still because a grid's move is near (their run would fall into the move's
// frame: measured 2026-12-09, 10 spawns and 2.6 - 3.8 ms of the harbour's move were the kept ones of the move before).
constexpr std::uint32_t kMostFramesWaitingForMove = 45;

// A kept attach. `reference` is the row's key: the reference's handle for an AttachSound, the same with its lowest
// bit set (kModelSpawn; references are aligned) for the sound a sound reference gets when its model is attached -
// TES::AttachModel 0x00441EF0 spawns it itself (read 2026-12-09: the call at 0x00441F7F for a base form of type
// 0x0A, the handle it returns unused; measured the same day at the Imperial City's harbour, 10 spawns and 2.5 - 3.1
// ms in the frame of the grid's move after the AttachSound calls were spread). For that kind the spawn's own
// arguments are kept.
constexpr std::uintptr_t kModelSpawn = 1;

struct Kept {
	std::uintptr_t reference = 0;
	std::uint32_t formId = 0;
	std::uintptr_t vtable = 0;
	std::uintptr_t sound = 0;       // model spawn: the base sound, and its form id to know it again
	std::uint32_t soundId = 0;
	float position[3] = {};
	std::uint8_t flags[2] = {};
};

struct Counts {
	std::uint64_t atOnce = 0, kept = 0, later = 0, gone = 0, detached = 0, noRoom = 0, again = 0;
	std::uint64_t longestQueue = 0;
	std::uint64_t framesStoodForMove = 0;
};

enum class Attach : std::uint8_t { Now, Keep, Already };

// The kept attaches, first in first out; a taken-out one leaves a hole the walk passes over. Whether a reference is
// kept is asked at every attach and detach while any wait (thousands a grid's move), so a table answers it: open
// addressing over the references, the slot holding the place in the row + 1.
class Queue {
public:
	std::size_t Waiting() const { return waiting_; }
	bool Full() const { return end_ == kMostKept && begin_ == 0 && waiting_ == kMostKept; }
	bool Has(std::uintptr_t reference) const { return Find(reference) != kNone; }

	bool Add(const Kept& kept) {
		if (kept.reference == 0 || Has(kept.reference)) {
			return false;
		}
		if (end_ == kMostKept) {  // close up to the front
			std::size_t to = 0;
			for (std::size_t i = begin_; i < end_; ++i) {
				if (kept_[i].reference != 0) {
					kept_[to++] = kept_[i];
				}
			}
			begin_ = 0;
			end_ = to;
			Rebuild();
			if (end_ == kMostKept) {
				return false;
			}
		} else if (used_ >= kSlots - kSlots / 4) {  // too many taken-out marks in the table
			Rebuild();
		}
		kept_[end_] = kept;
		Put(kept.reference, end_);
		++end_;
		++waiting_;
		return true;
	}

	// Takes a reference out (it was detached); false when it was not kept.
	bool Remove(std::uintptr_t reference) {
		const std::size_t slot = Find(reference);
		if (slot == kNone) {
			return false;
		}
		kept_[place_[slot] - 1].reference = 0;
		place_[slot] = kGone;
		--waiting_;
		return true;
	}

	// The oldest kept one, taken out; false when none waits.
	bool Next(Kept& out) {
		while (begin_ < end_) {
			const Kept kept = kept_[begin_++];
			if (kept.reference != 0) {
				place_[Find(kept.reference)] = kGone;
				out = kept;
				--waiting_;
				if (begin_ == end_) {
					Clear();
				}
				return true;
			}
		}
		Clear();
		return false;
	}

private:
	static constexpr std::size_t kSlots = 16384;  // a power of two, four times the most kept
	static constexpr std::size_t kNone = ~static_cast<std::size_t>(0);
	static constexpr std::uint16_t kGone = 0xFFFF;  // a taken-out slot: the search goes on past it

	static std::size_t SlotOf(std::uintptr_t reference) {
		return static_cast<std::size_t>((static_cast<std::uint64_t>(reference) * 0x9E3779B97F4A7C15ull) >> 40) & (kSlots - 1);
	}

	std::size_t Find(std::uintptr_t reference) const {
		if (waiting_ == 0) {
			return kNone;
		}
		for (std::size_t slot = SlotOf(reference), n = 0; n < kSlots; slot = (slot + 1) & (kSlots - 1), ++n) {
			const std::uint16_t place = place_[slot];
			if (place == 0) {
				return kNone;
			}
			if (place != kGone && kept_[place - 1].reference == reference) {
				return slot;
			}
		}
		return kNone;
	}

	void Put(std::uintptr_t reference, std::size_t index) {
		std::size_t slot = SlotOf(reference);
		while (place_[slot] != 0 && place_[slot] != kGone) {
			slot = (slot + 1) & (kSlots - 1);
		}
		if (place_[slot] == 0) {
			++used_;
		}
		place_[slot] = static_cast<std::uint16_t>(index + 1);
	}

	void Rebuild() {
		for (std::size_t i = 0; i < kSlots; ++i) {
			place_[i] = 0;
		}
		used_ = 0;
		for (std::size_t i = begin_; i < end_; ++i) {
			if (kept_[i].reference != 0) {
				Put(kept_[i].reference, i);
			}
		}
	}

	void Clear() {
		begin_ = end_ = 0;
		if (used_ != 0) {
			Rebuild();
		}
	}

	Kept kept_[kMostKept];
	std::uint16_t place_[kSlots] = {};
	std::size_t begin_ = 0, end_ = 0, waiting_ = 0, used_ = 0;
};
static_assert(kMostKept < 0xFFFF, "a place in the row + 1 fits the table's 16 bits beside the taken-out mark");

// What an attach on the main thread does: kept ones wait their turn; within the frame's budget and with nobody
// waiting it runs now (those waiting go first, so a later attach never overtakes them).
inline Attach Decide(const Queue& queue, std::uintptr_t reference, double spentMs) {
	if (queue.Has(reference)) {
		return Attach::Already;
	}
	if (queue.Waiting() == 0 && spentMs < kBudgetMs) {
		return Attach::Now;
	}
	return Attach::Keep;
}

}  // namespace obng::engine::sound::attach_spread
