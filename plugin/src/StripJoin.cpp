#include "NativeCaches.h"
#include "Memory.h"
#include "engine/scene/StripJoin.h"
#include <atomic>

namespace obng::plugin::native {
namespace {
namespace sj = engine::stripjoin;
// 1.2.0416, NiStream.cpp 868..874 and 7144A6/714506: all links are
// resolved before the +3C pass. NiTriStrips vtable A7F27C (7199F0) inherits
// NiGeometry::PostLinkObject (7232B0). NiGeometry.h and LodMerge.cpp
// agree on B4/B8. Fields also read by 719F20, 71A040 and 915D2F.
constexpr UInt32 kSlot = 0x00A7F2B8, kPost = 0x007232B0, kReplace = 0x0071A040;
constexpr UInt32 kGroup = 0x00728650, kAlloc = 0x00401F00, kFree = 0x00401F20;
struct Geometry {
	UInt8 prefix[0x0c];
	UInt32 controller;
	UInt8 pad[0xa4];
	UInt32 data, skin;
};
struct Data {
	UInt32 vtable, refs;
	UInt16 vertices;
	UInt8 pad[0x12];
	UInt32 positions;
	UInt8 pad2[0xe];
	UInt16 flags;
	UInt32 padding, extra, renderer, locks;
	UInt16 triangles, unused, strips, reserved;
	UInt32 lengths, indices;
};
static_assert(offsetof(Geometry, data) == 0xb4 && offsetof(Geometry, skin) == 0xb8);
static_assert(offsetof(Data, positions) == 0x1c && offsetof(Data, flags) == 0x2e);
static_assert(offsetof(Data, renderer) == 0x38 && offsetof(Data, triangles) == 0x40);
static_assert(offsetof(Data, strips) == 0x44 && offsetof(Data, indices) == 0x4c && sizeof(Data) == 0x50);

std::atomic<unsigned> candidates{}, shared{}, skipped{}, errors{}, accepted{}, strips{}, before{}, after{};
bool verifyOnly;
std::atomic<unsigned> seen{}, otherType{}, vt{}, refCount{}, flags{};

// Build directly in game memory. Until Replace takes both buffers, a
// refused join or a failed second allocation leaves the old mesh intact.
struct Pending {
	using Alloc = UInt16*(__cdecl*)(UInt32);
	UInt16* indices = nullptr;
	bool failed = false;
	Pending() = default;
	Pending(const Pending&) = delete;
	Pending& operator=(const Pending&) = delete;
	~Pending() {
		if (indices) reinterpret_cast<void(__cdecl*)(void*)>(kFree)(indices);
	}

	std::span<UInt16> Allocate(std::size_t n) {
		indices = reinterpret_cast<Alloc>(kAlloc)(static_cast<UInt32>(n * sizeof(UInt16)));
		failed = !indices;
		return {indices,failed ? 0u : n};
	}

	// 71A0A4..71A107 releases the old arrays and recomputes triangle count.
	bool Commit(UInt32 data, std::size_t n) {
		using ReplaceFn = void(__thiscall*)(UInt32,UInt16,UInt16*,UInt16*);
		auto length = reinterpret_cast<Alloc>(kAlloc)(sizeof(UInt16));
		if (!length) return false;
		*length = static_cast<UInt16>(n);
		reinterpret_cast<ReplaceFn>(kReplace)(data,1,length,indices);
		indices = nullptr;
		return true;
	}
};

void Join(const Geometry& shape) {
	if (verifyOnly) ++seen;
	if (!shape.data || shape.skin || shape.controller) return;
	const auto& d = *reinterpret_cast<const Data*>(shape.data);
	if (verifyOnly && d.vtable != 0x00A7F32C) { ++otherType; vt = d.vtable; }
	if (d.vtable != 0x00A7F32C || d.strips < 2) return;
	if (verifyOnly) { refCount = d.refs; flags = d.flags; }
	++candidates;
	// NiStream::m_kObjects keeps one reference, this geometry the other.
	// Refuse sharing (including physics), pooled arrays and live GPU data.
	if (d.refs != 2) { ++shared; return; }
	const unsigned n = d.triangles + 2u * d.strips;
	if (!d.positions || !d.lengths || !d.indices || n > 65535 ||
	    (d.flags & 0xc000) != 0x4000 || d.extra || d.renderer || (d.locks & 0xffff) ||
	    reinterpret_cast<UInt32(__thiscall*)(UInt32)>(kGroup)(shape.data)) {
		++skipped;
		return;
	}
	const auto count = d.strips;
	Pending pending;
	const auto size = sj::BuildInto({reinterpret_cast<const UInt16*>(d.lengths),count},
	    {reinterpret_cast<const UInt16*>(d.indices),n},d.vertices,d.triangles,
	    [&](std::size_t capacity) { return pending.Allocate(capacity); });
	if (pending.failed) { ++errors; return; }
	if (!size) { ++skipped; return; }
	if (!verifyOnly && !pending.Commit(shape.data,size)) { ++errors; return; }
	strips += count;
	before += n;
	after += static_cast<unsigned>(size);
	++accepted;
}

void __fastcall Post(Geometry* shape, void*, void* stream) {
	try { Join(*shape); }
	catch (...) { ++errors; }
	reinterpret_cast<void(__thiscall*)(Geometry*,void*)>(kPost)(shape,stream);
}
}  // namespace

bool InstallJoin(UInt32 mode) {
	const UInt8 alloc[]{0x8b,0x44,0x24,0x04,0x6a,0x01,0x50,0xb9};
	const UInt8 free[]{0x8b,0x44,0x24,0x04,0x85,0xc0,0x74,0x0b};
	const UInt8 group[]{0xa1,0x00,0xfe,0xb3,0x00,0xc3};
	const UInt8 replace[]{0x53,0x55,0x56,0x8b,0xf1};
	const UInt32 link = 0x00719AB0;
	if (!Verify(kSlot,reinterpret_cast<const UInt8*>(&kPost),4) ||
	    !Verify(0x00A7F29C,reinterpret_cast<const UInt8*>(&link),4) ||
	    !Verify(kAlloc,alloc,sizeof(alloc)) || !Verify(kFree,free,sizeof(free)) ||
	    !Verify(kGroup,group,sizeof(group)) || !Verify(kReplace,replace,sizeof(replace))) return false;
	verifyOnly = mode == 1;
	const auto post = reinterpret_cast<UInt32>(&Post);
	return SafeWrite(kSlot,&post,sizeof(post));
}

void LogJoin(LogFn log) {
	if (verifyOnly) log("Join check: %u seen, %u other type (%08X), %u refs, %04X flags",
	    seen.load(),otherType.load(),vt.load(),refCount.load(),flags.load());
	log("StripJoin: %u candidates, %u shared, %u skipped, %u errors, %u %s, %u strips, %u to %u indices",
	    candidates.load(),shared.load(),skipped.load(),errors.load(),accepted.load(),verifyOnly ? "checked" : "joined",
	    strips.load(),before.load(),after.load());
}
}  // namespace obng::plugin::native
