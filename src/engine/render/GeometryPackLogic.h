#pragma once
// Leaving out the pack of a volatile geometry whose sources did not change - the decisions, over plain values.
//
// NiDX9Renderer::PackGeometryBuffer 0x00767B40 packs a geometry marked volatile (consistency 0x8000 in the data's word
// +0x2E) at every draw: every vertex, entry by entry of the shader's declaration, and every index, into the next slice
// of a ring of buffers that all volatile geometry shares (read, 0x00767CE9-0x00767CF7). A face's parts are such
// geometry - eyes, mouth, teeth, tongue, ears, each with a morph controller - and in a fight nine in ten of them are
// packed with the bytes of the draw before (measured 2026-12-28, knowledge/skinned-vertex-streams.md).
//
// The lever, the one of VolatilePackLogic.h for the skinned heads: a geometry that repeats itself gets buffers of its
// own, and a pack that would write what they hold is left out. What a pack reads is listed from the declaration it
// packs by, and kept: a source that is not understood means the engine's own pack.
//
// A pack that still has to run is dearer in buffers of its own than in the ring, so a geometry has to earn them and
// loses them again, by the heads' credit (VolatilePackCredit.h). A part that Reloaded E3 draws in turn with two
// declarations is packed at every change and stays in the ring.
//
// Comparing all of it costs nearly as much as the pack it saves (measured: 11 KB a part; 1.60 -> 1.54 ms a frame early
// in a fight). So a part in its own buffers is asked in short: the same arrays and counts (Header), no mark on anything
// but the positions, and the same positions byte by byte. The positions are always compared, because something writes
// the eyes' without a mark (measured, about one part in a hundred); whoever writes another array marks it (measured,
// not read: the check compares everything and counts what the short question overlooks).
//
// 64-bit clean: handles are std::uint32_t, no pointer size anywhere.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <unordered_map>
#include <vector>

#include "engine/memory/EqualBytesLogic.h"
#include "engine/render/VolatilePackCredit.h"

namespace obng::engine::render::geometry_pack {

using Handle = std::uint32_t;

inline constexpr std::uint16_t kConsistencyMask = 0xF000;
inline constexpr std::uint16_t kVolatile = 0x8000;
inline constexpr std::uint16_t kPositionsMark = 0x0001;
inline constexpr std::uint16_t kMutableAllDirty = 0x0FFF;  // packs everything, and keeps the record's own buffers
inline constexpr std::uint32_t kStreamsAtMost = 4;
inline constexpr std::uint32_t kEntriesAtMost = 16;
inline constexpr std::uint32_t kSpansAtMost = kEntriesAtMost + 2;  // and the two arrays of indices
inline constexpr std::uint32_t kRecordBytes = 0x50;
inline constexpr std::uint32_t kChangesForRest = 8;   // packs with other sources in a row before it is left alone
inline constexpr std::uint32_t kRest = 64;            // for so many packs

inline bool IsVolatile(std::uint16_t word) { return (word & kConsistencyMask) == kVolatile; }
// Whether a pack of a geometry that is not volatile writes anything: it then no longer holds what was kept of it.
inline bool MayWrite(std::uint16_t word, bool force) { return force || (word & ~kConsistencyMask) != 0; }

// ---- What a pack reads ------------------------------------------------------------------------------------------------
struct Span {
	Handle address = 0;
	const unsigned char* bytes = nullptr;
	std::uint32_t size = 0;
};

// An entry of the declaration that gets written: where in each vertex, how many bytes.
struct Written {
	std::uint32_t stream = 0;
	std::uint32_t offset = 0;
	std::uint32_t size = 0;
};

struct Shape {
	Handle data = 0;
	Handle declaration = 0;
	Handle device = 0;  // the declaration's own D3D object
	std::uint32_t streams = 0;
	std::uint32_t activeVertices = 0;
	std::uint32_t vertices = 0;
	std::uint32_t activeTriangles = 0;
	std::uint32_t triangles = 0;
	std::uint32_t strips = 0;
	std::uint32_t arrays = 0;  // which arrays there are, how many texture sets: the record's flags

	bool operator==(const Shape&) const = default;
};

struct Sources {
	Shape shape;
	Span spans[kSpansAtMost];
	std::uint32_t count = 0;
	Written written[kEntriesAtMost];
	std::uint32_t writtenCount = 0;
	bool understood = true;

	void Add(const Span& span) {
		if (count == kSpansAtMost || span.address == 0 || span.size == 0) {
			understood = false;
			return;
		}
		spans[count++] = span;
	}
	void AddEntry(const Span& span, const Written& entry) {
		Add(span);
		if (writtenCount == kEntriesAtMost) {
			understood = false;
			return;
		}
		written[writtenCount++] = entry;
	}
};

// ---- The short question: where everything a pack reads is, and how much -------------------------------------------------
struct Header {
	Handle declaration = 0;  // 0 when it was changed and has no D3D object of its state yet
	Handle device = 0;
	Handle positions = 0;
	Handle normals = 0;
	Handle colours = 0;
	Handle textures = 0;
	Handle extra = 0;
	std::uint32_t vertices = 0;
	std::uint32_t activeVertices = 0;
	std::uint32_t activeTriangles = 0;
	std::uint32_t textureSets = 0;
	std::uint32_t triangles[4] = {};  // the data's four words of counts and index arrays

	bool operator==(const Header&) const = default;
};

inline bool OnlyPositionsMarked(std::uint16_t word) { return (word & ~kConsistencyMask & ~kPositionsMark) == 0; }

// ---- What the packer reads for one entry of a declaration, by its selector (0x0076F590, re/functions/0x0076F590.md) ----
struct Arrays {
	Handle positions = 0;
	Handle normals = 0;  // and behind them, where there are some, the binormals' and tangents' arrays
	Handle colours = 0;
	Handle textures = 0;
	std::uint32_t textureSets = 0;
	std::uint32_t vertices = 0;        // the arrays' length
	std::uint32_t activeVertices = 0;  // what gets packed
};

enum class Source : std::uint8_t {
	Array,    // address and size below
	Nothing,  // the packer writes nothing for this entry
	Extra,    // the additional data's stream `index`
	Unknown,
};

struct EntrySource {
	Source kind = Source::Unknown;
	Handle address = 0;
	std::uint32_t size = 0;
	std::uint32_t index = 0;
};

inline EntrySource SourceOf(std::int32_t selector, const Arrays& a) {
	const auto array = [&a](Handle base, std::uint32_t before, std::uint32_t element) {
		return base == 0 ? EntrySource{Source::Nothing} : EntrySource{Source::Array, base + before, a.activeVertices * element};
	};
	switch (selector) {
	case -1:
	case 1:  // the blend weights and indices of a skin's partition: there is none here
	case 2:
		return {Source::Nothing};
	case 0:
		return array(a.positions, 0, 12);
	case 3:
		return array(a.normals, 0, 12);
	case 4:
		return array(a.colours, 0, 16);
	case 13:
		return array(a.normals, a.vertices * 24, 12);
	case 14:
		return array(a.normals, a.vertices * 12, 12);
	default:
		break;
	}
	if (selector >= 5 && selector <= 12) {
		const std::uint32_t set = static_cast<std::uint32_t>(selector) - 5;
		return set < a.textureSets ? array(a.textures, a.vertices * set * 8, 8) : EntrySource{Source::Nothing};
	}
	if (selector < -1) {
		return {Source::Extra, 0, 0, static_cast<std::uint32_t>(selector) & 0x7FFFFFFFu};
	}
	return {};
}

// ---- The record a pack leaves behind ------------------------------------------------------------------------------------
struct Record {
	unsigned char bytes[kRecordBytes] = {};
	std::uint32_t strides[kStreamsAtMost] = {};
	Handle chips[kStreamsAtMost] = {};
	Handle buffers[kStreamsAtMost] = {};

	bool operator==(const Record&) const = default;
};

inline bool Allocated(const Record& record, std::uint32_t streams) {
	if (streams == 0 || streams > kStreamsAtMost) {
		return false;
	}
	for (std::uint32_t i = 0; i < streams; ++i) {
		if (record.chips[i] == 0 || record.buffers[i] == 0) {
			return false;
		}
	}
	return true;
}

// ---- What is kept of a geometry's last pack ------------------------------------------------------------------------------
class Kept {
public:
	bool Valid() const { return valid_; }
	std::size_t Bytes() const { return bytes_.capacity(); }

	bool Same(const Sources& now) const {
		if (!valid_ || !now.understood || !(shape_ == now.shape) || count_ != now.count) {
			return false;
		}
		for (std::uint32_t i = 0; i < count_; ++i) {
			if (addresses_[i] != now.spans[i].address || sizes_[i] != now.spans[i].size) {
				return false;
			}
		}
		const unsigned char* at = bytes_.data();
		for (std::uint32_t i = 0; i < count_; ++i) {
			if (!memory::EqualBytes(at, now.spans[i].bytes, sizes_[i])) {
				return false;
			}
			at += sizes_[i];
		}
		return true;
	}

	// The short question (Header above). `positions`: the bytes at now.positions.
	bool SameInShort(const Header& now, std::uint16_t word, const unsigned char* positions) const {
		return valid_ && positionsSize_ != 0 && OnlyPositionsMarked(word) && header_ == now && header_.declaration != 0 &&
		       memory::EqualBytes(bytes_.data() + positionsAt_, positions, positionsSize_);
	}
	std::uint32_t Streams() const { return shape_.streams; }

	void Keep(const Sources& now, const Header& header) {
		shape_ = now.shape;
		header_ = header;
		positionsSize_ = 0;
		count_ = now.count;
		std::size_t size = 0;
		for (std::uint32_t i = 0; i < count_; ++i) {
			addresses_[i] = now.spans[i].address;
			sizes_[i] = now.spans[i].size;
			if (addresses_[i] == header.positions && positionsSize_ == 0) {
				positionsAt_ = size;
				positionsSize_ = sizes_[i];
			}
			size += sizes_[i];
		}
		bytes_.resize(size);
		unsigned char* at = bytes_.data();
		for (std::uint32_t i = 0; i < count_; ++i) {
			std::memcpy(at, now.spans[i].bytes, sizes_[i]);
			at += sizes_[i];
		}
		valid_ = true;
	}

	void Drop() { valid_ = false; }

	Record record;            // as the last pack left it
	volatile_pack::Credit credit;  // whether the geometry has, or gets, buffers of its own
	std::uint32_t changed = 0;
	std::uint32_t rest = 0;   // packs still left alone
	std::uint32_t used = 0;   // the store's count at its last pack

private:
	Shape shape_;
	Header header_;
	std::size_t positionsAt_ = 0;
	std::size_t positionsSize_ = 0;
	Handle addresses_[kSpansAtMost] = {};
	std::uint32_t sizes_[kSpansAtMost] = {};
	std::uint32_t count_ = 0;
	std::vector<unsigned char> bytes_;
	bool valid_ = false;
};

// ---- The geometries kept, within a limit --------------------------------------------------------------------------------
inline constexpr std::size_t kGeometriesAtMost = 2048;
inline constexpr std::size_t kBytesAtMost = 16u * 1024 * 1024;
inline constexpr std::uint32_t kUnusedFor = 8192;  // packs, dozens of frames in a fight: what was not drawn since goes first

class Store {
public:
	Kept& Of(Handle record) {
		++packs_;
		if (kept_.size() >= kGeometriesAtMost || bytes_ >= kBytesAtMost) {
			MakeRoom();
		}
		Kept& kept = kept_[record];
		kept.used = packs_;
		return kept;
	}
	void Keep(Kept& kept, const Sources& sources, const Header& header, const Record& record) {
		const std::size_t before = kept.Bytes();
		kept.Keep(sources, header);
		kept.record = record;
		bytes_ += kept.Bytes() - before;
	}
	void Drop(Handle record) {
		const auto found = kept_.find(record);
		if (found != kept_.end()) {
			found->second.Drop();
		}
	}
	std::size_t Size() const { return kept_.size(); }
	std::size_t Bytes() const { return bytes_; }

private:
	void MakeRoom() {
		for (auto it = kept_.begin(); it != kept_.end();) {
			if (packs_ - it->second.used > kUnusedFor) {
				bytes_ -= it->second.Bytes();
				it = kept_.erase(it);
			} else {
				++it;
			}
		}
		// Hardly anything was old: start over, rather than look for old ones at every pack.
		if (kept_.size() > kGeometriesAtMost / 4 * 3 || bytes_ > kBytesAtMost / 4 * 3) {
			kept_.clear();
			bytes_ = 0;
		}
	}

	std::unordered_map<Handle, Kept> kept_;  // by record
	std::size_t bytes_ = 0;
	std::uint32_t packs_ = 0;
};

// ---- The decision ---------------------------------------------------------------------------------------------------------
enum class Verdict : std::uint8_t {
	Resting,        // its sources changed at every pack: not compared for a while
	NotUnderstood,  // the engine's pack, nothing kept
	First,          // pack and keep
	Changed,        // pack and keep
	Repeats,        // the same sources, still in the shared ring: pack
	MoveToOwn,      // the same sources often enough: buffers of its own from this pack on
	RecordChanged,  // the same sources, but the record is not as the last pack left it: pack
	Skip,           // its own buffers hold this pack
	Count,
};

// One more pack with the same sources of a geometry in the ring. The short question is enough to call for it: the
// engine packs in either case. Only with every vertex in use (`whole`) can it move: the unshared buffers are made for
// all of them.
inline Verdict RepeatInRing(Kept& kept, bool whole) {
	kept.changed = 0;
	kept.credit.Count(true);
	if (!whole || !kept.credit.Earned()) {
		return Verdict::Repeats;
	}
	kept.credit.Count(false);  // the pack that fills the new buffers
	return Verdict::MoveToOwn;
}

// `own`: the geometry's buffers are its own. `record`: as it is now.
inline Verdict Decide(Kept& kept, const Sources& now, bool own, const Record& record) {
	if (kept.Same(now)) {
		if (!own) {
			return RepeatInRing(kept, now.shape.activeVertices == now.shape.vertices);
		}
		kept.changed = 0;
		const bool held = Allocated(record, now.shape.streams) && record == kept.record;
		kept.credit.Count(held);
		return held ? Verdict::Skip : Verdict::RecordChanged;
	}
	kept.credit.Count(false);
	if (!now.understood) {
		kept.Drop();
		return Verdict::NotUnderstood;
	}
	if (!kept.Valid()) {
		return Verdict::First;
	}
	if (++kept.changed >= kChangesForRest) {
		kept.changed = 0;
		kept.rest = kRest;
		kept.Drop();
	}
	return Verdict::Changed;
}

// After a verdict: whether the geometry's own buffers no longer pay. The pack then goes to the ring again.
inline bool BackToRing(const Kept& kept, bool own) { return own && kept.credit.Spent(); }

// Whether the short question is enough to leave the pack out. It then counts as one with the same sources, as in Decide.
inline bool SkipInShort(Kept& kept, bool sameInShort, const Record& record) {
	if (!sameInShort || !Allocated(record, kept.Streams()) || !(record == kept.record)) {
		return false;
	}
	kept.changed = 0;
	kept.credit.Count(true);
	return true;
}

// True while the geometry is left alone; counts one pack down.
inline bool Rests(Kept& kept) {
	if (kept.rest == 0) {
		return false;
	}
	--kept.rest;
	return true;
}

// ---- The check: two packs of one stream, compared where the declaration writes ----------------------------------------------
inline bool SameWhereWritten(const Sources& sources, std::uint32_t stream, const unsigned char* a, const unsigned char* b, std::size_t bytes, std::uint32_t stride) {
	const std::size_t vertices = sources.shape.activeVertices;
	if (stride == 0 || vertices * stride > bytes) {
		return false;
	}
	for (std::uint32_t i = 0; i < sources.writtenCount; ++i) {
		const Written& w = sources.written[i];
		if (w.stream != stream) {
			continue;
		}
		if (w.offset + w.size > stride) {
			return false;
		}
		for (std::size_t v = 0; v < vertices; ++v) {
			if (std::memcmp(a + v * stride + w.offset, b + v * stride + w.offset, w.size) != 0) {
				return false;
			}
		}
	}
	return true;
}

struct Counts {
	std::uint64_t verdicts[static_cast<int>(Verdict::Count)] = {};
	std::uint64_t vertices = 0;    // not packed
	std::uint64_t inShort = 0;     // of the packs left out: by the short question alone
	std::uint64_t skinned = 0;     // volatile with a skin and no partition: the engine's
	std::uint64_t ownPacks = 0;    // of the packs made: into buffers of their own
	std::uint64_t returned = 0;    // geometries that went back to the ring
	std::uint64_t compared = 0;    // the check: streams
	std::uint64_t shortSame = 0;   // the check: packs the short question calls the same
	std::uint64_t shortWrong = 0;  // of them with another array changed
	std::uint64_t mismatches = 0;

	std::uint64_t& Of(Verdict v) { return verdicts[static_cast<int>(v)]; }
	std::uint64_t Of(Verdict v) const { return verdicts[static_cast<int>(v)]; }
};

inline void FormatSummary(const Counts& c, bool check, char* line, std::size_t size) {
	const auto n = [&c](Verdict v) { return static_cast<unsigned long long>(c.Of(v)); };
	const int length = std::snprintf(line, size,
	                                 "Route: geometry pack - %llu packs left out (%llu in short, %llu vertices); packed: %llu changed, %llu first, %llu repeating in the ring, %llu moved to "
	                                 "buffers of their own, %llu with another record, %llu resting, %llu not understood, %llu skinned; %llu packs into buffers of their own, %llu back to the ring",
	                                 n(Verdict::Skip), static_cast<unsigned long long>(c.inShort), static_cast<unsigned long long>(c.vertices), n(Verdict::Changed), n(Verdict::First), n(Verdict::Repeats), n(Verdict::MoveToOwn),
	                                 n(Verdict::RecordChanged), n(Verdict::Resting), n(Verdict::NotUnderstood), static_cast<unsigned long long>(c.skinned),
	                                 static_cast<unsigned long long>(c.ownPacks), static_cast<unsigned long long>(c.returned));
	if (check && length > 0 && static_cast<std::size_t>(length) < size) {
		std::snprintf(line + length, size - static_cast<std::size_t>(length), "; check: %llu streams with the same sources compared, %llu differ; %llu packs the same in short, %llu wrongly",
		              static_cast<unsigned long long>(c.compared), static_cast<unsigned long long>(c.mismatches), static_cast<unsigned long long>(c.shortSame),
		              static_cast<unsigned long long>(c.shortWrong));
	}
}

}  // namespace obng::engine::render::geometry_pack
