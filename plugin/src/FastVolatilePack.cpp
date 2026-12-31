// The volatile pack's skip in the game: see FastVolatilePack.h.

#include "FastVolatilePack.h"

#include <windows.h>

#include <cstdio>
#include <cstring>
#include <unordered_map>
#include <vector>

#include "ShadowRecorder.h"
#include "engine/render/VolatileLayout.h"
#include "engine/render/VolatilePackCredit.h"
#include "engine/render/VolatilePackLogic.h"

namespace obng::plugin {
namespace {

namespace vp = obng::engine::render::volatile_pack;

template <class T>
T At(UInt32 address) {
	return *reinterpret_cast<volatile const T*>(static_cast<std::uintptr_t>(address));
}

constexpr UInt32 kPacker = 0x00763130;
constexpr UInt8 kPackerBytes[] = {0x83, 0xEC, 0x1C, 0x53, 0x56};  // sub esp,1Ch; push ebx; push esi (read)
constexpr UInt32 kUnlock = 0x00776D80;
constexpr UInt8 kUnlockBytes[] = {0x56, 0x8B, 0xF1, 0x8B, 0x46, 0x4C};  // push esi; mov esi,ecx; mov eax,[esi+4Ch] (read)

// Offsets (read: re/functions/0x00763130.md, 0x0076FE20.md, 0x00776D80.md, 0x0076F590.md).
constexpr UInt32 kDataVertices = 0x08;      // u16
constexpr UInt32 kDataPositions = 0x1C;
constexpr UInt32 kDataNormals = 0x20;
constexpr UInt32 kDataColours = 0x24;
constexpr UInt32 kDataConsistency = 0x2E;   // u16: nibble and dirty bits
constexpr UInt32 kRecordStreamCount = 0x1C;
constexpr UInt32 kRecordChips = 0x24;
constexpr UInt32 kChipBuffer = 0x08;
constexpr UInt32 kManagerStaging = 0x40;
constexpr UInt32 kManagerBytes = 0x4C;
constexpr UInt32 kDeclEntryCount = 0x1C;
constexpr UInt32 kDeclStreams = 0x24;       // 0x10-byte records: +0x08 entries, +0x0C stride
constexpr UInt32 kEntrySize = 0x1C;         // +0x04 offset, +0x08 selector
constexpr UInt32 kSelectorColour = 4;
constexpr UInt32 kColourBytes = 16;
constexpr UInt32 kMaxStreams = 8;

// The geometry groups (read 2026-11-09, re/functions/0x007829A0.md and the
// instructions of 0x0077DE40, 0x0077DEE0, 0x00782910, 0x00782930): a record's
// owner at +0x04 allocates its chips. NiDynamicGeometryGroup (vtable
// 0x00A8B03C) hands every record of a stride the same ring buffer at offset
// 0 with DISCARD, so nothing a pack writes survives the next record's.
// NiUnsharedGeometryGroup (vtable 0x00A8AF88, the singleton at 0x00B428A0)
// creates one vertex buffer per record and stream (CreateVertexBuffer, write
// only, D3DPOOL_MANAGED - it survives a device reset) and releases it with
// the chip. A volatile record is moved from the dynamic group to the
// unshared one with the engine's own unregister and register
// (0x00782930: the counter down, the owner cleared, every stream's chip and
// the index buffer released; 0x00782910: the counter up, the owner set);
// the next pack, run as a mutable one with every dirty bit, allocates
// through the new owner and fills the record's own buffers.
constexpr UInt32 kRecordOwner = 0x04;
constexpr UInt32 kDynamicGroupVtable = 0x00A8B03C;
constexpr UInt32 kUnsharedGroupVtable = 0x00A8AF88;
constexpr UInt32 kUnsharedGroupGlobal = 0x00B428A0;
// The dynamic group's singleton: read at 0x0077EA10 (its Create: MOV EAX,[0x00B428A4], stored at 0x0077EA2E), the
// same address in tes4decomp's NiDynamicGeometryGroup.h.
constexpr UInt32 kDynamicGroupGlobal = 0x00B428A4;
constexpr UInt32 kGroupDevice = 0x08;
constexpr UInt32 kGroupUnregister = 0x00782930;  // __thiscall(group; record), RET 4
constexpr UInt32 kGroupRegister = 0x00782910;    // __thiscall(group; record), RET 4
using GroupRecordFn = void(__fastcall*)(void* group, void* edx, UInt32 record);
volatile LONG64 g_moved = 0;
volatile LONG64 g_returned = 0;
volatile LONG64 g_ringPacks = 0;

bool OwnedBy(UInt32 record, UInt32 groupVtable) {
	const UInt32 owner = At<UInt32>(record + kRecordOwner);
	return owner != 0 && At<UInt32>(owner) == groupVtable;
}

// Moves the record to the group whose singleton is at groupGlobal, with the engine's own unregister and register;
// false, and nothing done, when that group is not usable. The next pack allocates through the new owner.
bool MoveRecord(UInt32 record, UInt32 groupGlobal, UInt32 groupVtable, volatile LONG64& count) {
	const UInt32 group = At<UInt32>(groupGlobal);
	if (group == 0 || At<UInt32>(group) != groupVtable || At<UInt32>(group + kGroupDevice) == 0) {
		return false;
	}
	const UInt32 owner = At<UInt32>(record + kRecordOwner);
	reinterpret_cast<GroupRecordFn>(kGroupUnregister)(reinterpret_cast<void*>(static_cast<std::uintptr_t>(owner)), nullptr, record);
	reinterpret_cast<GroupRecordFn>(kGroupRegister)(reinterpret_cast<void*>(static_cast<std::uintptr_t>(group)), nullptr, record);
	InterlockedIncrement64(&count);
	return true;
}

using PackerFn = UInt32(__fastcall*)(void* self, void* edx, UInt32 record, UInt32 data, UInt32 skin, UInt32 partition, UInt32 decl, UInt32 force);
using UnlockFn = UInt32(__fastcall*)(void* self, void* edx, UInt32 buffer);

enum class Mode { Off, Route, Shadow };
Mode g_mode = Mode::Off;
PackerFn g_packer = nullptr;
UnlockFn g_unlock = nullptr;
LogFn g_log = nullptr;
bool g_layouts = false;
volatile LONG64 g_equivalent = 0;
UnlockListener g_listener = nullptr;

// 0x0076FE20 and 0x00770120 use this declaration's slots +6C/+70/+74.
// 0x00771150 reads +28 (modified) and +30 (the device declaration).
// The shipped vtable and NiDX9ShaderDeclaration.cpp agree. Only inspect
// the incoming declaration, never an address from an earlier draw.
constexpr UInt32 kDx9Declaration = 0x00A89C74;
constexpr UInt32 kRecordDeclaration = 0x0C;
constexpr UInt32 kRecordStrides = 0x20;
constexpr UInt32 kDeviceDeclaration = 0x30;
constexpr UInt32 kModified = 0x28;
constexpr UInt32 kDeclarationStreams = 0x20;
constexpr UInt32 kSoftware = 0x34;
constexpr UInt32 kPartitionRecord = 0x28;
static_assert(sizeof(vp::Element) == kEntrySize);

struct Stream {
	vp::Binding binding{};
	vp::Layout layout{};
};

struct Draw {
	UInt32 record, data, skin, partition, decl;
};

// The pack writes the partition record's stride even when the vertex
// buffer is large enough for both layouts. Check the actual stride too.
// Offsets from 0x00763130, 0x0076FE20 and 0x0076F590 (re/functions).
bool ReadStream(const Draw& draw, Stream& out) {
	const auto [record, data, skin, partition, decl] = draw;
	if (!decl || !skin || !partition || At<UInt32>(partition + kPartitionRecord) != record ||
	    At<UInt32>(decl) != kDx9Declaration || At<UInt8>(decl + kModified) || !At<UInt32>(decl + kDeviceDeclaration) ||
	    At<UInt32>(decl + kDeclarationStreams) != 1 || At<UInt32>(record + kRecordStreamCount) != 1) {
		return false;
	}
	const auto count = At<UInt32>(decl + kDeclEntryCount);
	const auto stream = At<UInt32>(decl + kDeclStreams);
	const auto strides = At<UInt32>(record + kRecordStrides);
	const auto chips = At<UInt32>(record + kRecordChips);
	const auto owner = At<UInt32>(record + kRecordOwner);
	if (count != vp::kHead.count || !stream || !strides || !chips || !owner || At<UInt32>(owner) != kUnsharedGroupVtable) {
		return false;
	}
	const auto chip = At<UInt32>(chips);
	const auto entries = At<UInt32>(stream + 8);
	const auto stride = At<UInt32>(stream + 12);
	const auto vertices = At<UInt16>(partition + 0x1C);
	if (!chip || !entries || stride != vp::kHead.stride || stride != At<UInt32>(strides) || !vertices ||
	    vertices != At<UInt32>(record + 0x14) || At<UInt32>(data + kDataColours) || !At<UInt32>(data + kDataNormals)) {
		return false;
	}
	out.binding = {chip, At<UInt32>(chip + kChipBuffer), owner, skin, partition, At<UInt32>(record + 0x30),
	               At<UInt32>(record + kRecordDeclaration), At<UInt32>(data + 0x28), At<UInt32>(data + 0x34),
	               At<UInt32>(partition + 8), At<UInt32>(partition + 12), At<UInt32>(partition + 16), At<UInt32>(partition + 20),
	               At<UInt32>(data + kDataColours), vertices, stride, At<UInt16>(partition + 0x24)};
	out.layout.count = count;
	out.layout.stride = stride;
	out.layout.software = At<UInt8>(decl + kSoftware);
	std::memcpy(out.layout.entries, reinterpret_cast<const void*>(static_cast<std::uintptr_t>(entries)), count * kEntrySize);
	return true;
}

// The original SetVertexDeclaration owns the reference transfer. Its
// thiscall and FVF reset agree in 0x007780D0 and NiGeometryBufferData.cpp.
void BindDeclaration(UInt32 record, UInt32 device) {
	constexpr UInt32 kSetDeclaration = 0x007780D0;
	using SetFn = void(__fastcall*)(void*, void*, UInt32);
	reinterpret_cast<SetFn>(kSetDeclaration)(reinterpret_cast<void*>(static_cast<std::uintptr_t>(record)), nullptr, device);
}

struct Kept {
	vp::Source source;
	vp::Handle declaration = 0;  // layout of the last successful pack in this record's buffers
	vp::Binding head{};  // populated only after packing the exact head layout
	vp::Credit credit;   // whether the record has, or gets, buffers of its own
	bool ringHead = false;  // in the ring: the last pack had the exact head layout
	std::vector<unsigned char> streams[kMaxStreams];  // the shadow's: each stream's bytes of the last pack
};

SRWLOCK g_lock = SRWLOCK_INIT;
vp::BufferOwners g_owners;
std::unordered_map<UInt32, Kept> g_kept;  // by record
constexpr std::size_t kKeptAtMost = 4096;

// The pack running on the render thread (the packer does not nest: the
// unlocks inside it are its streams').
DWORD g_packThread = 0;
UInt32 g_packRecord = 0;
UInt32 g_packDecl = 0;
UInt32 g_packData = 0;
bool g_packVerify = false;      // the shadow: compare this pack's streams with the kept ones
bool g_packKeepStreams = false; // the shadow: keep this pack's streams
bool g_verifyMismatch = false;
bool g_verifiedStream = false;
char g_verifyDetail[200];

constexpr int kVerdicts = static_cast<int>(vp::Verdict::Count);
volatile LONG64 g_counts[kVerdicts] = {};
volatile LONG64 g_skippedBytes = 0;

void VerifyOrKeepStream(UInt32 manager, UInt32 buffer) {
	// Which stream of the record is this buffer (the chips were replaced
	// before the lock, so the record names them already)?
	const UInt32 count = At<UInt32>(g_packRecord + kRecordStreamCount);
	const UInt32 chips = At<UInt32>(g_packRecord + kRecordChips);
	UInt32 stream = kMaxStreams;
	for (UInt32 i = 0; i < count && i < kMaxStreams && chips != 0; ++i) {
		const UInt32 chip = At<UInt32>(chips + 4 * i);
		if (chip != 0 && At<UInt32>(chip + kChipBuffer) == buffer) {
			stream = i;
			break;
		}
	}
	if (stream == kMaxStreams) {
		return;  // the index buffer or another manager's
	}
	const unsigned char* staging = At<const unsigned char*>(manager + kManagerStaging);
	const UInt32 bytes = At<UInt32>(manager + kManagerBytes);
	if (staging == nullptr || bytes == 0) {
		return;
	}
	Kept& kept = g_kept[g_packRecord];
	if (g_packVerify && !g_verifyMismatch) {
		g_verifiedStream = true;
		std::uint32_t stride = 0;
		std::uint32_t gap = 0xFFFFFFFFu;
		if (g_packDecl != 0) {
			const UInt32 streamRecord = At<UInt32>(g_packDecl + kDeclStreams) + stream * 16;
			stride = At<UInt32>(streamRecord + 0x0C);
			if (At<UInt32>(g_packData + kDataColours) == 0) {
				const UInt32 entries = At<UInt32>(streamRecord + 0x08);
				const UInt32 entryCount = At<UInt32>(g_packDecl + kDeclEntryCount);
				for (UInt32 e = 0; e < entryCount && entries != 0; ++e) {
					if (At<UInt32>(entries + e * kEntrySize + 0x08) == kSelectorColour) {
						gap = At<UInt32>(entries + e * kEntrySize + 0x04);
						break;
					}
				}
			}
		}
		const std::vector<unsigned char>& last = kept.streams[stream];
		if (last.size() != bytes) {
			g_verifyMismatch = true;
			std::snprintf(g_verifyDetail, sizeof(g_verifyDetail), " stream %u: %u bytes now, %u kept", stream, bytes, static_cast<unsigned>(last.size()));
		} else if (!vp::SameOutsideGap(last.data(), staging, bytes, stride, gap, kColourBytes)) {
			g_verifyMismatch = true;
			std::snprintf(g_verifyDetail, sizeof(g_verifyDetail), " stream %u: %u bytes, stride %u, unwritten entry at %d - bytes outside it differ from the kept pack",
			              stream, bytes, stride, static_cast<int>(gap));
		}
	}
	if (g_packKeepStreams) {
		kept.streams[stream].assign(staging, staging + bytes);
	}
}

UInt32 __fastcall UnlockReplacement(void* self, void* /*edx*/, UInt32 buffer) {
	if (g_listener != nullptr) {
		g_listener(reinterpret_cast<UInt32>(self), buffer);
	}
	AcquireSRWLockExclusive(&g_lock);
	const bool inPack = g_packRecord != 0 && GetCurrentThreadId() == g_packThread;
	g_owners.Wrote(buffer, inPack ? g_packRecord : 0);
	if (inPack && (g_packVerify || g_packKeepStreams)) {
		VerifyOrKeepStream(reinterpret_cast<UInt32>(self), buffer);
	}
	ReleaseSRWLockExclusive(&g_lock);
	return g_unlock(self, nullptr, buffer);
}

bool OwnsAllStreams(UInt32 record, const vp::Handle* buffers, UInt32 streamCount) {
	for (UInt32 i = 0; i < streamCount; ++i) {
		if (!g_owners.OwnedBy(buffers[i], record)) {
			return false;
		}
	}
	return true;
}

void ReportComparison(bool mismatch, UInt32 record, UInt32 data, UInt32 vertices, UInt32 decl) {
	if (mismatch) {
		char inputs[96];
		std::snprintf(inputs, sizeof(inputs), "record=%08X data=%08X vertices=%u decl=%08X", record, data, vertices, decl);
		RecordCall(Shadowed::VolatilePack, true, g_verifyDetail, inputs);
	} else {
		RecordCall(Shadowed::VolatilePack, false, "", "");
	}
}

// Under the pack lock. A descriptor match saves the copy, but the
// renderer must still see the incoming device declaration on the record.
UInt32 EquivalentDevice(const Draw& draw, const vp::Inputs& in, Kept& kept) {
	Stream live;
	if (!kept.head.buffer || !ReadStream(draw, live) || !kept.head.Matches(live.binding) ||
	    !vp::EquivalentPack(in, live.layout)) {
		return 0;
	}
	const auto device = At<UInt32>(draw.decl + kDeviceDeclaration);
	if (g_mode == Mode::Route) {
		kept.declaration = draw.decl;
		kept.head.device = device;
	}
	InterlockedIncrement64(&g_equivalent);
	return device;
}

void FinishStream(const Draw& draw, Kept& kept, UInt32 expectedDevice) {
	Stream live;
	const bool valid = kept.declaration && ReadStream(draw, live) && vp::kHead.Matches(live.layout) &&
	                   live.binding.device == At<UInt32>(draw.decl + kDeviceDeclaration);
	if (expectedDevice && !g_verifyMismatch) {
		kept.head.device = expectedDevice;
		if (!valid || !g_verifiedStream || !kept.head.Matches(live.binding)) {
			g_verifyMismatch = true;
			std::snprintf(g_verifyDetail, sizeof(g_verifyDetail), " missing stream or different binding after full pack");
		}
	}
	kept.head = valid ? live.binding : vp::Binding{};
}

UInt32 SkipPack(void* self, const Draw& draw, UInt32 force, UInt16 word, UInt32 vertices, UInt32 device) {
	const auto [record, data, skin, partition, decl] = draw;
	if (device) {
		BindDeclaration(record, device);
	}
	// The packer's own early-out, static, allocated, not forced (0x00763153-0x0076317C).
	auto* flags = reinterpret_cast<volatile UInt16*>(static_cast<std::uintptr_t>(data + kDataConsistency));
	*flags = vp::AsStatic(word);
	const UInt32 eax = g_packer(self, nullptr, record, data, skin, partition, decl, force);
	*flags = vp::BackToVolatile(*flags);
	InterlockedAdd64(&g_skippedBytes, static_cast<LONG64>(vertices) * 88);
	return eax;
}

// Under the pack lock: this record's entry, the map emptied first when it is full.
Kept& KeptOf(UInt32 record) {
	if (g_kept.size() >= kKeptAtMost) {
		g_kept.clear();
	}
	return g_kept[record];
}

// The incoming declaration alone, without the record: enough to tell that two declarations pack the same bytes.
bool IsHeadDeclaration(UInt32 decl) {
	if (!decl || At<UInt32>(decl) != kDx9Declaration || At<UInt8>(decl + kModified) || At<UInt32>(decl + kDeclarationStreams) != 1 ||
	    At<UInt32>(decl + kDeclEntryCount) != vp::kHead.count) {
		return false;
	}
	const auto stream = At<UInt32>(decl + kDeclStreams);
	const auto entries = stream ? At<UInt32>(stream + 8) : 0;
	return entries && At<UInt32>(stream + 12) == vp::kHead.stride && At<UInt8>(decl + kSoftware) == vp::kHead.software &&
	       std::memcmp(reinterpret_cast<const void*>(static_cast<std::uintptr_t>(entries)), vp::kHead.entries, sizeof(vp::Element) * vp::kHead.count) == 0;
}

// A record in the ring: counts whether this pack would have been skipped, and moves the record to buffers of its own
// once it has earned them (VolatilePackCredit.h). True when the game packs it as it always did. The source is only
// compared under an unchanged layout, so a head whose layout changes at every draw costs no compare.
bool StaysInRing(const Draw& draw, UInt32 force) {
	const auto [record, data, skin, partition, decl] = draw;
	const UInt32 vertices = At<UInt16>(data + kDataVertices);
	const unsigned char* positions = At<const unsigned char*>(data + kDataPositions);
	const unsigned char* normals = At<const unsigned char*>(data + kDataNormals);
	const bool head = g_layouts && IsHeadDeclaration(decl);
	AcquireSRWLockExclusive(&g_lock);
	Kept& kept = KeptOf(record);
	const bool sameLayout = decl != 0 && (decl == kept.declaration || (head && kept.ringHead));
	bool redundant = false;
	if (sameLayout && (force & 0xFFu) == 0 && positions != nullptr && vertices != 0) {
		redundant = vp::SameSource(kept.source, data, vertices, positions, normals);
		if (!redundant) {
			vp::Keep(kept.source, data, vertices, positions, normals);
		}
	}
	kept.declaration = decl;
	kept.ringHead = head;
	kept.credit.Count(redundant);
	const bool earned = kept.credit.Earned();
	ReleaseSRWLockExclusive(&g_lock);
	return !earned || !MoveRecord(record, kUnsharedGroupGlobal, kUnsharedGroupVtable, g_moved);
}

// What the decision needs to know about a record with buffers of its own; the kept source is compared under the lock.
vp::Inputs ReadInputs(const Draw& draw, UInt32 force, vp::Handle (&buffers)[kMaxStreams], UInt32& streamCount) {
	vp::Inputs in;
	in.consistencyWord = At<UInt16>(draw.data + kDataConsistency);
	in.force = (force & 0xFFu) != 0;
	in.declaration = draw.decl;
	in.sourceReadable = At<UInt32>(draw.data + kDataPositions) != 0 && At<UInt16>(draw.data + kDataVertices) != 0;
	streamCount = At<UInt32>(draw.record + kRecordStreamCount);
	const UInt32 chipArray = At<UInt32>(draw.record + kRecordChips);
	vp::Handle chips[kMaxStreams] = {};
	if (streamCount <= kMaxStreams && chipArray != 0) {
		for (UInt32 i = 0; i < streamCount; ++i) {
			chips[i] = At<UInt32>(chipArray + 4 * i);
			buffers[i] = chips[i] != 0 ? At<UInt32>(chips[i] + kChipBuffer) : 0;
		}
		in.allocated = vp::AllStreamsAllocated(streamCount, chips, buffers);
	}
	return in;
}

// A pack that must run, into the record's own buffers.
UInt32 RunPack(void* self, const Draw& draw, UInt32 force, const vp::Inputs& in, vp::Verdict verdict, UInt32 device) {
	const auto [record, data, skin, partition, decl] = draw;
	const UInt32 vertices = At<UInt16>(data + kDataVertices);
	// The pack runs as a mutable one with every dirty bit (VolatilePackLogic.h
	// AsMutableAllDirty): the record keeps its own chips and buffers.
	volatile UInt16* packWord = reinterpret_cast<volatile UInt16*>(static_cast<std::uintptr_t>(data + kDataConsistency));
	*packWord = vp::AsMutableAllDirty();
	const UInt32 eax = g_packer(self, nullptr, record, data, skin, partition, decl, force);
	*packWord = vp::BackToVolatile(*packWord);

	AcquireSRWLockExclusive(&g_lock);
	const bool verified = g_packVerify;
	g_packRecord = 0;
	g_packVerify = false;
	g_packKeepStreams = false;
	const vp::Handle packed = vp::DeclarationAfterPack(in, eax);
	const bool keepSource = packed != 0 && vp::KeepsSource(verdict);
	if (keepSource || packed != in.packedDeclaration || (g_layouts && in.haveKept)) {
		Kept& kept = g_kept[record];
		kept.declaration = packed;
		if (keepSource) {
			vp::Keep(kept.source, data, vertices, At<const unsigned char*>(data + kDataPositions), At<const unsigned char*>(data + kDataNormals));
		}
		if (g_layouts) {
			FinishStream(draw, kept, device);
		}
	}
	const bool mismatch = g_verifyMismatch;
	ReleaseSRWLockExclusive(&g_lock);
	if (verified) {
		ReportComparison(mismatch, record, data, vertices, decl);
	}
	return eax;
}

UInt32 __fastcall PackerReplacement(void* self, void* /*edx*/, UInt32 record, UInt32 data, UInt32 skin, UInt32 partition, UInt32 decl, UInt32 force) {
	if (record == 0 || data == 0 || !vp::IsVolatile(At<UInt16>(data + kDataConsistency))) {
		return g_packer(self, nullptr, record, data, skin, partition, decl, force);
	}
	const Draw draw{record, data, skin, partition, decl};
	if (!OwnedBy(record, kUnsharedGroupVtable) && (!OwnedBy(record, kDynamicGroupVtable) || StaysInRing(draw, force))) {
		InterlockedIncrement64(&g_ringPacks);
		return g_packer(self, nullptr, record, data, skin, partition, decl, force);
	}
	vp::Handle buffers[kMaxStreams] = {};
	UInt32 streamCount = 0;
	vp::Inputs in = ReadInputs(draw, force, buffers, streamCount);
	const UInt32 vertices = At<UInt16>(data + kDataVertices);

	AcquireSRWLockExclusive(&g_lock);
	Kept& kept = KeptOf(record);
	in.haveKept = kept.source.data != 0;
	in.packedDeclaration = in.haveKept ? kept.declaration : 0;
	if (in.haveKept && in.sourceReadable) {
		in.sourceSame = vp::SameSource(kept.source, data, vertices, At<const unsigned char*>(data + kDataPositions), At<const unsigned char*>(data + kDataNormals));
	}
	in.buffersOwned = in.allocated && in.sourceSame && (g_layouts || vp::SameDeclaration(in)) && OwnsAllStreams(record, buffers, streamCount);
	auto verdict = vp::Decide(in);
	UInt32 device = 0;
	if (g_layouts && verdict == vp::Verdict::DeclarationChanged && in.buffersOwned && in.packedDeclaration) {
		device = EquivalentDevice(draw, in, kept);
		if (device) {
			verdict = vp::Verdict::Skip;
		}
	}
	kept.credit.Count(verdict == vp::Verdict::Skip);
	if (kept.credit.Spent() && MoveRecord(record, kDynamicGroupGlobal, kDynamicGroupVtable, g_returned)) {
		kept.declaration = 0;
		kept.head = vp::Binding{};
		kept.ringHead = false;
		ReleaseSRWLockExclusive(&g_lock);
		InterlockedIncrement64(&g_ringPacks);
		return g_packer(self, nullptr, record, data, skin, partition, decl, force);
	}
	InterlockedIncrement64(&g_counts[static_cast<int>(verdict)]);

	if (verdict == vp::Verdict::Skip && g_mode == Mode::Route) {
		ReleaseSRWLockExclusive(&g_lock);
		return SkipPack(self, draw, force, in.consistencyWord, vertices, device);
	}

	// A pack runs: the unlocks inside it are this record's.
	g_packThread = GetCurrentThreadId();
	g_packRecord = record;
	g_packDecl = decl;
	g_packData = data;
	g_packVerify = g_mode == Mode::Shadow && verdict == vp::Verdict::Skip;
	g_packKeepStreams = g_mode == Mode::Shadow;
	g_verifyMismatch = false;
	g_verifiedStream = false;
	ReleaseSRWLockExclusive(&g_lock);
	return RunPack(self, draw, force, in, verdict, device);
}

UInt32 Install(Mode mode, UInt32 setting, LogFn log) {
	static bool s_done = false;
	if (s_done) {
		return 0;
	}
	s_done = true;
	g_log = log;
	const DetourRole role = mode == Mode::Route ? DetourRole::Route : DetourRole::Shadow;
	UInt32 made = 0;
	made += InstallEntryDetour("dynamic buffer unlock 0x00776D80 (volatile pack)", kUnlock, kUnlockBytes, sizeof(kUnlockBytes),
	                           reinterpret_cast<const void*>(&UnlockReplacement), reinterpret_cast<void**>(&g_unlock), log, DetourRole::Shadow) ? 1 : 0;
	if (made == 1) {
		made += InstallEntryDetour("PackSkinnedGeometryBuffer 0x00763130 (volatile pack)", kPacker, kPackerBytes, sizeof(kPackerBytes),
		                           reinterpret_cast<const void*>(&PackerReplacement), reinterpret_cast<void**>(&g_packer), log, role) ? 1 : 0;
	}
	if (made == 2) {
		g_mode = mode;
		g_layouts = setting == 2;
		if (g_layouts) {
			log("%s volatile pack: checking equivalent vertex layouts", mode == Mode::Route ? "Route" : "Shadow");
		} else if (mode == Mode::Route) {
			log("Route volatile pack: unchanged positions, normals and vertex declaration with untouched buffers take the packer's static "
			    "early-out (VolatilePackLogic.h)");
		}
	}
	return made;
}

}  // namespace

bool IsUnsharedRecord(UInt32 record) { return OwnedBy(record, kUnsharedGroupVtable); }

bool MoveToUnsharedBuffers(UInt32 record) {
	return IsUnsharedRecord(record) || (OwnedBy(record, kDynamicGroupVtable) && MoveRecord(record, kUnsharedGroupGlobal, kUnsharedGroupVtable, g_moved));
}

bool MoveToSharedRing(UInt32 record) {
	return OwnedBy(record, kUnsharedGroupVtable) && MoveRecord(record, kDynamicGroupGlobal, kDynamicGroupVtable, g_returned);
}

bool ListenToUnlocks(UnlockListener listener) {
	if (g_unlock == nullptr) {
		return false;
	}
	g_listener = listener;
	return true;
}

UInt32 InstallRouteVolatilePack(const RouteSettings& settings, LogFn log) { return settings.volatilePack ? Install(Mode::Route, settings.volatilePack, log) : 0; }
UInt32 InstallShadowVolatilePack(const ShadowSettings& settings, LogFn log) { return settings.volatilePack ? Install(Mode::Shadow, settings.volatilePack, log) : 0; }

void LogVolatilePackSummary() {
	if (g_mode == Mode::Off || g_log == nullptr) {
		return;
	}
	LONG64 c[kVerdicts];
	for (int i = 0; i < kVerdicts; ++i) {
		c[i] = InterlockedExchange64(&g_counts[i], 0);
	}
	const LONG64 bytes = InterlockedExchange64(&g_skippedBytes, 0);
	const LONG64 moved = InterlockedExchange64(&g_moved, 0);
	const LONG64 returned = InterlockedExchange64(&g_returned, 0);
	const LONG64 ringPacks = InterlockedExchange64(&g_ringPacks, 0);
	if (g_layouts) {
		g_log("%s: volatile pack - %lld equivalent declarations among proposed skips", g_mode == Mode::Route ? "Route" : "Shadow",
		      InterlockedExchange64(&g_equivalent, 0));
	}
	const UInt32 unshared = At<UInt32>(kUnsharedGroupGlobal);
	g_log("%s: volatile pack - %lld records moved to the unshared group (%08X, device %08X), %lld back to the ring, %lld packs left to the game",
	      g_mode == Mode::Route ? "Route" : "Shadow", moved, unshared, unshared != 0 ? At<UInt32>(unshared + kGroupDevice) : 0, returned, ringPacks);
	g_log("%s: volatile pack - %lld %s, packed: %lld forced, %lld unallocated, %lld unreadable, %lld first, %lld source changed, "
	      "%lld declaration changed, %lld buffer written by another; %.1f MB not copied",
	      g_mode == Mode::Route ? "Route" : "Shadow", c[static_cast<int>(vp::Verdict::Skip)], g_mode == Mode::Route ? "skipped" : "would skip (verified)",
	      c[static_cast<int>(vp::Verdict::Forced)], c[static_cast<int>(vp::Verdict::NotAllocated)], c[static_cast<int>(vp::Verdict::NoSource)],
	      c[static_cast<int>(vp::Verdict::FirstPack)], c[static_cast<int>(vp::Verdict::SourceChanged)], c[static_cast<int>(vp::Verdict::DeclarationChanged)],
	      c[static_cast<int>(vp::Verdict::BufferLost)], static_cast<double>(bytes) / (1024.0 * 1024.0));
}

}  // namespace obng::plugin
