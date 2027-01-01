// Every flow of the light list's remove by index (src/engine/render/LightGeometryIndexLogic.h), on a list kept the
// way the game keeps it: AddHead, and a remove that unlinks the node found.

#include <cstdint>
#include <memory>
#include <vector>

#include "Check.h"
#include "engine/render/LightGeometryIndexLogic.h"

using namespace obng::engine::render::light_geometry_index;

namespace {

// Nodes are indices into a pool (0 = none); a freed node's element is poisoned so a read of it would show.
struct List {
	struct Node {
		Handle next = 0, previous = 0, element = 0;
	};
	std::vector<Node> pool = std::vector<Node>(1);
	Handle head = 0;
	std::uint32_t count = 0;
	Handle address = 0x1000;

	Handle next(Handle node) const { return pool[node].next; }
	Handle element(Handle node) const { return pool[node].element; }

	Handle AddHead(Index& index, Handle geometry) {
		const Handle node = Link(geometry);
		Added(index, address, geometry, node);
		return node;
	}

	// A node the index is not told of.
	Handle Link(Handle geometry) {
		pool.push_back(Node{head, 0, geometry});
		const Handle node = static_cast<Handle>(pool.size() - 1);
		if (head != 0) {
			pool[head].previous = node;
		}
		head = node;
		++count;
		return node;
	}

	void Unlink(Handle node) {
		const Node gone = pool[node];
		if (gone.previous != 0) {
			pool[gone.previous].next = gone.next;
		} else {
			head = gone.next;
		}
		if (gone.next != 0) {
			pool[gone.next].previous = gone.previous;
		}
		pool[node] = Node{0, 0, 0xDEAD0000u + node};
		--count;
	}

	Found Remove(Index& index, Handle geometry) {
		const Found found = Locate(index, address, head, count, geometry, *this);
		if (found.node != 0) {
			Removing(index, address, geometry, found.node);
			Unlink(found.node);
		}
		return found;
	}
};

std::unique_ptr<Index> NewIndex() {
	return std::make_unique<Index>();
}

void Modes() {
	Section("The INI value picks the mode");
	Check(ModeOf(0) == Mode::Off && ModeOf(1) == Mode::Route && ModeOf(2) == Mode::Check, "0 off, 1 route, 2 check");
	Check(ModeOf(3) == Mode::Off && ModeOf(-1) == Mode::Off, "anything else is off");
	Check(Shipped() == 0, "off when OBNG.ini has no key");
}

void TheWalk() {
	Section("Without an entry the node is the game's: the first from the head");
	const auto index = NewIndex();
	const auto none = NewIndex();
	List list;
	list.AddHead(*index, 0xA0);
	list.AddHead(*index, 0xB0);
	list.AddHead(*index, 0xC0);
	const Found found = Locate(*none, list.address, list.head, list.count, 0xB0, list);
	Check(found.node != 0 && !found.byIndex && found.walked == 2, "found by the walk, two nodes in");
	Check(Locate(*none, list.address, list.head, list.count, 0xF0, list).walked == 3, "a geometry the list does not hold: nothing, after the whole list");
}

void NotInTheList() {
	Section("A geometry the list does not hold");
	const auto index = NewIndex();
	List list;
	Check(Locate(*index, list.address, 0, 0, 0xF0, list).byIndex, "an empty list needs no walk");
	list.AddHead(*index, 0xA0);
	list.AddHead(*index, 0xB0);
	const Found none = Locate(*index, list.address, list.head, list.count, 0xF0, list);
	Check(none.node == 0 && none.byIndex && none.walked == 0, "the index names every node of the list: nothing, without a walk");
	list.Link(0xC0);
	const Found missed = Locate(*index, list.address, list.head, list.count, 0xC0, list);
	Check(missed.node == list.head && !missed.byIndex, "a node the index was not told of is found by the walk");
	Check(Locate(*index, list.address, list.head, list.count, 0xF0, list).walked == 3, "and nothing is claimed about that list");
	list.Remove(*index, 0xC0);
	Check(Locate(*index, list.address, list.head, list.count, 0xF0, list).byIndex, "until that node is gone");
	list.AddHead(*index, 0xB0);
	Check(list.count == 3 && EntriesOf(*index, list.address) == 2, "a geometry twice is one entry");
	list.Remove(*index, 0xB0);
	const Found twin = Locate(*index, list.address, list.head, list.count, 0xB0, list);
	Check(twin.node != 0 && !twin.byIndex, "its other node is found by the walk, not claimed gone");
}

void Counted() {
	Section("The entries of a list are counted");
	const auto index = NewIndex();
	List one, other;
	other.address = one.address + 0x1C0;
	one.AddHead(*index, 0xA0);
	one.AddHead(*index, 0xB0);
	other.AddHead(*index, 0xA0);
	Check(EntriesOf(*index, one.address) == 2 && EntriesOf(*index, other.address) == 1 && index->listsHeld == 2, "each list by itself");
	one.Remove(*index, 0xA0);
	Emptying(*index, other.address, other.head, other);
	Check(EntriesOf(*index, one.address) == 1 && EntriesOf(*index, other.address) == 0 && index->listsHeld == 1, "an emptied list gives its place back");
	// More lists than the table counts, one geometry each.
	const auto many = NewIndex();
	const std::uint32_t lists = kListsAtMost + 100;
	for (std::uint32_t i = 0; i < lists; ++i) {
		Added(*many, 0x4000 + i * 0x1C0, 0xA0, 1 + i);
	}
	std::uint32_t counted = 0;
	for (std::uint32_t i = 0; i < lists; ++i) {
		counted += HoldsAll(*many, 0x4000 + i * 0x1C0, 1) ? 1 : 0;
	}
	Check(counted == kListsAtMost && many->listsHeld == kListsAtMost && many->held == lists, "a list past the limit is kept but not counted");
	for (std::uint32_t i = 0; i < lists; i += 2) {
		Removing(*many, 0x4000 + i * 0x1C0, 0xA0, 1 + i);
	}
	bool right = true;
	for (std::uint32_t i = 0; i < lists; ++i) {
		const std::uint32_t held = EntriesOf(*many, 0x4000 + i * 0x1C0);
		right = right && held == (i % 2 == 1 && i < kListsAtMost ? 1u : 0u);
	}
	Check(right, "with every second list gone, the others are still found after the gaps were closed");
}

void AnyOrder() {
	Section("Every remove of an added geometry is found without a walk, in any order");
	const auto index = NewIndex();
	List list;
	const std::uint32_t count = 500;
	for (std::uint32_t i = 0; i < count; ++i) {
		list.AddHead(*index, 0x10000 + i * 0xC0);
	}
	std::uint32_t walked = 0, byIndex = 0;
	for (int frame = 0; frame < 3; ++frame) {
		for (std::uint32_t i = 0; i < count; ++i) {
			const std::uint32_t pick = frame == 0 ? i : frame == 1 ? count - 1 - i : (i * 7) % count;
			const Found found = list.Remove(*index, 0x10000 + pick * 0xC0);
			walked += found.walked;
			byIndex += found.byIndex ? 1 : 0;
			list.AddHead(*index, 0x10000 + pick * 0xC0);
		}
	}
	Check(byIndex == 3 * count && walked == 0, "forwards, backwards and scattered: all by the index");
	Check(index->held == count, "the index holds one entry a geometry");
	std::uint32_t nodes = 0;
	for (Handle node = list.head; node != 0; node = list.next(node)) {
		++nodes;
	}
	Check(nodes == count, "the list holds what it held");
}

void Gone() {
	Section("The index never names a node that is gone");
	const auto index = NewIndex();
	List list;
	list.AddHead(*index, 0xA0);
	list.AddHead(*index, 0xB0);
	list.Remove(*index, 0xA0);
	Check(NodeOf(*index, list.address, 0xA0) == 0 && index->held == 1, "a removed node's entry is gone");
	Check(NodeOf(*index, list.address, 0xB0) == list.head, "the other one's stays");
	list.AddHead(*index, 0xC0);
	Emptying(*index, list.address, list.head, list);
	Check(index->held == 0, "a list the game empties leaves no entry");
	Check(NodeOf(*index, list.address, 0xB0) == 0 && NodeOf(*index, list.address, 0xC0) == 0, "none of its geometries is found");
}

void Twice() {
	Section("The same geometry twice in one list");
	const auto index = NewIndex();
	List list;
	const Handle older = list.AddHead(*index, 0xA0);
	list.AddHead(*index, 0xB0);
	const Handle newer = list.AddHead(*index, 0xA0);
	Check(NodeOf(*index, list.address, 0xA0) == newer, "the entry is the newer node's, the one the walk finds first");
	Check(list.Remove(*index, 0xA0).node == newer && NodeOf(*index, list.address, 0xA0) == 0, "it is removed and its entry goes");
	const Found second = list.Remove(*index, 0xA0);
	Check(second.node == older && !second.byIndex, "the older one is found by the walk");
	const Handle first = list.AddHead(*index, 0xD0);
	const Handle twin = list.AddHead(*index, 0xD0);
	Removing(*index, list.address, 0xD0, first);
	Check(NodeOf(*index, list.address, 0xD0) == twin, "removing the node the entry does not name leaves the entry");
}

void TwoLists() {
	Section("Two lights' lists with the same geometries");
	const auto index = NewIndex();
	List one, other;
	other.address = one.address + 0x1C0;
	for (Handle geometry = 0x100; geometry < 0x100 + 0x40 * 50; geometry += 0x40) {
		one.AddHead(*index, geometry);
		other.AddHead(*index, geometry);
	}
	Check(index->held == 100, "an entry a list and geometry");
	Emptying(*index, one.address, one.head, one);
	Check(index->held == 50, "emptying one leaves the other's");
	bool all = true;
	for (Handle geometry = 0x100; geometry < 0x100 + 0x40 * 50; geometry += 0x40) {
		all = all && other.Remove(*index, geometry).byIndex;
	}
	Check(all && index->held == 0, "and every one of them is still found after the gaps were closed");
}

void Full() {
	Section("More entries than the index holds");
	const auto index = NewIndex();
	List list;
	for (std::uint32_t i = 0; i < kHeldAtMost; ++i) {
		Added(*index, 0x2000 + (i % 64) * 0x1C0, 0x100000 + i * 0x10, 1 + i);
	}
	Check(index->held == kHeldAtMost, "filled to its limit");
	Check(!Added(*index, list.address, 0xA0, 5), "one more is not kept");
	list.AddHead(*index, 0xA0);
	Check(!list.Remove(*index, 0xA0).byIndex && list.head == 0, "and its remove walks");
	Check(Added(*index, 0x2000, 0x100000, 77) && NodeOf(*index, 0x2000, 0x100000) == 77, "an entry already there is still renewed");
	bool all = true;
	for (std::uint32_t i = 1; i < kHeldAtMost; ++i) {
		all = all && NodeOf(*index, 0x2000 + (i % 64) * 0x1C0, 0x100000 + i * 0x10) == 1 + i;
	}
	Check(all, "every entry is found in the full index");
	for (std::uint32_t i = 0; i < kHeldAtMost; i += 2) {
		Removing(*index, 0x2000 + (i % 64) * 0x1C0, 0x100000 + i * 0x10, i == 0 ? 77 : 1 + i);
	}
	all = index->held == kHeldAtMost / 2;
	for (std::uint32_t i = 0; i < kHeldAtMost; ++i) {
		const Handle node = NodeOf(*index, 0x2000 + (i % 64) * 0x1C0, 0x100000 + i * 0x10);
		all = all && node == (i % 2 == 0 ? 0 : 1 + i);
	}
	Check(all, "with every second one taken out, the rest is found and the taken ones are not");
}

}  // namespace

int main() {
	Modes();
	TheWalk();
	NotInTheList();
	Counted();
	AnyOrder();
	Gone();
	Twice();
	TwoLists();
	Full();
	return Failures();
}
