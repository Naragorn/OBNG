// [Route] GeometryPackSkip: see GeometryPackSkip.h.

#include "GeometryPackSkip.h"

#include <windows.h>

#include <unordered_map>
#include <vector>

#include "FastVolatilePack.h"
#include "engine/render/GeometryPackLogic.h"

namespace obng::plugin {

namespace {

namespace gp = obng::engine::render::geometry_pack;
using gp::Verdict;

// __thiscall (record, data, skin, declaration, bool force), RET 14h, AL = packed (read 0x00767B40-0x00767E93).
constexpr UInt32 kPack = 0x00767B40;
constexpr UInt8 kPackBytes[] = {0x83, 0xEC, 0x28, 0x53, 0x56, 0x57};  // sub esp,28h; push ebx; push esi; push edi (read)
using PackFn = UInt32(__fastcall*)(void* self, void* edx, UInt32 record, UInt32 data, UInt32 skin, UInt32 declaration, UInt32 force);

// NiGeometryData, all read in 0x00767B40, 0x0076F590 and 0x007282F0.
constexpr UInt32 kDataVertices = 0x08;  // u16
constexpr UInt32 kDataPositions = 0x1C;
constexpr UInt32 kDataNormals = 0x20;
constexpr UInt32 kDataColours = 0x24;
constexpr UInt32 kDataTextures = 0x28;
constexpr UInt32 kDataFlags = 0x2C;  // the texture sets in the low six bits
constexpr UInt32 kDataWord = 0x2E;   // u16: the dirty bits and the consistency
constexpr UInt32 kDataExtra = 0x34;
constexpr UInt32 kDataTriangles = 0x40;  // u16
constexpr UInt32 kDataStrips = 0x44;     // u16, strips only
constexpr UInt32 kDataLists = 0x48;      // the triangles' indices; for strips the lengths, the indices behind it
constexpr UInt32 kDataStripLists = 0x4C;
constexpr UInt32 kSlotRtti = 0x04;
constexpr UInt32 kSlotActiveVertices = 0x50;
constexpr UInt32 kSlotActiveTriangles = 0x5C;
constexpr UInt32 kTriShapeRtti = 0x00B3FD2C;
constexpr UInt32 kTriStripsRtti = 0x00B3FD0C;

// The declaration and the record: FastVolatilePack.cpp names where each was read.
constexpr UInt32 kDx9Declaration = 0x00A89C74;
constexpr UInt32 kDeclEntryCount = 0x1C;
constexpr UInt32 kDeclStreamCount = 0x20;
constexpr UInt32 kDeclStreams = 0x24;  // 0x10-byte records: +0x08 entries, +0x0C stride
constexpr UInt32 kDeclModified = 0x28;
constexpr UInt32 kDeclDevice = 0x30;
constexpr UInt32 kEntrySize = 0x1C;  // +0x04 offset, +0x08 selector, +0x0C type
constexpr UInt32 kTypeSizes = 0x00B42708;
constexpr UInt32 kTypes = 0x11;  // 0x11 marks an entry that is not used
constexpr UInt32 kRecordStreamCount = 0x1C;
constexpr UInt32 kRecordStrides = 0x20;
constexpr UInt32 kRecordChips = 0x24;
constexpr UInt32 kChipBuffer = 0x08;
constexpr UInt32 kManagerStaging = 0x40;
constexpr UInt32 kManagerBytes = 0x4C;

constexpr UInt32 kExtraStream = 0x00726320;  // NiAdditionalGeometryData::GetDataStream, RET 1Ch (read)
using ExtraStreamFn = UInt32(__fastcall*)(UInt32 self, void* edx, UInt32 index, UInt32* bytes, UInt32* type, UInt16* count, UInt32* total, UInt32* unit, UInt32* stride);

constexpr std::size_t kPackedAtMost = 2048;  // the check's
constexpr unsigned kMismatchLines = 20;

enum class Mode { kOff, kRoute, kCheck };

LogFn g_log = nullptr;
Mode g_mode = Mode::kOff;
PackFn g_original = nullptr;
SRWLOCK g_lock = SRWLOCK_INIT;  // everything below
gp::Store g_store;
gp::Counts g_counts;

// The check's: the packed streams of each record, and the pack that runs just now (on the thread that holds the lock).
struct Packed {
	std::vector<unsigned char> streams[gp::kStreamsAtMost];
};
std::unordered_map<UInt32, Packed> g_packed;
volatile DWORD g_checkThread = 0;
UInt32 g_checkRecord = 0;
const gp::Sources* g_checkSources = nullptr;
bool g_checkSame = false;
unsigned g_mismatchLines = kMismatchLines;

template <class T>
T& At(UInt32 address) {
	return *reinterpret_cast<T*>(static_cast<std::uintptr_t>(address));
}

gp::Span SpanAt(UInt32 address, UInt32 size) {
	return {address, reinterpret_cast<const unsigned char*>(static_cast<std::uintptr_t>(address)), size};
}

UInt32 Ask(UInt32 object, UInt32 slot) {
	using GetFn = UInt32(__fastcall*)(UInt32 self);
	return reinterpret_cast<GetFn>(static_cast<std::uintptr_t>(At<UInt32>(At<UInt32>(object) + slot)))(object);
}

// The indices and the triangles' counts, as 0x00767BE3-0x00767C91 takes them; false for a data that is neither kind.
bool ReadTriangles(UInt32 data, gp::Sources& out) {
	UInt32 rtti = Ask(data, kSlotRtti);
	while (rtti != 0 && rtti != kTriShapeRtti && rtti != kTriStripsRtti) {
		rtti = At<UInt32>(rtti + 4);
	}
	if (rtti == 0) {
		return false;
	}
	gp::Shape& shape = out.shape;
	shape.activeTriangles = Ask(data, kSlotActiveTriangles) & 0xFFFFu;
	shape.triangles = At<UInt16>(data + kDataTriangles);
	if (rtti == kTriShapeRtti) {
		shape.strips = 1;
		out.Add(SpanAt(At<UInt32>(data + kDataLists), shape.triangles * 6));
		return true;
	}
	shape.strips = At<UInt16>(data + kDataStrips);
	out.Add(SpanAt(At<UInt32>(data + kDataLists), shape.strips * 2));
	out.Add(SpanAt(At<UInt32>(data + kDataStripLists), (shape.triangles + shape.strips * 2) * 2));
	return true;
}

void AddExtra(UInt32 data, UInt32 index, UInt32 vertices, const gp::Written& written, gp::Sources& out) {
	const UInt32 extra = At<UInt32>(data + kDataExtra);
	UInt32 bytes = 0, type = 0, total = 0, unit = 0, stride = 0;
	UInt16 count = 0;
	if (extra == 0 || (reinterpret_cast<ExtraStreamFn>(kExtraStream)(extra, nullptr, index, &bytes, &type, &count, &total, &unit, &stride) & 0xFFu) == 0 || count < vertices ||
	    stride < unit) {
		out.understood = false;
		return;
	}
	out.AddEntry(SpanAt(bytes, stride * (vertices - 1) + unit), written);
}

// Every array the pack would read, by the declaration's entries (0x0076FE20's loop, 0x0076F590).
void ReadEntries(UInt32 data, UInt32 declaration, gp::Sources& out) {
	const gp::Arrays arrays{At<UInt32>(data + kDataPositions),
	                        At<UInt32>(data + kDataNormals),
	                        At<UInt32>(data + kDataColours),
	                        At<UInt32>(data + kDataTextures),
	                        At<UInt8>(data + kDataFlags) & 0x3Fu,
	                        out.shape.vertices,
	                        out.shape.activeVertices};
	const UInt32 entryCount = At<UInt32>(declaration + kDeclEntryCount);
	const UInt32 streams = At<UInt32>(declaration + kDeclStreams);
	if (entryCount > gp::kEntriesAtMost) {
		out.understood = false;
		return;
	}
	for (UInt32 s = 0; s < out.shape.streams; ++s) {
		const UInt32 entries = At<UInt32>(streams + s * 16 + 8);
		for (UInt32 e = 0; e < entryCount && out.understood; ++e) {
			const UInt32 entry = entries + e * kEntrySize;
			const gp::EntrySource source = gp::SourceOf(At<SInt32>(entry + 0x08), arrays);
			if (source.kind == gp::Source::Nothing) {
				continue;
			}
			const UInt32 type = At<UInt32>(entry + 0x0C);
			if (source.kind == gp::Source::Unknown || type >= kTypes) {
				out.understood = false;
				return;
			}
			const gp::Written written{s, At<UInt32>(entry + 0x04), At<UInt32>(kTypeSizes + type * 4)};
			if (source.kind == gp::Source::Extra) {
				AddExtra(data, source.index, out.shape.activeVertices, written, out);
			} else {
				out.AddEntry(SpanAt(source.address, source.size), written);
			}
		}
	}
}

void ReadSources(UInt32 data, UInt32 declaration, gp::Sources& out) {
	out.understood = declaration != 0 && At<UInt32>(declaration) == kDx9Declaration && At<UInt8>(declaration + kDeclModified) == 0 && At<UInt32>(declaration + kDeclDevice) != 0;
	if (!out.understood) {
		return;
	}
	gp::Shape& shape = out.shape;
	shape.data = data;
	shape.declaration = declaration;
	shape.device = At<UInt32>(declaration + kDeclDevice);
	shape.streams = At<UInt32>(declaration + kDeclStreamCount);
	shape.vertices = At<UInt16>(data + kDataVertices);
	shape.activeVertices = Ask(data, kSlotActiveVertices) & 0xFFFFu;
	shape.arrays = (At<UInt8>(data + kDataFlags) & 0x3Fu) | (At<UInt32>(data + kDataColours) != 0 ? 0x40u : 0u) | (At<UInt32>(data + kDataNormals) != 0 ? 0x80u : 0u);
	if (shape.streams == 0 || shape.streams > gp::kStreamsAtMost || shape.activeVertices == 0 || shape.activeVertices > shape.vertices) {
		out.understood = false;
		return;
	}
	ReadEntries(data, declaration, out);  // first: the positions are what changes
	if (out.understood && !ReadTriangles(data, out)) {
		out.understood = false;
	}
}

gp::Header ReadHeader(UInt32 data, UInt32 declaration) {
	gp::Header out;
	out.declaration = At<UInt8>(declaration + kDeclModified) == 0 ? declaration : 0;
	out.device = At<UInt32>(declaration + kDeclDevice);
	out.positions = At<UInt32>(data + kDataPositions);
	out.normals = At<UInt32>(data + kDataNormals);
	out.colours = At<UInt32>(data + kDataColours);
	out.textures = At<UInt32>(data + kDataTextures);
	out.extra = At<UInt32>(data + kDataExtra);
	out.vertices = At<UInt16>(data + kDataVertices);
	out.activeVertices = Ask(data, kSlotActiveVertices) & 0xFFFFu;
	out.activeTriangles = Ask(data, kSlotActiveTriangles) & 0xFFFFu;
	out.textureSets = At<UInt8>(data + kDataFlags) & 0x3Fu;
	out.triangles[0] = At<UInt16>(data + kDataTriangles);
	out.triangles[1] = At<UInt16>(data + kDataStrips);
	out.triangles[2] = At<UInt32>(data + kDataLists);
	out.triangles[3] = At<UInt32>(data + kDataStripLists);
	return out;
}

gp::Record ReadRecord(UInt32 record) {
	gp::Record out;
	std::memcpy(out.bytes, reinterpret_cast<const void*>(static_cast<std::uintptr_t>(record)), gp::kRecordBytes);
	const UInt32 streams = At<UInt32>(record + kRecordStreamCount);
	const UInt32 strides = At<UInt32>(record + kRecordStrides);
	const UInt32 chips = At<UInt32>(record + kRecordChips);
	if (streams > gp::kStreamsAtMost || strides == 0 || chips == 0) {
		return out;
	}
	for (UInt32 i = 0; i < streams; ++i) {
		out.strides[i] = At<UInt32>(strides + 4 * i);
		out.chips[i] = At<UInt32>(chips + 4 * i);
		out.buffers[i] = out.chips[i] != 0 ? At<UInt32>(out.chips[i] + kChipBuffer) : 0;
	}
	return out;
}

void StreamPacked(UInt32 manager, UInt32 buffer) {
	if (g_checkThread != GetCurrentThreadId() || g_checkSources == nullptr) {
		return;
	}
	const gp::Record record = ReadRecord(g_checkRecord);  // the chips were replaced before the lock
	UInt32 stream = 0;
	while (stream < gp::kStreamsAtMost && record.buffers[stream] != buffer) {
		++stream;
	}
	const unsigned char* staging = At<const unsigned char*>(manager + kManagerStaging);
	const UInt32 bytes = At<UInt32>(manager + kManagerBytes);
	if (stream == gp::kStreamsAtMost || staging == nullptr || bytes == 0) {
		return;
	}
	std::vector<unsigned char>& last = g_packed[g_checkRecord].streams[stream];
	if (g_checkSame) {
		++g_counts.compared;
		if (last.empty()) {
			--g_counts.compared;  // cleared since
		} else if (last.size() != bytes || !gp::SameWhereWritten(*g_checkSources, stream, last.data(), staging, bytes, record.strides[stream])) {
			++g_counts.mismatches;
			if (g_mismatchLines != 0) {
				--g_mismatchLines;
				g_log("Route: geometry pack MISMATCH - record %08X data %08X stream %u: %u bytes, %u before, stride %u", g_checkRecord, g_checkSources->shape.data, stream, bytes,
				      static_cast<unsigned>(last.size()), record.strides[stream]);
			}
		}
	}
	last.assign(staging, staging + bytes);
}

UInt32 PackChecked(void* self, UInt32 record, UInt32 data, UInt32 declaration, UInt32 force, const gp::Sources& sources, bool same) {
	if (g_packed.size() >= kPackedAtMost) {
		g_packed.clear();
		same = false;
	}
	g_checkRecord = record;
	g_checkSources = &sources;
	g_checkSame = same;
	g_checkThread = GetCurrentThreadId();
	const UInt32 eax = g_original(self, nullptr, record, data, 0, declaration, force);
	g_checkThread = 0;
	g_checkSources = nullptr;
	return eax;
}

// Packs everything into the record's own buffers: as a mutable geometry with every dirty bit (VolatilePackLogic.h AsMutableAllDirty).
UInt32 PackOwn(void* self, UInt32 record, UInt32 data, UInt32 declaration, UInt32 force) {
	++g_counts.ownPacks;
	auto& word = At<volatile UInt16>(data + kDataWord);
	word = gp::kMutableAllDirty;
	const UInt32 eax = g_original(self, nullptr, record, data, 0, declaration, force);
	word = static_cast<UInt16>((word & ~gp::kConsistencyMask) | gp::kVolatile);
	return eax;
}

// The check: the engine packs, and both questions are put to the test.
UInt32 CheckVolatile(void* self, UInt32 record, UInt32 data, UInt32 declaration, UInt32 force, gp::Kept& kept, bool sameInShort) {
	gp::Sources sources;
	ReadSources(data, declaration, sources);
	const Verdict verdict = gp::Decide(kept, sources, false, gp::Record{});
	const bool same = verdict == Verdict::Repeats || verdict == Verdict::MoveToOwn;
	++g_counts.Of(same ? Verdict::Repeats : verdict);
	g_counts.shortSame += sameInShort ? 1 : 0;
	if (sameInShort && !same) {
		++g_counts.shortWrong;
		if (g_mismatchLines != 0) {
			--g_mismatchLines;
			g_log("Route: geometry pack MISMATCH - record %08X data %08X: the same positions, another array changed without a mark", record, data);
		}
	}
	const UInt32 eax = PackChecked(self, record, data, declaration, force, sources, same);
	if (verdict == Verdict::First || (verdict == Verdict::Changed && kept.Valid())) {
		g_store.Keep(kept, sources, ReadHeader(data, declaration), ReadRecord(record));
	}
	return eax;
}

UInt32 LeaveOut(UInt32 data, const gp::Header& header) {
	++g_counts.Of(Verdict::Skip);
	g_counts.vertices += header.activeVertices;
	At<UInt16>(data + kDataWord) = gp::kVolatile;  // the dirty bits clear, as the pack leaves them (0x00767E79)
	return 1;
}

UInt32 PackVolatile(void* self, UInt32 record, UInt32 data, UInt32 declaration, UInt32 force) {
	gp::Kept& kept = g_store.Of(record);
	const bool own = IsUnsharedRecord(record);
	if (gp::Rests(kept)) {
		++g_counts.Of(Verdict::Resting);
		return own ? PackOwn(self, record, data, declaration, force) : g_original(self, nullptr, record, data, 0, declaration, force);
	}
	const gp::Header header = declaration != 0 ? ReadHeader(data, declaration) : gp::Header{};
	const bool sameInShort = kept.Valid() && declaration != 0 &&
	                         kept.SameInShort(header, At<UInt16>(data + kDataWord), reinterpret_cast<const unsigned char*>(static_cast<std::uintptr_t>(header.positions)));
	if (g_mode == Mode::kCheck) {
		return CheckVolatile(self, record, data, declaration, force, kept, sameInShort);
	}
	const gp::Record now = own ? ReadRecord(record) : gp::Record{};
	if (own && gp::SkipInShort(kept, sameInShort, now)) {
		++g_counts.inShort;
		return LeaveOut(data, header);
	}
	gp::Sources sources;
	Verdict verdict;
	if (sameInShort && !own) {
		verdict = gp::RepeatInRing(kept, header.activeVertices == header.vertices);
	} else {
		ReadSources(data, declaration, sources);
		verdict = gp::Decide(kept, sources, own, now);
	}
	if (verdict == Verdict::Skip) {
		return LeaveOut(data, header);
	}
	if (verdict == Verdict::MoveToOwn && !MoveToUnsharedBuffers(record)) {
		verdict = Verdict::Repeats;
	}
	++g_counts.Of(verdict);
	const bool returned = gp::BackToRing(kept, own) && MoveToSharedRing(record);
	g_counts.returned += returned ? 1 : 0;
	const bool toOwn = (own && !returned) || verdict == Verdict::MoveToOwn;
	const UInt32 eax = toOwn ? PackOwn(self, record, data, declaration, force) : g_original(self, nullptr, record, data, 0, declaration, force);
	if ((eax & 0xFFu) == 0) {
		kept.Drop();
	} else if (verdict == Verdict::MoveToOwn || verdict == Verdict::RecordChanged) {
		kept.record = ReadRecord(record);
	} else if (verdict == Verdict::First || (verdict == Verdict::Changed && kept.Valid())) {
		g_store.Keep(kept, sources, header, ReadRecord(record));
	}
	return eax;
}

UInt32 __fastcall Pack(void* self, void* /*edx*/, UInt32 record, UInt32 data, UInt32 skin, UInt32 declaration, UInt32 force) {
	if (record == 0 || data == 0) {
		return g_original(self, nullptr, record, data, skin, declaration, force);
	}
	const UInt16 word = At<UInt16>(data + kDataWord);
	const bool forced = (force & 0xFFu) != 0;
	if (!gp::IsVolatile(word) || skin != 0 || forced) {
		if (gp::MayWrite(word, forced) || skin != 0) {
			AcquireSRWLockExclusive(&g_lock);
			g_store.Drop(record);
			g_counts.skinned += skin != 0 && gp::IsVolatile(word) ? 1 : 0;
			ReleaseSRWLockExclusive(&g_lock);
		}
		return g_original(self, nullptr, record, data, skin, declaration, force);
	}
	AcquireSRWLockExclusive(&g_lock);
	const UInt32 eax = PackVolatile(self, record, data, declaration, force);
	ReleaseSRWLockExclusive(&g_lock);
	return eax;
}

}  // namespace

void InstallGeometryPackSkip(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	const UINT value = GetPrivateProfileIntA("Route", "GeometryPackSkip", 0, iniPath);
	g_mode = value == 1 ? Mode::kRoute : value == 2 ? Mode::kCheck : Mode::kOff;
	if (g_mode == Mode::kOff) {
		return;
	}
	g_log = log;
	if (g_mode == Mode::kCheck && !ListenToUnlocks(&StreamPacked)) {
		log("Route: geometry pack - the check needs [Route] VolatilePack, whose hook sees the packed bytes: off");
		g_mode = Mode::kOff;
		return;
	}
	if (!InstallEntryDetour("PackGeometryBuffer 0x00767B40 (geometry pack)", kPack, kPackBytes, sizeof(kPackBytes), reinterpret_cast<const void*>(&Pack),
	                        reinterpret_cast<void**>(&g_original), log, g_mode == Mode::kRoute ? DetourRole::Route : DetourRole::Shadow)) {
		g_mode = Mode::kOff;
		return;
	}
	log(g_mode == Mode::kRoute ? "Route: geometry pack 0x00767B40 - a volatile geometry with the sources of its last pack is not packed again"
	                           : "Route: geometry pack 0x00767B40 - the check: the engine packs, two packs with the same sources are compared");
}

void LogGeometryPackSkipSummary() {
	if (g_mode == Mode::kOff) {
		return;
	}
	AcquireSRWLockExclusive(&g_lock);
	const gp::Counts counts = g_counts;
	const std::size_t records = g_store.Size();
	const std::size_t bytes = g_store.Bytes();
	g_counts = gp::Counts{};
	ReleaseSRWLockExclusive(&g_lock);
	char line[800];
	gp::FormatSummary(counts, g_mode == Mode::kCheck, line, sizeof(line));
	g_log("%s", line);
	g_log("Route: geometry pack - %u geometries kept, %.1f MB", static_cast<unsigned>(records), static_cast<double>(bytes) / (1024.0 * 1024.0));
}

}  // namespace obng::plugin
