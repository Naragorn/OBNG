#pragma once

// Steam 1.2.0416. The heap lock is held around the loop in 0x00402740,
// again at 0x00402765 across the 0x00402770 call to FreeUnusedPages,
// and inside 0x00402640. Decommit occurs at 0x004026F2, after the list
// splice. The PC1.2.1 MemoryPool layout agrees with the allocator at
// 0x00402280. One VirtualAlloc(MEM_RESERVE) at 0x00402324 per pool.
// The IAT entry at 0x00A28084 also matches the destructor at 0x00402412.
#include <array>
#include "PoolBatchLogic.h"
#include "PoolOrder.h"
#include "engine/diagnostics/ImageSpan.h"

namespace obng::engine::memory::pool_batch::engine {
inline constexpr Handle kAll = 0x00402740;
inline constexpr Handle kProcess = 0x00402770;
inline constexpr Handle kOne = 0x00402640;
inline constexpr Handle kFree = 0x004026f2;
inline constexpr Handle kImport = 0x00a28084;
inline constexpr std::uint8_t kCall[] = {0xff,0x15,0x84,0x80,0xa2,0x00};
static_assert(kProcess+5u+0xfffffecbu == kOne);
static_assert(kFree+sizeof(kCall) == 0x004026f8);

inline bool Original() {
	using diagnostics::MatchesImage;
	return MatchesImage(kOne, 0x00402733, 0xda1db608u) &&
	       MatchesImage(kAll, 0x00402795, 0xb058a81au) &&
	       MatchesImage(0x00402280, 0x00402354, 0xacdf4073u);
}

inline Pending ForPool(Handle self) {
	using namespace pool_order::engine;
	return {Load<Handle>(self + offsetof(Shape,base)), Load<Handle>(self + offsetof(Shape,pages))};
}

enum class Result { Installed, Refused, Failed, RollbackFailed };

struct Patch {
	Handle process, drop;

	static std::array<std::uint8_t,6> Code(Handle from, Handle to) {
		std::array<std::uint8_t,6> bytes{0xe8,0,0,0,0,0x90};
		const Handle displacement = to - (from+5);
		std::memcpy(bytes.data()+1, &displacement, 4);
		return bytes;
	}

	template<class Write>
	Result Apply(Write write) const {
		using pool_order::engine::Pointer;
		if (std::memcmp(Pointer(kProcess), Code(kProcess,kOne).data(), 5) != 0 ||
		    std::memcmp(Pointer(kFree), kCall, sizeof(kCall)) != 0) return Result::Refused;
		// With the inner site alone, there is no batch. Every
		// decommit is passed straight to the original import.
		if (!write(kFree, Code(kFree,drop).data(), sizeof(kCall))) return Result::Failed;
		if (write(kProcess, Code(kProcess,process).data(), 5)) return Result::Installed;
		return write(kFree, kCall, sizeof(kCall)) ? Result::Failed : Result::RollbackFailed;
	}
};

struct Context {
	Pending batch;
	bool active;
};

template<class Port>
bool Page(Context* context, Port& port, Handle address, Handle bytes, Handle flags) {
	if (!context || !context->active) return port(address, bytes, flags);
	context->active = false;
	const bool ok = context->batch.Push(port, address, bytes, flags);
	context->active = true;
	return ok;
}

template<class Port, class Process>
Counts Run(Context*& active, Port& port, Handle self, Process process) {
	Context local{ForPool(self),true};
	auto* prior = active;
	active = &local;
	process(self);
	local.active = false;
	local.batch.Flush(port);
	active = prior;
	return local.batch.counts;
}
}  // namespace obng::engine::memory::pool_batch::engine
