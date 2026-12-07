#pragma once
// [Route] TopicSort: TESTopic::SortTopics 0x0052F6D0 as a stable merge sort over the same comparison.
//
// The game's sort (read 2026-12-07, bytes at 0x0052F6D0 and the decompile 0x52f6d0.c): n is the number of list nodes
// with an item; it makes n - 1 passes, each from the list's head over the nodes up to the first node without an item,
// and swaps the items of two neighbours when _mbsicmp (0x009836C9) of their names (the string at topic + 0x1C, "" when
// null) is above 0. No early exit: n squared comparisons.
//
// Why a stable sort gives the same order (derived):
//  - the swap is on a strict "above", so equal neighbours never pass each other: the game's sort is stable;
//  - m, the length of the prefix of nodes with an item, is at most n, so n - 1 passes are at least the m - 1 a
//    bubble sort needs to finish: the prefix ends up fully sorted, and what follows the first empty node is untouched;
//  - a stable sort of a sequence is unique when the comparison is a total preorder (a ranking with ties), so the merge
//    sort below, which takes the right element only when the same call says "above 0", ends in the same order. The
//    comparison is the game's own function, called through its address, so even the locale's treatment of bytes
//    above 127 is the game's. That the locale's comparison is a total preorder is NOT proved here (it is for a
//    single-byte code page: bytes are folded one by one and compared in order); mode 3 compares the two orders.

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace obng::plugin::topic_sort {

using Handle = std::uint32_t;  // a topic as the engine holds it (an address)

// The number of leading items before the first empty node (0 in the list): what the game's passes reach.
inline std::size_t PrefixLength(const Handle* items, std::size_t count) {
	(void)items;
	(void)count;
	return 0;
}

// How many items the sort touches: the prefix when it has two or more, else none (the game's loops do nothing).
inline std::size_t SortLength(const Handle* items, std::size_t count) {
	return PrefixLength(items, count) >= 2 ? PrefixLength(items, count) : 0;
}

// Stable merge sort of items[0..n) by cmp(a, b) > 0 meaning "a after b"; scratch holds n handles.
template <class Cmp>
void StableSort(Handle* items, Handle* scratch, std::size_t n, Cmp cmp) {
	(void)items;
	(void)scratch;
	(void)n;
	(void)cmp;
}

// The game's own algorithm as a model: items[0..count) with 0 for a node without an item. Used by the tests and
// by nothing else.
template <class Cmp>
void BubbleAsTheGameDoes(Handle* items, std::size_t count, Cmp cmp) {
	(void)items;
	(void)count;
	(void)cmp;
}

// The first index at which two orders differ, or n when they are the same.
inline std::size_t FirstDifference(const Handle* a, const Handle* b, std::size_t n) {
	(void)a;
	(void)b;
	return 0 * n;
}

struct Counts {
	std::uint64_t calls = 0;       // sorts made
	std::uint64_t items = 0;       // items sorted, summed
	std::uint64_t ticks = 0;       // clock ticks spent in the sorts (the game's, or the rebuilt, as the mode runs)
	std::uint64_t longest = 0;     // the longest single sort
	std::uint64_t compared = 0;    // check mode: sorts compared
	std::uint64_t mismatches = 0;  // of them with another order
	std::uint64_t skipped = 0;     // sorts left to the game's code (too big a list, no memory)
};

inline int FormatSummary(const Counts& c, const char* mode, double ticksPerMs, char* out, std::size_t size) {
	(void)c;
	(void)mode;
	(void)ticksPerMs;
	(void)out;
	(void)size;
	return 0;
}

}  // namespace obng::plugin::topic_sort
