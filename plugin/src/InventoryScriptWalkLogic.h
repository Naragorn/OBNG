#pragma once
// [Fix] InventoryScriptWalk=0|1|2 (CrashFixLogic.h has the modes): the walk over an inventory's item scripts that
// follows a pointer the script it just ran has freed.
//
// Read 2026-12-07 in Oblivion.exe 1.2.0.416 (llvm-objdump of InventoryChanges::RunScripts 0x0048E740 - 0x0048E99C)
// and tes4decomp-public (TESShared/InventoryChanges.cpp:2341):
// - The walk goes over the inventory's list of stacks (InventoryChanges +0: the list's head node; a node: +0 the
//   stack, +4 next) and, for each stack (+0: the head node of its list of extra lists), over the extra lists; an
//   extra list with an initialized script runs it (Script::Run 0x004FBE00, called at 0x0048E89B).
// - Across that call it keeps the outer node ([esp+1Ch]), the stack (ebp), the inner node ([esp+20h]) and the
//   counts it started with: the stacks ([esp+14h]) and the stack's extra lists ([esp+24h]). Afterwards it recounts
//   the stacks into [esp+18h] (0x0048E8A9); only if that count is unchanged does it recount the kept stack's extra
//   lists (0x0048E8CE, reading the stack) into ebx; with that count unchanged too it goes on through the kept inner
//   node (0x0048E918), else through the kept outer node (0x0048E95C). A changed stack count sends it back to the
//   head (0x0048E935), reading no kept pointer.
// - A script that removes one stack and adds another keeps the count while the list's removal frees what the walk
//   keeps: removing the head stack copies node 2 into the head and frees node 2 (BSSimpleList::Remove 0x0065C620),
//   and a removed stack is freed. The walk then reads freed memory (derived; OblivionPerfFix's issue #53 shows the
//   Remastered build's walk, the same code, reading an allocator's free-block header as a stack).
//
// The fix, at the walk that keeps the pointers: the call at 0x0048E89B goes through a stub that runs the script
// exactly as before and then makes the walk's own comparisons on the lists as they are now (Check). Only when the
// walk would read a pointer that is no longer in the lists does mode 2 write an impossible stack count into
// [esp+14h], so the walk takes its own "count changed" branch and starts over from the head, as it does whenever
// a script changes the number of stacks. In every other case nothing is written and the walk goes on bit for bit
// as the game's. Mode 1 only logs the case. Class: a fix (no rebuild): the game's own walk and its own restart.

#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "CrashFixLogic.h"

namespace obng::plugin::inventory_script_walk {

constexpr std::uint32_t kChangesList = 0x00;  // InventoryChanges: the head node of its stacks
constexpr std::uint32_t kNodeItem = 0x00;     // list node: its item
constexpr std::uint32_t kNodeNext = 0x04;     // list node: the next node
constexpr std::uint32_t kItemExtras = 0x00;   // stack (ItemChange): the head node of its extra lists

// The walk's frame after the call returns (esp as at 0x0048E8A0): where it keeps what it compares.
constexpr std::uint32_t kFrameOuterCount = 0x14;  // the stack count it started with ([esp+14h])
constexpr std::uint32_t kFrameOuterNode = 0x1C;   // the outer node
constexpr std::uint32_t kFrameInnerNode = 0x20;   // the inner node
constexpr std::uint32_t kFrameInnerCount = 0x24;  // the stack's extra list count it started with
constexpr std::uint32_t kFrameChanges = 0x28;     // the InventoryChanges (this)

// Longer lists are taken as broken (a loop): nothing is decided on them.
constexpr std::uint32_t kMostNodes = 1u << 16;
// What mode 2 writes into the walk's stack count: no list counts that many.
constexpr std::uint32_t kImpossibleCount = 0xFFFFFFFFu;

// What the walk keeps across the script call.
struct Kept {
	std::uint32_t changes = 0;
	std::uint32_t outerNode = 0;
	std::uint32_t item = 0;
	std::uint32_t innerNode = 0;
	std::uint32_t outerCount = 0;
	std::uint32_t innerCount = 0;
};

enum class Verdict {
	kNothingLost,   // the walk goes on through pointers that are still in the lists
	kCountChanged,  // the stack count changed: the walk starts over by itself
	kItemLost,      // the kept stack is no longer in the list (the walk would read it)
	kInnerLost,     // the kept extra list node is not in the stack's list, whose count is unchanged (it would follow it)
	kOuterLost,     // the kept stack node is no longer in the list (it would follow it)
	kTooLong,       // a list longer than kMostNodes: not decided
};

constexpr const char* VerdictName(Verdict v) {
	return v == Verdict::kItemLost      ? "the kept stack was freed"
	       : v == Verdict::kInnerLost   ? "the kept extra list node was freed"
	       : v == Verdict::kOuterLost   ? "the kept stack node was freed"
	       : v == Verdict::kCountChanged ? "the stack count changed"
	       : v == Verdict::kTooLong     ? "a list too long to walk"
	                                    : "nothing lost";
}

constexpr bool Restarts(Verdict v) { return v == Verdict::kItemLost || v == Verdict::kInnerLost || v == Verdict::kOuterLost; }

// The game's count of a list: its nodes with an item. kMostNodes + 1 for a list that does not end.
template <class Read>
std::uint32_t Count(const Read& read, std::uint32_t head) {
	std::uint32_t n = 0;
	std::uint32_t seen = 0;
	for (std::uint32_t node = head; node != 0; node = read(node + kNodeNext)) {
		if (++seen > kMostNodes) {
			return kMostNodes + 1;
		}
		n += read(node + kNodeItem) != 0 ? 1u : 0u;
	}
	return n;
}

// Whether `node` is one of the list's nodes (`asItem`: whether some node holds `node` as its item). -1: too long.
template <class Read>
int Holds(const Read& read, std::uint32_t head, std::uint32_t wanted, bool asItem) {
	std::uint32_t seen = 0;
	for (std::uint32_t node = head; node != 0; node = read(node + kNodeNext)) {
		if (++seen > kMostNodes) {
			return -1;
		}
		if ((asItem ? read(node + kNodeItem) : node) == wanted) {
			return 1;
		}
	}
	return 0;
}

// The walk's comparisons after the script ran, on the lists as they are now, in the order the walk reads.
template <class Read>
Verdict Check(const Read& read, const Kept& k) {
	const std::uint32_t head = read(k.changes + kChangesList);
	const std::uint32_t outerNow = Count(read, head);
	if (outerNow > kMostNodes) {
		return Verdict::kTooLong;
	}
	if (outerNow != k.outerCount) {
		return Verdict::kCountChanged;
	}
	const int item = Holds(read, head, k.item, true);
	if (item <= 0) {
		return item < 0 ? Verdict::kTooLong : Verdict::kItemLost;
	}
	const std::uint32_t extras = read(k.item + kItemExtras);
	const std::uint32_t innerNow = Count(read, extras);
	if (innerNow > kMostNodes) {
		return Verdict::kTooLong;
	}
	if (innerNow == k.innerCount) {
		const int inner = Holds(read, extras, k.innerNode, false);
		if (inner <= 0) {
			return inner < 0 ? Verdict::kTooLong : Verdict::kInnerLost;
		}
	}
	const int outer = Holds(read, head, k.outerNode, false);
	if (outer <= 0) {
		return outer < 0 ? Verdict::kTooLong : Verdict::kOuterLost;
	}
	return Verdict::kNothingLost;
}

enum class Action { kNone, kLog, kRestart };

constexpr Action Decide(crash_fix::Mode mode, Verdict v) {
	if (mode == crash_fix::Mode::kOff || v == Verdict::kNothingLost || v == Verdict::kCountChanged) {
		return Action::kNone;
	}
	return mode == crash_fix::Mode::kFix && Restarts(v) ? Action::kRestart : Action::kLog;
}

struct Counts {
	std::uint64_t runs = 0;       // item scripts run through the stub
	std::uint64_t lost = 0;       // of them left a pointer the walk would read freed
	std::uint64_t restarted = 0;  // walks sent back to the head (mode 2)
	std::uint64_t tooLong = 0;    // lists too long to decide
};

inline int FormatSummary(const Counts& c, crash_fix::Mode mode, char* out, std::size_t size) {
	return std::snprintf(out, size,
	                     "Fix: inventory script walk (%s) - %llu item scripts run, %llu left a kept pointer freed, %llu walks started "
	                     "over, %llu lists too long to decide",
	                     crash_fix::ModeName(mode), static_cast<unsigned long long>(c.runs), static_cast<unsigned long long>(c.lost),
	                     static_cast<unsigned long long>(c.restarted), static_cast<unsigned long long>(c.tooLong));
}

}  // namespace obng::plugin::inventory_script_walk
