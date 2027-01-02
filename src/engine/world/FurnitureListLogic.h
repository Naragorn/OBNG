#pragma once
// [Route] FurnitureList: a person who looks for a bed or a chair looks through the furniture, not through everything that
// lies about - the lists over plain values (the plugin's FurnitureList.cpp fills and asks them).
//
// Measured 2027-01-02 (the flight over Open Bravil, Steam Deck): three to five steps a flight have 12 to 17 ms in the
// people's AI. The stacks (run u1h, 5.91 s and 37.05 s) stand in MiddleHighProcess::FindBedChairs 0x006553E0, called by
// HighProcess::ProcessSleep for a person who has a sleep package and no bed.
// Read (objdump; names from tes4decomp): FindBedChairs hands TESDataHandler::EnumReferencesCloseToPoint 0x00446B90 a
// radius of 8000 units and the filter 0x006505D0; TESWorldSpace's 0x004F0750 goes over the cells in rings; each cell's
// 0x004CBC20 walks its whole reference list and asks for each reference its distance twice and then the filter, which
// asks for the kind of the base object (0x004D74B0: the form type, 0x20 for furniture) after the flags and a list. What
// the filter collects is furniture, in the order of the walk; it always answers false, so no walk ends early.
//
// [Route] CellScriptList walks each loaded cell's list in one frame of 4 (16 for a far cell) and looks at every base
// object's form type anyway. That walk notes the furniture; the search then asks the same two distances and the same
// filter for the noted ones alone, in the same order. A cell without a fresh list (not attached, just attached, a list
// with a new head) is walked, the form type first.
//
// A list is taken when its cell's list has the head it was walked with, when the walk went through to the end and when
// it is at most kMostAge frames old; a noted reference counts while its parent cell is the one it was noted with.
// References enter a cell at the head (0x004D35D0, 0x004D38F0: read for CellAnimList), so a new one is seen at once. A
// destroyed reference is taken out (Forget). The kind of a reference's base object does not change while it stands.
// Class A as far as that reading goes; mode 2 walks as well and counts what the list missed.
// 64-bit clean: cells and references are handles.
#include <atomic>
#include <cstdint>

namespace obng::engine::world::furniture_list {

enum class Mode : std::uint8_t { Off, On, Check };

constexpr Mode ModeOf(int value) { return value == 1 ? Mode::On : value == 2 ? Mode::Check : Mode::Off; }
constexpr int Shipped() { return 0; }

constexpr std::uint8_t kFurniture = 0x20;  // the form type (0x004D74C0)

struct Head {
	std::uint32_t item = 0, next = 0;
	constexpr bool operator==(const Head&) const = default;
};

class Lists {
public:
	static constexpr std::uint32_t kCells = 64, kProbe = 16, kRoom = 160, kMostAge = 64;

	// A walk over a cell's whole list begins.
	void Begin(std::uint32_t cell, Head head, std::uint32_t frame) {
		current_ = nullptr;
		for (std::uint32_t i = 0; i < kProbe && cell != 0; ++i) {
			Cell& c = cells_[(Place(cell) + i) % kCells];
			if (c.cell == cell) {
				current_ = &c;
				break;
			}
			if (current_ == nullptr && (c.cell == 0 || frame - c.walked > kMostAge)) {
				current_ = &c;  // free or stale; the cell's own place may still come
			}
		}
		if (current_ == nullptr) {
			return;
		}
		current_->complete = false;
		Empty(*current_);
		current_->cell = cell;
		current_->head = head;
		current_->walked = frame;
		full_ = false;
	}
	void Note(std::uint32_t reference, std::uint32_t parent) {
		if (current_ == nullptr || reference == 0) {
			return;
		}
		if (current_->count == kRoom) {
			full_ = true;
			return;
		}
		current_->parent[current_->count] = parent;
		current_->reference[current_->count].store(reference, std::memory_order_relaxed);
		++current_->count;
	}
	void End() {
		if (current_ != nullptr) {
			current_->complete = !full_;
		}
		current_ = nullptr;
	}
	void Abort() { current_ = nullptr; }

	// The cell's list, or null when it has to be walked. Asked in the frame `frame`.
	struct Cell;
	const Cell* Find(std::uint32_t cell, Head head, std::uint32_t frame) const {
		for (std::uint32_t i = 0; i < kProbe && cell != 0; ++i) {
			const Cell& c = cells_[(Place(cell) + i) % kCells];
			if (c.cell == cell) {
				return c.complete && c.head == head && frame - c.walked <= kMostAge ? &c : nullptr;
			}
		}
		return nullptr;
	}

	// A reference is gone, from any thread.
	void Forget(std::uint32_t reference) {
		for (Cell& c : cells_) {
			for (std::uint32_t i = 0; i < c.count && i < kRoom; ++i) {
				if (c.reference[i].load(std::memory_order_relaxed) == reference) {
					c.reference[i].store(0, std::memory_order_relaxed);
				}
			}
		}
	}

	struct Cell {
		std::uint32_t cell = 0, walked = 0, count = 0;
		bool complete = false;
		Head head;
		std::uint32_t parent[kRoom] = {};
		std::atomic<std::uint32_t> reference[kRoom] = {};
	};

private:
	static constexpr std::uint32_t Place(std::uint32_t cell) { return (cell >> 4) * 0x9E3779B1u >> 26; }
	static void Empty(Cell& c) {
		for (std::uint32_t i = 0; i < c.count; ++i) {
			c.reference[i].store(0, std::memory_order_relaxed);
		}
		c.count = 0;
	}

	Cell cells_[kCells];
	Cell* current_ = nullptr;
	bool full_ = false;
};

struct Counts {
	unsigned long long listed = 0, walked = 0, asked = 0, checked = 0, missed = 0, extra = 0;
	double ms = 0.0, longestMs = 0.0;
};

}  // namespace obng::engine::world::furniture_list
