#pragma once
// [Route] LightListIndex: the remove of a geometry from a light's geometry list finds its node without the walk -
// the decisions over plain values (the plugin's LightListIndex.cpp).
//
// Read (knowledge/shadow-light-list-remove.md; Oblivion.exe 1.2.416, objdump 2026-12-18; names from tes4decomp):
// ShadowSceneNode::RemoveLightsFromGeom 0x007C5750 takes a geometry whose bound moved out of every light that lit it -
// ShadowSceneLight::RemoveTriGeom 0x007D6940 - and 0x007C6100 adds it again to every light in range
// (ShadowSceneLight::AddTriGeom 0x007D5790, AddHead). RemoveTriGeom's NiTPointerList::Remove 0x007D5F80 walks the
// light's list lGeomList (+0xE4) from the head for the node whose element is the geometry. A skinned geometry's
// bound moves every frame, so with n moving geometries under a light the frame walks about n * n / 2 nodes.
//
// The index keeps, for each (list, geometry), the node AddHead made for it. A remove asks the index first and walks
// only when it has no answer.
//
// Why the index never names a freed node: the list's nodes are freed in two places only (read, tes4decomp
// ShadowSceneLight.cpp: every use of lGeomList) - the Remove inside RemoveTriGeom, which the route performs itself
// and which takes the node's entry out, and RemoveAll inside ShadowSceneLight::RemoveAllTriShapes 0x007D21F0, where
// the route takes every entry of the list out first. MoveToBefore moves a node and keeps it.
//
// A geometry the list does not hold (2027-01-01, knowledge/shadow-light-list-remove.md): when a cell leaves,
// ShadowSceneNode::RemoveObjectRecurse 0x007C5D90 asks every light of the scene to remove every geometry, and most
// lights never held it - a walk of the whole list for nothing. The list counts its nodes itself (+0xC: AddHead
// 0x00749865, RemoveHead 0x007C17AE, RemoveTail 0x007D204B, RemovePos 0x007C189B, RemoveAll 0x005738A2), and the index
// counts its entries a list. Every entry is one node of the list, so as many entries as nodes means that every node has
// its entry: what the index does not name is not in the list, and nothing is walked. With fewer entries (a geometry
// held twice, an add the full index refused) the walk decides as before.
//
// Class A: the same node unlinked by the same RemovePos 0x007C17D0, found faster. It differs from the game only if a
// list held the same geometry twice with the indexed node behind the other; the check mode counts that case.
// 64-bit clean: lists, nodes and geometries are 32-bit handles behind the caller's reads.
#include <cstddef>
#include <cstdint>

namespace obng::engine::render::light_geometry_index {

// What OBNG runs with when OBNG.ini has no key.
constexpr int Shipped() {
	return 0;
}

// 1 takes the index's node; 2 checks in the game: every remove walks as the game does, and an index entry that
// names another node than the walk found is counted.
enum class Mode { Off, Route, Check };

constexpr Mode ModeOf(int ini) {
	return ini == 1 ? Mode::Route : ini == 2 ? Mode::Check : Mode::Off;
}

using Handle = std::uint32_t;

// Open addressing with linear probing over a fixed table; an entry more than it may hold is not kept, and its
// remove walks.
inline constexpr std::size_t kCapacity = 1u << 16;
inline constexpr std::size_t kHeldAtMost = kCapacity / 4 * 3;

struct Entry {
	Handle list = 0;  // 0: free
	Handle geometry = 0;
	Handle node = 0;
};

// How many entries the index holds of one list. Lights come and go, so a list without entries gives its place back; a
// list more than the table may hold is not counted, and nothing is claimed about it. So the number is never more than
// the list's entries.
inline constexpr std::size_t kListCapacity = 1u << 12;
inline constexpr std::size_t kListsAtMost = kListCapacity / 4 * 3;

struct ListEntries {
	Handle list = 0;  // 0: free
	std::uint32_t held = 0;
};

struct Index {
	Entry entries[kCapacity];
	std::size_t held = 0;
	ListEntries lists[kListCapacity];
	std::size_t listsHeld = 0;
};

constexpr std::size_t HomeOf(Handle list, Handle geometry) {
	std::uint32_t mixed = (list >> 2) * 2654435761u ^ (geometry >> 2) * 2246822519u;
	mixed ^= mixed >> 15;
	return static_cast<std::size_t>(mixed) & (kCapacity - 1);
}

constexpr std::size_t HomeOfList(Handle list) {
	std::uint32_t mixed = (list >> 2) * 2654435761u;
	mixed ^= mixed >> 15;
	return static_cast<std::size_t>(mixed) & (kListCapacity - 1);
}

// Frees a place and closes the gap, so every entry behind it is still reached from its home.
template <typename T, std::size_t Capacity, typename Home>
constexpr void FreePlace(T (&table)[Capacity], std::size_t place, Home home) {
	std::size_t gap = place;
	for (std::size_t next = (gap + 1) & (Capacity - 1); table[next].list != 0; next = (next + 1) & (Capacity - 1)) {
		const bool reachedOverGap = ((next - home(table[next])) & (Capacity - 1)) >= ((next - gap) & (Capacity - 1));
		if (reachedOverGap) {
			table[gap] = table[next];
			gap = next;
		}
	}
	table[gap] = T{};
}

// The list's place in the count, or the free place where it would go.
constexpr std::size_t PlaceOfList(const Index& index, Handle list) {
	std::size_t place = HomeOfList(list);
	while (index.lists[place].list != 0 && index.lists[place].list != list) {
		place = (place + 1) & (kListCapacity - 1);
	}
	return place;
}

constexpr std::uint32_t EntriesOf(const Index& index, Handle list) {
	return index.lists[PlaceOfList(index, list)].held;
}

constexpr void CountEntry(Index& index, Handle list) {
	ListEntries& counted = index.lists[PlaceOfList(index, list)];
	if (counted.list == 0) {
		if (index.listsHeld >= kListsAtMost) {
			return;
		}
		counted.list = list;
		++index.listsHeld;
	}
	++counted.held;
}

constexpr void UncountEntry(Index& index, Handle list) {
	const std::size_t place = PlaceOfList(index, list);
	if (index.lists[place].list == 0) {
		return;
	}
	if (--index.lists[place].held == 0) {
		FreePlace(index.lists, place, [](const ListEntries& counted) { return HomeOfList(counted.list); });
		--index.listsHeld;
	}
}

// Whether the index names every node of a list that counts `nodes` of them.
constexpr bool HoldsAll(const Index& index, Handle list, std::uint32_t nodes) {
	return EntriesOf(index, list) == nodes;
}

constexpr std::size_t kNone = kCapacity;

constexpr std::size_t PlaceOf(const Index& index, Handle list, Handle geometry) {
	for (std::size_t place = HomeOf(list, geometry);; place = (place + 1) & (kCapacity - 1)) {
		const Entry& entry = index.entries[place];
		if (entry.list == 0) {
			return kNone;
		}
		if (entry.list == list && entry.geometry == geometry) {
			return place;
		}
	}
}

// The node kept for the geometry in this list, 0 when there is none.
constexpr Handle NodeOf(const Index& index, Handle list, Handle geometry) {
	const std::size_t place = PlaceOf(index, list, geometry);
	return place == kNone ? 0 : index.entries[place].node;
}

// After AddHead: the list's new first node is the geometry's. A second node for the same geometry takes the entry.
constexpr bool Added(Index& index, Handle list, Handle geometry, Handle node) {
	if (list == 0 || node == 0) {
		return false;
	}
	for (std::size_t place = HomeOf(list, geometry);; place = (place + 1) & (kCapacity - 1)) {
		Entry& entry = index.entries[place];
		if (entry.list == list && entry.geometry == geometry) {
			entry.node = node;
			return true;
		}
		if (entry.list == 0) {
			if (index.held >= kHeldAtMost) {
				return false;
			}
			entry = Entry{list, geometry, node};
			++index.held;
			CountEntry(index, list);
			return true;
		}
	}
}

constexpr void TakeOut(Index& index, std::size_t place) {
	UncountEntry(index, index.entries[place].list);
	FreePlace(index.entries, place, [](const Entry& entry) { return HomeOf(entry.list, entry.geometry); });
	--index.held;
}

// Before a node is unlinked and freed: its entry goes, when the entry is this node's.
constexpr void Removing(Index& index, Handle list, Handle geometry, Handle node) {
	const std::size_t place = PlaceOf(index, list, geometry);
	if (place != kNone && index.entries[place].node == node) {
		TakeOut(index, place);
	}
}

// Before the game empties a list: every entry of its nodes goes. Nodes is the caller's read of a node.
template <typename Nodes>
void Emptying(Index& index, Handle list, Handle head, const Nodes& nodes) {
	for (Handle node = head; node != 0; node = nodes.next(node)) {
		const std::size_t place = PlaceOf(index, list, nodes.element(node));
		if (place != kNone) {
			TakeOut(index, place);
		}
	}
}

struct Found {
	Handle node = 0;           // 0: the list does not hold the geometry
	bool byIndex = false;      // the index's answer - its node, or that there is none -, without a walk
	std::uint32_t walked = 0;  // nodes the walk looked at
};

// The game's walk: the first node from the head whose element is the geometry.
template <typename Nodes>
Found Walk(Handle head, Handle geometry, const Nodes& nodes) {
	Found found;
	for (Handle node = head; node != 0; node = nodes.next(node)) {
		++found.walked;
		if (nodes.element(node) == geometry) {
			found.node = node;
			break;
		}
	}
	return found;
}

// The node to remove: the index's when it holds the geometry; none without a walk when it names every node of the list
// (`count`: the list's own number of them) and not this geometry; else the walk's.
template <typename Nodes>
Found Locate(const Index& index, Handle list, Handle head, std::uint32_t count, Handle geometry, const Nodes& nodes) {
	const Handle kept = NodeOf(index, list, geometry);
	if (kept != 0 && nodes.element(kept) == geometry) {
		Found found;
		found.node = kept;
		found.byIndex = true;
		return found;
	}
	if (kept == 0 && HoldsAll(index, list, count)) {
		Found found;
		found.byIndex = true;
		return found;
	}
	return Walk(head, geometry, nodes);
}

}  // namespace obng::engine::render::light_geometry_index
