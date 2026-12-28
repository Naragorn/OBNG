#pragma once

#include <cstdint>
#include <cstring>

#include "SceneUpdateLogic.h"

namespace obng::engine::scene::attach_bound_reuse {

using scene_update::Bound;
using scene_update::Handle;

inline constexpr unsigned kLevels = 8;
inline constexpr unsigned kMinChildren = 6;
inline constexpr unsigned kMaxChildren = 384;

inline bool Same(const Bound& a, const Bound& b) {
	return std::memcmp(&a, &b, sizeof(Bound)) == 0;
}

// A plain NiNode folds the ordered child bounds starting at radius zero.
// A null slot contributes nothing, just like a child with radius zero.
// Retain values only. A different node at this depth must pass the same
// exact comparison. Neither addresses nor object lifetimes enter the key.
struct Entry {
	Bound input[kMaxChildren];
	Bound result;
	unsigned count;
	std::uint16_t control;

	template<class Port>
	bool Match(Port& p, Handle node, Handle slots, unsigned size, std::uint16_t word) {
		bool same = count == size && control == word;
		for (unsigned i = 0; i < size; ++i) {
			const Handle child = p.Child(slots, i);
			if (child == node) {
				count = 0;
				return false;
			}
			const Bound value = child ? p.Read(child) : Bound{};
			if (same && Same(input[i], value)) continue;
			same = false;
			input[i] = value;
		}
		count = size;
		control = word;
		return same;
	}
};

struct Counts {
	unsigned hits{}, original{}, mismatches{};
};

struct Memo {
	Entry level[kLevels];

	// The engine's merge does all arithmetic on a miss. With no contributing
	// children the old centre survives. Never reuse that node's result.
	template<class Port>
	void Update(Port& p, Handle node, unsigned depth, std::uint16_t word, bool compare, Counts& counts) {
		Entry& entry = level[depth];
		const unsigned size = p.Count(node);
		if (size >= kMinChildren && size <= kMaxChildren) {
			if (entry.Match(p, node, p.Slots(node), size, word)) {
				++counts.hits;
				if (!compare) {
					p.Write(node, entry.result);
					return;
				}
				p.OriginalBound(node);
				if (!Same(entry.result, p.Read(node))) {
					++counts.mismatches;
					entry.count = 0;
				}
				return;
			}
			++counts.original;
			p.OriginalBound(node);
			entry.result = p.Read(node);
			if (!(entry.result.radius > 0.0f)) entry.count = 0;
			return;
		}
		++counts.original;
		p.OriginalBound(node);
	}

	// 0x00709EC0 snapshots the parent before updating the node. Hand the
	// remaining chain back at any virtual override or unmasked exception.
	template<class Port>
	Counts Walk(Port& p, Handle node, std::uint16_t word, bool compare) {
		Counts counts{};
		if ((word & 0x3fu) == 0x3fu) {
			for (unsigned depth = 0; node && depth < kLevels && p.Plain(node); ++depth) {
				const Handle parent = p.Parent(node);
				Update(p, node, depth, word, compare, counts);
				node = parent;
			}
		}
		if (node) p.OriginalUpward(node);
		return counts;
	}
};

}  // namespace obng::engine::scene::attach_bound_reuse
