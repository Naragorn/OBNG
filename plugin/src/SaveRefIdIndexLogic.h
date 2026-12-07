#pragma once
// [Route] SaveRefIdIndex: the save's linear form id search.
//
// Read 2026-12-07 from the binary (0x0045E0D0) and tes4decomp (TESShared/TESSaveLoadGame.cpp:3646):
// TESSaveLoadGame::AddNumericIDToArray(id) returns the id itself for a created one (id >= 0xFF000000, 0x00446B80), else
// walks the whole numeric id array (m_pNumericIDArray at this+0x74) for the first slot holding the id, and appends the id
// when none does. SaveNumericID (0x0045F7A0, 0x00460710) calls it for every form id a record writes, so a save is
// quadratic in the number of different ids it holds.
//
// The index answers as the walk does: the first slot of an id, or "not there" - in which case the game appends at the
// array's size. It is built from the array and kept in step by syncing only the entries appended since the last call.
// Everything that changes the array other than an append is seen by a hook (LoadNumericIDArrays 0x0045E3D0 and
// CleanupMaps 0x00462080 call RemoveAll and SetAtGrow; tes4decomp lists no other writer) and invalidates the index, and
// a guard (another array object, a shorter array, a changed first or last synced entry) rebuilds it for anything the
// hooks did not see. What cannot be indexed (no storage, past the limit) is refused: the game's own walk runs.
//
//   0 off: the game's own.
//   1 observe: the game's walk, timed; the entries it reads are derived from its answer.
//   2 on: the index answers (a miss appends as the game's inlined Add does, PlanAppend).
//   3 check: the index's answer is taken first, then the game's walk runs and the two are compared.
//
// Class A (the same computation, faster).

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace obng::plugin::save_ref_id_index {

enum class Mode { kOff, kObserve, kOn, kCheck };

constexpr Mode ModeFromIni(int value) { return value == 1 ? Mode::kObserve : value == 2 ? Mode::kOn : value == 3 ? Mode::kCheck : Mode::kOff; }

constexpr const char* ModeName(Mode mode) { return mode == Mode::kObserve ? "observe" : mode == Mode::kOn ? "on" : mode == Mode::kCheck ? "check" : "off"; }

// The game's check before the walk (0x00446B80: cmp id,0xFF000000; sbb; add): a created id is its own index.
constexpr bool IsCreated(std::uint32_t id) { return id >= 0xFF000000u; }

constexpr std::uint32_t kMaxEntries = 1u << 24;  // 16 million ids; a save with more takes the game's walk

struct View {
	std::uint32_t array;           // a handle for the array object (its address)
	const std::uint32_t* entries;  // the storage (read only); null when the array has none
	std::uint32_t size;
};

enum class Status { kHit, kMiss, kRefused };

struct Answer {
	Status status;
	std::uint32_t slot;  // the first slot of the id; on a miss the size, where the game appends
};

struct Counts {
	std::uint64_t calls = 0;      // ids looked up (created ones are not)
	std::uint64_t created = 0;    // created ids, answered by the game's own first check
	std::uint64_t hits = 0;
	std::uint64_t misses = 0;
	std::uint64_t refused = 0;
	std::uint64_t rebuilds = 0;   // full builds, the first included
	std::uint64_t guardTrips = 0; // of them by the guard
	std::uint64_t synced = 0;     // entries read into the index
	std::uint64_t walked = 0;     // entries the game's walk would have read for the same answers (derived)
	std::uint64_t checked = 0;    // check mode: compared
	std::uint64_t disagreed = 0;
	std::uint64_t ticks = 0;
	std::uint64_t longest = 0;
};

class Index {
public:
	void Invalidate() { valid_ = false; }

	Answer Find(const View& view, std::uint32_t id) {
		++counts_.calls;
		if (view.array == 0 || view.size > kMaxEntries || (view.size != 0 && view.entries == nullptr)) {
			++counts_.refused;
			return Answer{Status::kRefused, 0};
		}
		Sync(view);
		const std::uint32_t slot = Lookup(id);
		if (slot != kNone) {
			++counts_.hits;
			counts_.walked += static_cast<std::uint64_t>(slot) + 1;
			return Answer{Status::kHit, slot};
		}
		++counts_.misses;
		counts_.walked += view.size;
		return Answer{Status::kMiss, view.size};
	}

	const save_ref_id_index::Counts& Counts() const { return counts_; }
	save_ref_id_index::Counts& Mutable() { return counts_; }

private:
	static constexpr std::uint32_t kNone = 0xFFFFFFFFu;

	struct Cell {
		std::uint32_t id;
		std::uint32_t slot;  // kNone: empty
	};

	static std::uint32_t Hash(std::uint32_t id) {
		id ^= id >> 16;
		id *= 0x7feb352du;
		id ^= id >> 15;
		id *= 0x846ca68bu;
		id ^= id >> 16;
		return id;
	}

	std::uint32_t Lookup(std::uint32_t id) const {
		if (cells_.empty()) {
			return kNone;
		}
		const std::uint32_t mask = static_cast<std::uint32_t>(cells_.size()) - 1;
		for (std::uint32_t i = Hash(id) & mask;; i = (i + 1) & mask) {
			if (cells_[i].slot == kNone) {
				return kNone;
			}
			if (cells_[i].id == id) {
				return cells_[i].slot;
			}
		}
	}

	void Insert(std::uint32_t id, std::uint32_t slot) {
		if ((used_ + 1) * 2 > cells_.size()) {
			Grow();
		}
		const std::uint32_t mask = static_cast<std::uint32_t>(cells_.size()) - 1;
		for (std::uint32_t i = Hash(id) & mask;; i = (i + 1) & mask) {
			if (cells_[i].slot == kNone) {
				cells_[i] = Cell{id, slot};
				++used_;
				return;
			}
			if (cells_[i].id == id) {
				return;  // the first slot stays: the walk answers with the first
			}
		}
	}

	void Grow() {
		std::vector<Cell> old;
		old.swap(cells_);
		cells_.assign(old.empty() ? 64 : old.size() * 2, Cell{0, kNone});
		used_ = 0;
		const std::uint32_t mask = static_cast<std::uint32_t>(cells_.size()) - 1;
		for (const Cell& c : old) {
			if (c.slot == kNone) {
				continue;
			}
			std::uint32_t i = Hash(c.id) & mask;
			while (cells_[i].slot != kNone) {
				i = (i + 1) & mask;
			}
			cells_[i] = c;
			++used_;
		}
	}

	void Sync(const View& view) {
		bool rebuild = !valid_ || view.array != array_ || view.size < synced_;
		bool guard = false;
		if (!rebuild && synced_ != 0 && (view.entries[0] != first_ || view.entries[synced_ - 1] != last_)) {
			rebuild = true;
			guard = true;
		}
		if (rebuild) {
			cells_.clear();
			used_ = 0;
			synced_ = 0;
			valid_ = true;
			array_ = view.array;
			++counts_.rebuilds;
			counts_.guardTrips += guard ? 1 : 0;
		}
		for (; synced_ < view.size; ++synced_) {
			Insert(view.entries[synced_], synced_);
			++counts_.synced;
		}
		if (view.size != 0) {
			first_ = view.entries[0];
			last_ = view.entries[view.size - 1];
		}
	}

	std::vector<Cell> cells_;
	std::uint32_t used_ = 0;
	std::uint32_t synced_ = 0;
	std::uint32_t array_ = 0;
	std::uint32_t first_ = 0;
	std::uint32_t last_ = 0;
	bool valid_ = false;
	save_ref_id_index::Counts counts_;
};

// The game's inlined Add (0x0045E10E - 0x0045E177, read): when the size has reached the capacity, grow to size + growBy
// first (0x00452910); then the size becomes size + 1, a nonzero id also raises the count at +0x10, and the id is stored
// at the old size, which is the answer.
struct AppendPlan {
	bool grow;
	std::uint32_t growTo;
	std::uint32_t newSize;
	bool counted;
	std::uint32_t slot;
};

constexpr AppendPlan PlanAppend(std::uint32_t capacity, std::uint32_t size, std::uint32_t growBy, std::uint32_t id) {
	return AppendPlan{size >= capacity, size + growBy, size + 1, id != 0, size};
}

inline void NoteCheck(Counts& c, std::uint32_t predicted, std::uint32_t gameAnswer) {
	++c.checked;
	c.disagreed += predicted != gameAnswer ? 1 : 0;
}

inline Counts Window(const Counts& now, const Counts& last) {
	Counts w;
	w.calls = now.calls - last.calls;
	w.created = now.created - last.created;
	w.hits = now.hits - last.hits;
	w.misses = now.misses - last.misses;
	w.refused = now.refused - last.refused;
	w.rebuilds = now.rebuilds - last.rebuilds;
	w.guardTrips = now.guardTrips - last.guardTrips;
	w.synced = now.synced - last.synced;
	w.walked = now.walked - last.walked;
	w.checked = now.checked - last.checked;
	w.disagreed = now.disagreed - last.disagreed;
	w.ticks = now.ticks - last.ticks;
	w.longest = now.longest;  // since the start
	return w;
}

// The summary line for a window; `ticksPerMs` 0 writes no times.
inline int FormatSummary(const Counts& now, const Counts& last, Mode mode, double ticksPerMs, char* out, std::size_t size) {
	const Counts w = Window(now, last);
	const double ms = ticksPerMs > 0.0 ? static_cast<double>(w.ticks) / ticksPerMs : 0.0;
	const double longest = ticksPerMs > 0.0 ? static_cast<double>(w.longest) / ticksPerMs : 0.0;
	return std::snprintf(out, size,
	                     "Route: save ref id index (%s) - %llu calls (%llu hits, %llu misses, %llu refused) and %llu created, the walk would have read %llu entries; "
	                     "%llu rebuilds (%llu by the guard), %llu entries synced; %.3f ms in the calls (longest since the start %.3f ms); %llu compared, %llu different",
	                     ModeName(mode), static_cast<unsigned long long>(w.calls), static_cast<unsigned long long>(w.hits), static_cast<unsigned long long>(w.misses),
	                     static_cast<unsigned long long>(w.refused), static_cast<unsigned long long>(w.created), static_cast<unsigned long long>(w.walked),
	                     static_cast<unsigned long long>(w.rebuilds), static_cast<unsigned long long>(w.guardTrips), static_cast<unsigned long long>(w.synced), ms, longest,
	                     static_cast<unsigned long long>(w.checked), static_cast<unsigned long long>(w.disagreed));
}

}  // namespace obng::plugin::save_ref_id_index
