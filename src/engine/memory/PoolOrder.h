#pragma once

#include <cstring>
#include "PoolOrderLogic.h"

namespace obng::engine::memory::pool_order::engine {

// Steam 1.2.0416. MemoryPool::FreeUnusedPages 0x00402640 calls
// MergeSortList at 0x00402697, after taking the heap lock. Both entry
// points and the fields below agree with the PC1.2.1 MemoryPool layout.
// The allocator at 0x00402480 also consumes head, stride and page state.
inline constexpr Handle kCall = 0x00402697;
inline constexpr Handle kSort = 0x00402190;
static_assert(kCall + 5u + 0xfffffaf4u == kSort);

struct Shape {
	std::uint8_t name[0x40];
	Handle base, head;
	std::uint8_t rest[0x100-0x48];
	std::uint32_t stride, peak;
	Handle use;
	std::uint32_t pages, other, count, committed;
};
static_assert(offsetof(Shape, base) == 0x40 && offsetof(Shape, head) == 0x44);
static_assert(offsetof(Shape, stride) == 0x100 && offsetof(Shape, use) == 0x108);
static_assert(offsetof(Shape, pages) == 0x10c && offsetof(Shape, count) == 0x114);
static_assert(offsetof(Shape, committed) == 0x118 && sizeof(Shape) == 0x11c);

inline void* Pointer(Handle address) {
	return reinterpret_cast<void*>(static_cast<std::uintptr_t>(address));
}

template<class T>
inline T Load(Handle address) {
	T value;
	std::memcpy(&value, Pointer(address), sizeof(value));
	return value;
}

struct Port {
	Handle use;

	bool Committed(unsigned page) const {
		return Load<std::uint16_t>(use + 2u * page) != 0xffffu;
	}
	static Handle Next(Handle h) { return Load<Handle>(h + 4); }
	static Links Read(Handle h) { return Load<Links>(h); }
	static void Write(Handle h, Links links) { std::memcpy(Pointer(h), &links, sizeof(links)); }
};

struct Source {
	Pool pool;
	Handle head;
	Port port;

	explicit Source(Handle self)
		: pool{Load<Handle>(self + offsetof(Shape,base)), Load<Handle>(self + offsetof(Shape,pages)),
		       Load<Handle>(self + offsetof(Shape,stride)), Load<Handle>(self + offsetof(Shape,count))},
		  head(Load<Handle>(self + offsetof(Shape,head))), port{Load<Handle>(self + offsetof(Shape,use))} {}

	Status Prepare(Index& index, Workspace& work, Handle first) const {
		if (!port.use || !first || first != head ||
		    std::uint64_t(port.use) + 2ull * pool.pages > 0x100000000ull) return Status::Shape;
		return index.Build(work, port, first);
	}
};

}  // namespace obng::engine::memory::pool_order::engine
