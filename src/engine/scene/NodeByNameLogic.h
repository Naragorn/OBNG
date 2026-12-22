#pragma once
// [Route] NodeByName: the search of a model's nodes by name in one walk without a virtual call a node.
//
// Read 2026-12-22 (objdump and tes4decomp NiNode.cpp:849, NiAVObject.cpp:272): NiNode::GetObjectByName 0x0070AC00
// compares its own name through NiAVObject::GetObjectByName 0x007073F0 (the C string at +0x08, byte for byte, case
// counts; no name on either side: not this one), then asks every filled child slot in order through the virtual
// +0x58 and returns the first answer. Of the game's vtables 15 hold the first at +0x58 and 25 the second, no other
// (read from .rdata). Actor::ProcessTracking 0x00603500 searches three bones an actor a frame.
//
// Class A: the same objects in the same order. Nothing is remembered between two searches, so a node that is
// attached, detached or renamed cannot give a stale answer. A vtable with another function there is asked through
// it. 64-bit clean: handles.
#include <cstdint>
#include <cstring>

namespace obng::engine::scene::node_by_name {

using Handle = std::uint32_t;

enum class Kind : std::uint8_t {
	Node,   // searched as 0x0070AC00 does
	Leaf,   // only its own name, 0x007073F0
	Other,  // a function that is not the game's
};

inline constexpr std::uintptr_t kPage = 4096;

inline bool FourInPage(const char* p) { return (reinterpret_cast<std::uintptr_t>(p) & (kPage - 1)) <= kPage - 4; }

// Four bytes at a time: the skeletons' names begin alike ("Bip01 "). Four bytes that lie in one page can be read
// whatever the name's end; four that differ or hold the end are settled byte by byte.
inline bool SameName(const char* a, const char* b) {
	for (;; a += 4, b += 4) {
		if (FourInPage(a) && FourInPage(b)) {
			std::uint32_t x, y;
			std::memcpy(&x, a, 4);
			std::memcpy(&y, b, 4);
			if (x == y && ((x - 0x01010101u) & ~x & 0x80808080u) == 0) {
				continue;
			}
		}
		for (int i = 0; i < 4; ++i) {
			if (a[i] != b[i]) {
				return false;
			}
			if (a[i] == 0) {
				return true;
			}
		}
	}
}

// The port:
//   Kind        KindOf(Handle)              by the function at the vtable's +0x58
//   const char* Name(Handle)                +0x08, null for none
//   uint32_t    Slots(Handle node)          +0xB6, read again for every child as the original does
//   Handle      Child(Handle node, i)       a slot, 0 for an empty one
//   Handle      Ask(Handle, const char*)    the virtual +0x58
template <class Port>
Handle Find(Port& port, Handle node, const char* name) {
	const char* own = port.Name(node);
	if (own != nullptr && name != nullptr && SameName(own, name)) {
		return node;
	}
	for (std::uint32_t i = 0; i < port.Slots(node); ++i) {
		const Handle child = port.Child(node, i);
		if (child == 0) {
			continue;
		}
		Handle found = 0;
		switch (port.KindOf(child)) {
			case Kind::Node: found = Find(port, child, name); break;
			case Kind::Leaf: {
				const char* its = port.Name(child);
				found = its != nullptr && name != nullptr && SameName(its, name) ? child : 0;
				break;
			}
			case Kind::Other: found = port.Ask(child, name); break;
		}
		if (found != 0) {
			return found;
		}
	}
	return 0;
}

}  // namespace obng::engine::scene::node_by_name
