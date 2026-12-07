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
	std::size_t m = 0;
	while (m < count && items[m] != 0) {
		++m;
	}
	return m;
}

// How many items the sort touches: the prefix when it has two or more, else none (the game's loops do nothing).
inline std::size_t SortLength(const Handle* items, std::size_t count) {
	const std::size_t m = PrefixLength(items, count);
	return m >= 2 ? m : 0;
}

// Stable merge sort of items[0..n) by cmp(a, b) > 0 meaning "a after b"; scratch holds n handles.
template <class Cmp>
void StableSort(Handle* items, Handle* scratch, std::size_t n, Cmp cmp) {
	if (n < 2) {
		return;
	}
	const std::size_t half = n / 2;
	StableSort(items, scratch, half, cmp);
	StableSort(items + half, scratch, n - half, cmp);
	if (!(cmp(items[half - 1], items[half]) > 0)) {
		return;  // the two halves already follow each other in order
	}
	std::size_t left = 0, right = half, out = 0;
	while (left < half && right < n) {
		// The right element goes first only when the game's own test would swap the pair: left above right.
		scratch[out++] = cmp(items[left], items[right]) > 0 ? items[right++] : items[left++];
	}
	while (left < half) {
		scratch[out++] = items[left++];
	}
	while (right < n) {
		scratch[out++] = items[right++];
	}
	for (std::size_t i = 0; i < n; ++i) {
		items[i] = scratch[i];
	}
}

// The game's own algorithm as a model: items[0..count) with 0 for a node without an item. Used by the tests and
// by nothing else.
template <class Cmp>
void BubbleAsTheGameDoes(Handle* items, std::size_t count, Cmp cmp) {
	std::size_t n = 0;
	for (std::size_t i = 0; i < count; ++i) {
		n += items[i] != 0 ? 1 : 0;
	}
	for (std::size_t pass = 1; pass < n; ++pass) {
		for (std::size_t i = 0; i < count && items[i] != 0; ++i) {
			if (i + 1 < count && items[i + 1] != 0 && cmp(items[i], items[i + 1]) > 0) {
				const Handle t = items[i];
				items[i] = items[i + 1];
				items[i + 1] = t;
			}
		}
	}
}

// The first index at which two orders differ, or n when they are the same.
inline std::size_t FirstDifference(const Handle* a, const Handle* b, std::size_t n) {
	std::size_t i = 0;
	while (i < n && a[i] == b[i]) {
		++i;
	}
	return i;
}

struct Counts {
	std::uint64_t calls = 0;       // sorts made
	std::uint64_t items = 0;       // items sorted, summed
	std::uint64_t ticks = 0;       // clock ticks spent in the sorts (the game's, or the rebuilt, as the mode runs)
	std::uint64_t longest = 0;     // the longest single sort
	std::uint64_t compared = 0;    // check mode: sorts compared
	std::uint64_t mismatches = 0;  // of them with another order
	std::uint64_t skipped = 0;     // sorts left to the game's code (no memory)
};

inline int FormatSummary(const Counts& c, const char* mode, double ticksPerMs, char* out, std::size_t size) {
	const double ms = ticksPerMs > 0.0 ? static_cast<double>(c.ticks) / ticksPerMs : 0.0;
	const double longest = ticksPerMs > 0.0 ? static_cast<double>(c.longest) / ticksPerMs : 0.0;
	return std::snprintf(out, size,
	                     "Route: topic sort (%s) - %llu sorts of %llu topics, %.2f ms in all (the longest %.2f ms); compared %llu, other orders %llu; "
	                     "%llu left to the game",
	                     mode, static_cast<unsigned long long>(c.calls), static_cast<unsigned long long>(c.items), ms, longest,
	                     static_cast<unsigned long long>(c.compared), static_cast<unsigned long long>(c.mismatches),
	                     static_cast<unsigned long long>(c.skipped));
}

}  // namespace obng::plugin::topic_sort
