#pragma once
// The references a cell's animation loop has to call, kept as a short list a cell - the decisions, over plain values
// ([Route] CellAnimList in the plugin's CellAnimList.cpp).
//
// TESObjectCELL::RunAnimations 0x004CCC50 walks the linked list of every loaded cell's references once a frame and calls
// slot +0x160 of each. ReferenceAnimRateLogic.h leaves three of four calls out for the references with nothing to animate;
// the walk itself stays: in the woods at -27 -3 about 3 700 references in 25 cells a frame, about 0.9 of the loop's 1.6 ms
// (measured 2026-12-27, run ta-1: the loop's time less the calls').
//
// Here a cell's linked list is walked in one frame of n only, the cells taking turns, and every reference in it is called
// then. The walk notes the ones that need a call every frame; in the frames between, only those are called, in the list's
// order. An idle reference is so still asked once in n frames, as with ReferenceAnimEvery, and the class C statement is the
// same: one that starts to need the call is noticed up to n - 1 frames late. A cell is walked at once when its list has
// another head than last time (both of the game's insertions, 0x004D35D0 and 0x004D38F0, put a reference in front: read), when a noted
// reference has moved to another cell. A cell with more to note than a list holds is left to the game's loop.
//
// A noted reference that is destroyed is taken out by Forget, called from the end of its destructor. The filter's counts
// make that cheap for the thousands of references that are in no list.
//
// The cells' script loop uses the same lists ([Route] CellScriptList in the plugin's CellScriptList.cpp).
//
// 64-bit clean: cells and references are std::uint32_t handles.
#include <atomic>
#include <cstdint>

namespace obng::engine::scene::cell_anim_list {

// The first place of the cell's list: its item and its next place. Both change when a reference is put in front.
struct Head {
	std::uint32_t item = 0;
	std::uint32_t next = 0;
	constexpr bool operator==(const Head&) const = default;
};

struct Noted {
	std::uint32_t reference = 0;  // 0: destroyed since
	std::uint32_t parent = 0;     // its cell field at the walk
	bool actor = false;
};

// How a cell is served in this frame.
enum class Serve : std::uint8_t {
	Game,  // the game's own loop
	Walk,  // walk the game's list: call every reference, Note the ones that need a call each frame, then End
	List,  // call the noted ones: Size, At
};

struct Counts {
	std::uint64_t lists = 0, game = 0;                         // cells served from their list, by the game's loop
	std::uint64_t first = 0, turn = 0, head = 0, moved = 0;    // cells walked, by reason
	std::uint64_t walked = 0, listed = 0;                      // references met in walks, in lists
	std::uint64_t forgotten = 0;                               // noted references destroyed
};

class Lists {
public:
	static constexpr std::uint32_t kCells = 64;   // a power of two; 25 are loaded at the default grid, 49 at 7 x 7
	static constexpr std::uint32_t kProbe = 16;
	static constexpr std::uint32_t kRoom = 192;   // noted references a cell
	static constexpr std::uint32_t kStale = 256;  // frames after which a cell's place may be taken over
	static constexpr std::uint32_t kFilter = 4096;

	Serve Begin(std::uint32_t cell, Head head, std::uint32_t frame, std::uint32_t every) {
		current_ = every > 1 && cell != 0 ? Claim(cell, frame) : nullptr;
		if (current_ == nullptr) {
			++counts.game;
			return Serve::Game;
		}
		Cell& c = *current_;
		c.seen = frame;
		const bool turn = (frame + c.phase) % every == 0 || frame - c.walked >= every;
		std::uint64_t* reason = !c.known              ? &counts.first
		                        : !(c.head == head)   ? &counts.head
		                        : c.moved             ? &counts.moved
		                        : turn                ? &counts.turn
		                                              : nullptr;
		if (reason == nullptr) {
			++(c.overflow ? counts.game : counts.lists);
			return c.overflow ? Serve::Game : Serve::List;
		}
		++*reason;
		Empty(c);
		c.head = head;
		c.walked = frame;
		return Serve::Walk;
	}

	// During a walk: this reference needs its call every frame.
	void Note(std::uint32_t reference, std::uint32_t parent, bool actor) {
		if (current_ == nullptr || reference == 0) { return; }
		if (current_->count == kRoom) {
			current_->overflow = true;
			return;
		}
		Place& p = current_->places[current_->count++];
		p.parent = parent;
		p.actor = actor;
		p.reference.store(reference, std::memory_order_relaxed);
		filter_[Hash(reference)].fetch_add(1, std::memory_order_relaxed);
	}
	void End() {
		if (current_ != nullptr) { current_->known = true; }
		current_ = nullptr;
	}

	// A walk broken off: the cell is walked again the next time.
	void Abort() { current_ = nullptr; }

	std::uint32_t Size() const { return current_ != nullptr ? current_->count : 0; }
	Noted At(std::uint32_t i) const {
		const Place& p = current_->places[i];
		return {p.reference.load(std::memory_order_relaxed), p.parent, p.actor};
	}
	// A noted reference is in another cell now: walk this one in the next frame.
	void Moved() { current_->moved = true; }

	// A reference is gone: no list may call it again. From any thread; the game's removal from the cell waits for the
	// lock the loop holds, so a list being served is not hit.
	void Forget(std::uint32_t reference) {
		if (reference == 0 || filter_[Hash(reference)].load(std::memory_order_relaxed) == 0) { return; }
		for (Cell& c : cells_) {
			for (std::uint32_t i = 0; i < c.count; ++i) {
				if (c.places[i].reference.load(std::memory_order_relaxed) == reference) {
					c.places[i].reference.store(0, std::memory_order_relaxed);
					filter_[Hash(reference)].fetch_sub(1, std::memory_order_relaxed);
					forgotten_.fetch_add(1, std::memory_order_relaxed);
				}
			}
		}
	}

	// The counts since the last call.
	Counts Take() {
		Counts taken = counts;
		taken.forgotten = forgotten_.exchange(0, std::memory_order_relaxed);
		counts = {};
		return taken;
	}

	Counts counts;

private:
	struct Place {
		std::atomic<std::uint32_t> reference{0};
		std::uint32_t parent = 0;
		bool actor = false;
	};
	struct Cell {
		std::uint32_t cell = 0;
		std::uint32_t seen = 0, walked = 0, phase = 0, count = 0;
		Head head;
		bool known = false, moved = false, overflow = false;
		Place places[kRoom];
	};
	static constexpr std::uint32_t Hash(std::uint32_t reference) { return (reference * 2654435761u) >> 20; }
	static_assert(kFilter == 1u << 12, "Hash gives twelve bits");

	// Takes the cell's noted references out, and the filter's counts with them.
	void Empty(Cell& c) {
		for (std::uint32_t i = 0; i < c.count; ++i) {
			const std::uint32_t was = c.places[i].reference.exchange(0, std::memory_order_relaxed);
			if (was != 0) { filter_[Hash(was)].fetch_sub(1, std::memory_order_relaxed); }
		}
		c.count = 0;
		c.moved = c.overflow = c.known = false;
	}

	// The cell's place, or a free or stale one made its own; null when the probe run is all in use.
	Cell* Claim(std::uint32_t cell, std::uint32_t frame) {
		Cell* spare = nullptr;
		for (std::uint32_t i = 0; i < kProbe; ++i) {
			Cell& c = cells_[(((cell * 2654435761u) >> 26) + i) & (kCells - 1)];
			if (c.cell == cell) {
				if (frame - c.seen > kStale) { c.known = false; }
				return &c;
			}
			if (spare == nullptr && (c.cell == 0 || frame - c.seen > kStale)) { spare = &c; }
		}
		if (spare != nullptr) {
			Empty(*spare);
			spare->cell = cell;
			spare->phase = nextPhase_++;
		}
		return spare;
	}

	Cell cells_[kCells];
	Cell* current_ = nullptr;
	std::uint32_t nextPhase_ = 0;
	std::atomic<std::uint16_t> filter_[kFilter] = {};
	std::atomic<std::uint64_t> forgotten_{0};
};
static_assert((Lists::kCells & (Lists::kCells - 1)) == 0 && Lists::kCells == 1u << 6, "Claim's shift gives six bits");

}  // namespace obng::engine::scene::cell_anim_list
