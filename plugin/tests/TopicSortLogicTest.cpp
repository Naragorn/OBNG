// [Route] TopicSort (plugin/src/TopicSortLogic.h): the stable merge sort gives the order the game's bubble sort gives,
// for every shape of list the game's loops reach: sorted, reversed, equal keys, empty nodes inside, one or no item.

#include "Check.h"
#include "TopicSortLogic.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace ts = obng::plugin::topic_sort;
using ts::Handle;

namespace {

// The world of a test: a handle's name, "" for a null name as the game's loop substitutes it.
struct Names {
	std::vector<std::string> byHandle;  // handle h is byHandle[h - 1]; handle 0 is "no item"
	std::uint64_t calls = 0;
	const std::string& Of(Handle h) const { return byHandle[h - 1]; }
	int Compare(Handle a, Handle b) {
		++calls;
		const std::string& x = Of(a);
		const std::string& y = Of(b);
		for (std::size_t i = 0; i < x.size() && i < y.size(); ++i) {
			const int lx = (x[i] >= 'A' && x[i] <= 'Z') ? x[i] + 32 : x[i];
			const int ly = (y[i] >= 'A' && y[i] <= 'Z') ? y[i] + 32 : y[i];
			if (lx != ly) {
				return lx < ly ? -1 : 1;
			}
		}
		return x.size() == y.size() ? 0 : (x.size() < y.size() ? -1 : 1);
	}
};

std::uint32_t Next(std::uint32_t& s) {
	s = s * 1664525u + 1013904223u;
	return s >> 8;
}

// The rebuilt path as the caller runs it on a list's items: the prefix sorted, the rest left.
std::vector<Handle> Rebuilt(std::vector<Handle> items, Names& names) {
	const std::size_t n = ts::SortLength(items.data(), items.size());
	std::vector<Handle> scratch(items.size() + 1);
	ts::StableSort(items.data(), scratch.data(), n, [&](Handle a, Handle b) { return names.Compare(a, b); });
	return items;
}

std::vector<Handle> TheGames(std::vector<Handle> items, Names& names) {
	ts::BubbleAsTheGameDoes(items.data(), items.size(), [&](Handle a, Handle b) { return names.Compare(a, b); });
	return items;
}

bool SameOrder(const std::vector<Handle>& a, const std::vector<Handle>& b) {
	return a.size() == b.size() && ts::FirstDifference(a.data(), b.data(), a.size()) == a.size();
}

// A world of n topics with names from a small alphabet, so that equal keys are common.
Names MakeNames(std::size_t n, std::uint32_t& seed, int alphabet, int length) {
	Names names;
	for (std::size_t i = 0; i < n; ++i) {
		std::string s;
		const int len = 1 + static_cast<int>(Next(seed) % static_cast<std::uint32_t>(length));
		for (int k = 0; k < len; ++k) {
			const int c = static_cast<int>(Next(seed) % static_cast<std::uint32_t>(alphabet));
			s += static_cast<char>((Next(seed) & 1) ? 'a' + c : 'A' + c);
		}
		names.byHandle.push_back(s);
	}
	return names;
}

std::vector<Handle> Identity(std::size_t n) {
	std::vector<Handle> v(n);
	for (std::size_t i = 0; i < n; ++i) {
		v[i] = static_cast<Handle>(i + 1);
	}
	return v;
}

}  // namespace

int main() {
	Section("The prefix the game's passes reach: up to the first node without an item");
	{
		const Handle none[] = {0};
		const Handle all[] = {5, 6, 7};
		const Handle gap[] = {5, 6, 0, 7, 8};
		const Handle first[] = {0, 5, 6};
		Check(ts::PrefixLength(none, 0) == 0, "an empty list: 0");
		Check(ts::PrefixLength(all, 3) == 3, "every node has an item: all");
		Check(ts::PrefixLength(gap, 5) == 2, "a node without an item ends it");
		Check(ts::PrefixLength(first, 3) == 0, "the head without an item: nothing");
		Check(ts::SortLength(all, 3) == 3 && ts::SortLength(gap, 5) == 2, "two or more items: the prefix is sorted");
		const Handle one[] = {9, 0};
		Check(ts::SortLength(one, 2) == 0 && ts::SortLength(none, 0) == 0 && ts::SortLength(first, 3) == 0, "one item or none: nothing to do");
	}

	Section("Small lists");
	{
		Names names;
		names.byHandle = {"b", "a"};
		Check(SameOrder(Rebuilt({1, 2}, names), {2, 1}), "two out of order: swapped");
		Check(SameOrder(Rebuilt({2, 1}, names), {2, 1}), "two in order: left");
		names.byHandle = {"a", "A"};
		Check(SameOrder(Rebuilt({1, 2}, names), {1, 2}) && SameOrder(Rebuilt({2, 1}, names), {2, 1}), "equal keys (case folded): the order is kept");
		Check(SameOrder(Rebuilt({1}, names), {1}) && SameOrder(Rebuilt({}, names), {}), "one item, none: untouched");
	}

	Section("Equal keys keep their order (the game's swap is on a strict above)");
	{
		Names names;
		names.byHandle = {"m", "M", "m", "a", "M", "A"};
		const std::vector<Handle> got = Rebuilt(Identity(6), names);
		Check(SameOrder(got, {4, 6, 1, 2, 3, 5}), "a, A first in their order, then m, M, m, M in theirs");
		Check(SameOrder(got, TheGames(Identity(6), names)), "the game's own algorithm gives the same");
	}

	Section("A node without an item inside: the part behind it is left as it is");
	{
		Names names;
		names.byHandle = {"d", "c", "b", "a", "e", "0"};
		const std::vector<Handle> list = {1, 2, 0, 3, 4, 5};
		const std::vector<Handle> got = Rebuilt(list, names);
		Check(SameOrder(got, {2, 1, 0, 3, 4, 5}), "d, c sorted to c, d; b, a, e, 0 behind the gap untouched");
		Check(SameOrder(got, TheGames(list, names)), "the game's own algorithm gives the same (its passes are n - 1 over the prefix)");
		const std::vector<Handle> head0 = {0, 2, 1};
		Check(SameOrder(Rebuilt(head0, names), head0) && SameOrder(TheGames(head0, names), head0), "an empty head: nothing moves, either way");
	}

	Section("Many lists: the rebuilt order equals the game's, equal keys common");
	{
		std::uint32_t seed = 12345;
		int equal = 0;
		for (int round = 0; round < 400; ++round) {
			const std::size_t n = Next(seed) % 70;
			Names names = MakeNames(n, seed, 1 + static_cast<int>(Next(seed) % 4), 1 + static_cast<int>(Next(seed) % 4));
			std::vector<Handle> list = Identity(n);
			for (std::size_t i = n; i > 1; --i) {
				std::swap(list[i - 1], list[Next(seed) % i]);
			}
			if (n > 3 && (Next(seed) % 4) == 0) {
				list[Next(seed) % n] = 0;  // a node without an item somewhere
			}
			Names a = names, b = names;
			equal += SameOrder(Rebuilt(list, a), TheGames(list, b)) ? 1 : 0;
		}
		Check(equal == 400, "400 random lists with up to 70 topics, names of 1 - 4 letters from 1 - 4 letters, some with a gap");
	}

	Section("The cost: n log n comparisons for 4182 topics, the game's about n squared");
	{
		std::uint32_t seed = 777;
		Names names = MakeNames(4182, seed, 20, 12);
		std::vector<Handle> list = Identity(4182);
		for (std::size_t i = list.size(); i > 1; --i) {
			std::swap(list[i - 1], list[Next(seed) % i]);
		}
		Names a = names, b = names;
		const std::vector<Handle> mine = Rebuilt(list, a);
		const std::vector<Handle> theirs = TheGames(list, b);
		Check(SameOrder(mine, theirs), "the same order");
		Check(a.calls < 4182ull * 13, "the merge sort: under n * 13 comparisons");
		Check(b.calls > 4182ull * 4181 / 2 - 4182, "the game's: about n squared / 2 or more");
		Names c = names;
		const std::vector<Handle> sortedAlready = Rebuilt(mine, c);
		Check(SameOrder(sortedAlready, mine) && c.calls <= 4181, "a list that is sorted already: one comparison a neighbour pair");
	}

	Section("Two orders compared (check mode)");
	{
		const std::vector<Handle> a = {1, 2, 3, 4};
		std::vector<Handle> b = a;
		Check(ts::FirstDifference(a.data(), b.data(), 4) == 4, "the same: n");
		b[2] = 9;
		Check(ts::FirstDifference(a.data(), b.data(), 4) == 2, "the first index that differs");
		b[0] = 7;
		Check(ts::FirstDifference(a.data(), b.data(), 4) == 0, "even earlier");
		Check(ts::FirstDifference(a.data(), b.data(), 0) == 0, "nothing to compare: 0 = n");
	}

	Section("The summary line");
	{
		ts::Counts c;
		c.calls = 2;
		c.items = 8364;
		c.ticks = 400000;
		c.longest = 300000;
		c.compared = 2;
		c.mismatches = 1;
		c.skipped = 3;
		char line[300];
		ts::FormatSummary(c, "check", 1000.0, line, sizeof(line));
		const std::string text(line);
		Check(text.find("Route: topic sort (check)") == 0, "names the mode");
		Check(text.find("2 sorts of 8364 topics") != std::string::npos, "the counts");
		Check(text.find("400.00 ms in all (the longest 300.00 ms)") != std::string::npos, "the times");
		Check(text.find("compared 2, other orders 1") != std::string::npos && text.find("3 left to the game") != std::string::npos, "compared, mismatches, skipped");
		ts::FormatSummary(ts::Counts{}, "on", 0.0, line, sizeof(line));
		Check(std::string(line).find("0 sorts") != std::string::npos && std::string(line).find("0.00 ms") != std::string::npos, "an empty window without a clock");
	}
	return Failures();
}
