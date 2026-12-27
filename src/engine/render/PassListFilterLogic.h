#pragma once
// Leaving hidden geometries out of the batch renderer's pass lists - the list work, over a port ([Route] PassListCull in the
// plugin's PassListCull.cpp).
//
// The land, the tree billboards, the leaves and the branches are drawn from pass lists by four functions of BSBatchRenderer
// (0x007F6FC0, 0x007F8DB0, 0x007F86C0, 0x007F7EE0). For every item they set lights, textures, constants and the model transform
// up and then draw through the direct entries, where the occlusion culler leaves the hidden ones out - after all that work. In
// the woods at -27 -3 about 250 of 520 tree items a frame are hidden (measured 2026-12-27, Steam Deck).
//
// Here the culler is asked before the function runs, and the hidden items are taken out of the list for the call. Each item's
// set-up reads the item before it only to leave out what is the same (read: tes4decomp ParallaxShader.cpp), so a shorter list
// sets up the same for the items that stay. The nodes taken out go onto the list's free chain after the call, where the
// function puts the others: BSTPersistentList::RemoveAll 0x007AA6C0 gives the old free chain back to the shared pool and makes
// the used nodes the new one.
//
// 64-bit clean: nodes and items are std::uint32_t handles behind the port.
#include <cstdint>

namespace obng::engine::render::pass_list_filter {

// BSTPersistentList, read in 0x007AA6C0 and in the list functions' first instructions.
inline constexpr std::uint32_t kListHead = 0x04;
inline constexpr std::uint32_t kListTail = 0x08;
inline constexpr std::uint32_t kListFree = 0x0C;
inline constexpr std::uint32_t kNodeNext = 0x00;
inline constexpr std::uint32_t kNodePrevious = 0x04;
inline constexpr std::uint32_t kNodeItem = 0x08;

// The nodes taken out of a list, chained by their next pointers, in the list's order.
struct Taken {
	std::uint32_t first = 0;
	std::uint32_t last = 0;
	std::uint32_t count = 0;
};

// Port: std::uint32_t Read(std::uint32_t), void Write(std::uint32_t, std::uint32_t).
// Takes every node out whose item `keeps` refuses; the others stay in their order. `keeps` is asked once an item, in order.
template <class Port, class Keeps>
Taken TakeOut(Port&& port, std::uint32_t list, Keeps&& keeps) {
	Taken taken;
	std::uint32_t before = 0;  // the last node kept
	for (std::uint32_t node = port.Read(list + kListHead); node != 0;) {
		const std::uint32_t next = port.Read(node + kNodeNext);
		if (keeps(port.Read(node + kNodeItem))) {
			if (taken.count != 0) {  // links differ from the list's own only after a node was taken out
				port.Write(before != 0 ? before + kNodeNext : list + kListHead, node);
				port.Write(node + kNodePrevious, before);
			}
			before = node;
		} else {
			if (taken.first == 0) {
				taken.first = node;
			} else {
				port.Write(taken.last + kNodeNext, node);
			}
			taken.last = node;
			++taken.count;
		}
		node = next;
	}
	if (taken.count != 0) {
		port.Write(taken.last + kNodeNext, 0);
		port.Write(before != 0 ? before + kNodeNext : list + kListHead, 0);
		port.Write(list + kListTail, before);
	}
	return taken;
}

// After the function has emptied the list: the nodes taken out join its free chain.
template <class Port>
void GiveBack(Port&& port, std::uint32_t list, const Taken& taken) {
	if (taken.count == 0) { return; }
	port.Write(taken.last + kNodeNext, port.Read(list + kListFree));
	port.Write(list + kListFree, taken.first);
}

}  // namespace obng::engine::render::pass_list_filter
