// Every flow of the pass lists' filter (src/engine/render/PassListFilterLogic.h), over a map as the game's memory.

#include "Check.h"
#include "engine/render/PassListFilterLogic.h"

#include <cstdint>
#include <map>
#include <vector>

using namespace obng::engine::render::pass_list_filter;

namespace {
constexpr std::uint32_t kList = 0x100;

struct Memory {
	std::map<std::uint32_t, std::uint32_t> at;
	std::uint32_t Read(std::uint32_t a) { return at.at(a); }
	void Write(std::uint32_t a, std::uint32_t v) { at[a] = v; }
};

std::uint32_t Node(std::uint32_t i) { return 0x1000 + i * 0x10; }

// A list of the items 1..n, and a free chain of one node.
Memory Make(std::uint32_t n) {
	Memory m;
	m.Write(kList + kListHead, n != 0 ? Node(1) : 0);
	m.Write(kList + kListTail, n != 0 ? Node(n) : 0);
	m.Write(kList + kListFree, 0x9000);
	m.Write(0x9000, 0);
	for (std::uint32_t i = 1; i <= n; ++i) {
		m.Write(Node(i) + kNodeNext, i < n ? Node(i + 1) : 0);
		m.Write(Node(i) + kNodePrevious, i > 1 ? Node(i - 1) : 0);
		m.Write(Node(i) + kNodeItem, i);
	}
	return m;
}

std::vector<std::uint32_t> Items(Memory& m, std::uint32_t node) {
	std::vector<std::uint32_t> out;
	for (; node != 0 && out.size() < 100; node = m.Read(node + kNodeNext)) { out.push_back(m.at.count(node + kNodeItem) != 0 ? m.Read(node + kNodeItem) : 0); }
	return out;
}

// The list's links agree both ways, and its tail is its last node.
bool Whole(Memory& m) {
	std::uint32_t before = 0;
	for (std::uint32_t node = m.Read(kList + kListHead); node != 0; node = m.Read(node + kNodeNext)) {
		if (m.Read(node + kNodePrevious) != before) { return false; }
		before = node;
	}
	return m.Read(kList + kListTail) == before;
}
}  // namespace

int main() {
	Section("Every choice of kept items in lists of up to seven");
	bool right = true, asked = true, freed = true;
	for (std::uint32_t n = 0; n <= 7; ++n) {
		for (std::uint32_t mask = 0; mask < 1u << n; ++mask) {
			Memory m = Make(n);
			std::vector<std::uint32_t> kept, out, order;
			for (std::uint32_t i = 1; i <= n; ++i) { ((mask >> (i - 1) & 1u) != 0 ? kept : out).push_back(i); }
			const Taken t = TakeOut(m, kList, [&](std::uint32_t item) {
				order.push_back(item);
				return (mask >> (item - 1) & 1u) != 0;
			});
			for (std::uint32_t i = 0; i < n; ++i) { asked = asked && order.size() == n && order[i] == i + 1; }
			right = right && Items(m, m.Read(kList + kListHead)) == kept && Whole(m) && t.count == out.size() && Items(m, t.first) == out;
			// The game's RemoveAll: the used nodes become the free chain.
			m.Write(kList + kListFree, m.Read(kList + kListHead));
			m.Write(kList + kListHead, 0);
			m.Write(kList + kListTail, 0);
			GiveBack(m, kList, t);
			std::vector<std::uint32_t> all = out;
			all.insert(all.end(), kept.begin(), kept.end());
			freed = freed && Items(m, m.Read(kList + kListFree)) == all;
		}
	}
	Check(right, "the kept ones in their order, the links whole, the others chained in theirs");
	Check(asked, "each item asked once, in order");
	Check(freed, "every node is on the free chain afterwards, none lost, none twice");

	Section("Nothing hidden: nothing written");
	{
		Memory m = Make(4);
		const auto before = m.at;
		const Taken t = TakeOut(m, kList, [](std::uint32_t) { return true; });
		GiveBack(m, kList, t);
		Check(t.count == 0 && m.at == before, "the list as it was");
	}
	return Failures();
}
