#pragma once
// [Fix] TaskMapGuard: the lock-free task maps' read-before-mark race (knowledge/threading.md, "The lock-free task maps
// release a task under its readers"; prior art: OblivionPerfFix's TaskMapReadGuard, remastered-perf-fix-prior-art.md 1).
//
// Read 2026-12-07 in the bytes of Oblivion.exe 1.2.416 and in tes4decomp (TESShared/IOManager.cpp, ModelLoader.cpp):
// the IO manager's queue (LockFreeMap<__int64, NiPointer<BSTask>>, vtable 0x00A36514 by RTTI) and the 32-bit-key maps
// (references, helmets, idles, exterior cells, distant LOD; one folded copy of the code) are Michael's lock-free lists
// with hazard pointers. A node holds its task as a counted pointer (64-bit key: node +8, the next link +0xC; 32-bit
// key: +4 and +8; the mark is bit 0 of the next link). Each thread has three hazard cells in the map's array (owner +4,
// max threads * 3 cells, max threads at [[owner +0x14]]); a reader puts the node it stands on into a cell before it
// touches it, and a retired node is freed only by a scan that finds it in no cell.
//
// The cells protect the node's memory, not its task:
// - RemoveAt (0x00433380 / 0x004BD780) marks the node and releases its task at once, while the node is still in the
//   list and readers may stand on it;
// - the retirement (DeleteNode 0x00432A00 / 0x0043AB20, and its copies inlined in Find 0x00432A60 / 0x0043C070 and
//   FindValue 0x00432C30 / 0x0043C220) releases the task too and writes the retired list's link into the task's field;
// - a replace (SetAt 0x004331F0 / 0x00643000) releases a live node's old task before it stores the new one;
// - while every reader (GetAt, GetFirst, GetNext, FindValue) copies the task field - load, then AddRef - and only then
//   tests the mark, if at all. A reader between its load and its AddRef takes a reference on a freed task, or on a
//   retired node's link as if it were a task (the AddRef then bumps the retired list's link by one).
//
// The fix: a task stays with its node until no other thread's cell holds the node. At a retirement with no other cell
// on the node nothing changes (the game's DeleteNode runs, the task is released there, as before); with one, the node
// waits, task and all, in a small list of the retiring thread until the cells let it go, and then takes the game's
// DeleteNode. RemoveAt's early release is left out, so the release moves to the retirement in the same call. A replace
// exchanges the task in one step and lets the old one wait the same way. Readers are not touched: whatever task field
// they load is alive while their cell holds the node.
//
//   0 off: the game's own (nothing patched).
//   1 observe: the game's order, every removal, retirement and replace counted, and how many of them ran with another
//     thread's cell on the node - the moments the game's release can meet a reader.
//   2 fixed: as above, with the fix.
//
// Class B: the tasks are released in another order when threads overlap; one unit is tested here (the protocol stepped
// through the bad interleavings); the game's gates decide the rest.

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace obng::plugin::task_map_guard {

enum class Mode { kOff, kObserve, kFixed };

constexpr Mode ModeFromIni(int value) {
	return value == 1 ? Mode::kObserve : value == 2 ? Mode::kFixed : Mode::kOff;
}

constexpr const char* ModeName(Mode mode) {
	return mode == Mode::kObserve ? "observe" : mode == Mode::kFixed ? "fixed" : "off";
}

// A cell index that is none of the map's cells.
constexpr std::uint32_t kNotOwn = 0xFFFFFFFFu;

// Whether a hazard cell other than the caller's own three holds the node. `cells` is the map's array (read in rising
// order, as the game's scan copies it), `own` the indices of the caller's cells. A null node is held by no one.
inline bool HeldByAnother(const volatile std::uint32_t* cells, std::uint32_t count, const std::uint32_t (&own)[3], std::uint32_t node) {
	if (node == 0) {
		return false;
	}
	for (std::uint32_t i = 0; i < count; ++i) {
		if (i == own[0] || i == own[1] || i == own[2]) {
			continue;
		}
		if (cells[i] == node) {
			return true;
		}
	}
	return false;
}

// What a retirement does with the node: the game's DeleteNode (release the task, link the node), or the node waits.
enum class Retire { kGame, kPark };

constexpr Retire AtRetire(Mode mode, bool heldByAnother) {
	return mode == Mode::kFixed && heldByAnother ? Retire::kPark : Retire::kGame;
}

// Whether RemoveAt's release right after the mark runs.
constexpr bool EagerReleaseRuns(Mode mode) {
	return mode != Mode::kFixed;
}

// What a replace does: the game's assignment (release the old task, store the new one), or an exchange in one step
// whose old task is released now or waits.
enum class Replace { kGame, kExchangeNow, kExchangePark };

constexpr Replace AtReplace(Mode mode, bool heldByAnother) {
	return mode != Mode::kFixed ? Replace::kGame : heldByAnother ? Replace::kExchangePark : Replace::kExchangeNow;
}

// An entry that waits for the cells: `task` 0 is a node to retire with its task; otherwise `task` is a replaced task
// to release and `node` the node it was read from.
struct Parked {
	std::uint32_t node = 0;
	std::uint32_t task = 0;
};

// One thread's waiting entries for one map interface; used only by that thread, so no synchronisation.
template <std::uint32_t N>
class Parking {
public:
	// False when full: the caller keeps the entry for good (a leak, never a release under a reader).
	bool Add(Parked entry) {
		if (count_ == N) {
			return false;
		}
		entries_[count_++] = entry;
		return true;
	}

	// Hands every entry whose node no other cell holds to `done`, in the order they came, and keeps the rest in order.
	// The entries are taken out first: `done` releases a task, whose destructor may come back here (a nested retirement
	// adds or drains) without disturbing this pass.
	template <class Held, class Done>
	std::uint32_t Drain(Held held, Done done) {
		Parked taken[N];
		const std::uint32_t n = count_;
		for (std::uint32_t i = 0; i < n; ++i) {
			taken[i] = entries_[i];
		}
		count_ = 0;
		std::uint32_t gone = 0;
		for (std::uint32_t i = 0; i < n; ++i) {
			if (held(taken[i].node)) {
				if (!Add(taken[i])) {
					++lost_;
				}
				continue;
			}
			done(taken[i]);
			++gone;
		}
		return gone;
	}

	// Held entries a nested pass left no room for (kept for good by the caller's count; never seen in a test but this one).
	std::uint32_t TakeLost() {
		const std::uint32_t lost = lost_;
		lost_ = 0;
		return lost;
	}

	std::uint32_t Count() const { return count_; }

private:
	Parked entries_[N] = {};
	std::uint32_t count_ = 0;
	std::uint32_t lost_ = 0;
};

// The patches' bytes, for code that will run at `site`. A short jump reaches 127 bytes forward; the builders refuse an
// end it cannot reach or one inside the patch.
constexpr std::uint32_t kRedirectLength = 10;
constexpr std::uint32_t kEagerLength = 9;
constexpr std::uint32_t kReplaceLength = 14;

namespace detail {
inline void Rel32(std::uint8_t* out, std::uint32_t from, std::uint32_t to) {
	const std::uint32_t rel = to - from;
	out[0] = static_cast<std::uint8_t>(rel);
	out[1] = static_cast<std::uint8_t>(rel >> 8);
	out[2] = static_cast<std::uint8_t>(rel >> 16);
	out[3] = static_cast<std::uint8_t>(rel >> 24);
}
inline bool ShortJump(std::uint8_t* out, std::uint32_t from, std::uint32_t to) {
	if (to < from || to - from > 0x7F) {
		return false;
	}
	out[0] = 0xEB;
	out[1] = static_cast<std::uint8_t>(to - from);
	return true;
}
}  // namespace detail

// An inlined DeleteNode, its node in EDI and the interface in ESI: push edi; mov ecx,esi; call deleteNode (thiscall,
// RET 4); jmp short end.
inline bool BuildRedirectPatch(std::uint8_t (&out)[kRedirectLength], std::uint32_t site, std::uint32_t deleteNode, std::uint32_t end) {
	out[0] = 0x57;
	out[1] = 0x8B;
	out[2] = 0xCE;
	out[3] = 0xE8;
	detail::Rel32(out + 4, site + 8, deleteNode);
	return detail::ShortJump(out + 8, site + kRedirectLength, end);
}

// RemoveAt's release, the task field in EDI and the interface in ESI: push edi; push esi; call hook (stdcall, two
// arguments); jmp short end.
inline bool BuildEagerPatch(std::uint8_t (&out)[kEagerLength], std::uint32_t site, std::uint32_t hook, std::uint32_t end) {
	out[0] = 0x57;
	out[1] = 0x56;
	out[2] = 0xE8;
	detail::Rel32(out + 3, site + 7, hook);
	return detail::ShortJump(out + 7, site + kEagerLength, end);
}

// SetAt's replace, the source already pushed and the interface in ESI: push esi; call hook (stdcall, two arguments);
// nops up to the jump that follows.
inline bool BuildReplacePatch(std::uint8_t (&out)[kReplaceLength], std::uint32_t site, std::uint32_t hook) {
	out[0] = 0x56;
	out[1] = 0xE8;
	detail::Rel32(out + 2, site + 6, hook);
	for (std::uint32_t i = 6; i < kReplaceLength; ++i) {
		out[i] = 0x90;
	}
	return true;
}

struct Counts {
	std::uint64_t removals = 0;      // RemoveAt's release point reached (the node just marked)
	std::uint64_t removalsRead = 0;    // of them with another thread's cell on the node
	std::uint64_t retirements = 0;     // DeleteNode and its inlined copies
	std::uint64_t retirementsRead = 0; // of them with another thread's cell on the node
	std::uint64_t replaces = 0;        // a found node's task replaced
	std::uint64_t replacesRead = 0;    // of them with another thread's cell on the node
	std::uint64_t parked = 0;          // fixed: entries that waited for the cells
	std::uint64_t released = 0;        // fixed: of them released later
	std::uint64_t kept = 0;            // fixed: a full list, the entry kept for good
};

inline Counts Window(const Counts& now, const Counts& last) {
	Counts w;
	w.removals = now.removals - last.removals;
	w.removalsRead = now.removalsRead - last.removalsRead;
	w.retirements = now.retirements - last.retirements;
	w.retirementsRead = now.retirementsRead - last.retirementsRead;
	w.replaces = now.replaces - last.replaces;
	w.replacesRead = now.replacesRead - last.replacesRead;
	w.parked = now.parked - last.parked;
	w.released = now.released - last.released;
	w.kept = now.kept - last.kept;
	return w;
}

// The summary line of one map family for a window.
inline int FormatSummary(const char* family, const Counts& w, Mode mode, char* out, std::size_t size) {
	using ull = unsigned long long;
	const int head = std::snprintf(out, size,
	                               "Fix: task map guard (%s), %s - %llu removals, %llu with a reader on the node; %llu retirements, %llu with "
	                               "a reader; %llu replaces, %llu with a reader",
	                               ModeName(mode), family, static_cast<ull>(w.removals), static_cast<ull>(w.removalsRead),
	                               static_cast<ull>(w.retirements), static_cast<ull>(w.retirementsRead), static_cast<ull>(w.replaces),
	                               static_cast<ull>(w.replacesRead));
	if (mode != Mode::kFixed || head < 0 || static_cast<std::size_t>(head) >= size) {
		return head;
	}
	const int tail = std::snprintf(out + head, size - static_cast<std::size_t>(head), "; %llu waited for a reader, %llu released since, %llu kept",
	                               static_cast<ull>(w.parked), static_cast<ull>(w.released), static_cast<ull>(w.kept));
	return tail < 0 ? tail : head + tail;
}

}  // namespace obng::plugin::task_map_guard
