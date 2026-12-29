#pragma once

#include <cstddef>
#include <cstdint>

#include "engine/io/Inflate.h"

// What stands in for the game's call of zlib's inflate where a whole stream is usually at hand.
namespace obng::plugin::archive {

// zlib 1.2.1's z_stream as the game has it; its pointers are the game's, 32 bits wide.
struct Stream {
	std::uint32_t nextIn, availIn, totalIn;
	std::uint32_t nextOut, availOut, totalOut;
	std::uint32_t msg, state, alloc, free, opaque, dataType, adler;
	std::uint32_t reserved;  // zlib never touches it: kMark says the stream was unpacked whole here
};
static_assert(sizeof(Stream) == 0x38 && offsetof(Stream, reserved) == 0x34);
constexpr std::uint32_t kMark = 0x474E424F;
constexpr int kStreamEnd = 1;

enum class Way { Game, Done, Whole };

// The engine advances a 32-bit cursor to one past the last byte. The decoder
// also subtracts pointers inside these ranges, on a signed 32-bit host today.
constexpr bool Buffer(std::uint32_t at, std::uint32_t bytes) {
	return at && bytes && bytes <= INT32_MAX && bytes <= UINT32_MAX - at;
}

constexpr bool Separate(std::uint32_t from, std::uint32_t size, std::uint32_t to, std::uint32_t room) {
	return Buffer(from, size) && Buffer(to, room) && (from + size <= to || to + room <= from);
}

// room: the size of the game's archive buffers, or 0 where they always hold everything. A buffer as
// large as that may hold a part only, and the game's zlib goes on where it stopped.
// The mark is cleared on every fresh stream: the memory may be that of one unpacked here before.
inline Way WayOf(Stream& s, std::uint32_t room) {
	if (s.totalIn || s.totalOut) return s.reserved == kMark ? Way::Done : Way::Game;
	s.reserved = 0;
	if (room && (room <= 4 || s.availIn >= room - 4 || s.availOut >= room)) return Way::Game;
	if (!Separate(s.nextIn, s.availIn, s.nextOut, s.availOut)) return Way::Game;
	return Way::Whole;
}

// The stream as zlib would leave it at its end.
inline void Finish(Stream& s, std::size_t used, std::uint32_t checksum) {
	s.nextIn += static_cast<std::uint32_t>(used);
	s.availIn -= static_cast<std::uint32_t>(used);
	s.totalIn = static_cast<std::uint32_t>(used);
	s.nextOut += s.availOut;
	s.totalOut = s.availOut;
	s.availOut = 0;
	s.adler = checksum;
	s.reserved = kMark;
}

// CompressedArchiveFile as its read 0x0042C6F0 and its constructor 0x0042D6D0 use it (read in both).
struct PackedFile {
	std::uint8_t before[0x0C];
	std::uint32_t inRoom, inHas, inAt, in;  // the packed bytes' buffer: its size, what is in it, where the read stands
	std::uint8_t between[0x148 - 0x1C];
	std::uint32_t at;  // in the archive, from the file's start
	std::uint32_t unused;
	std::uint32_t packedSize, archive, archiveOffset;
	std::uint32_t stream, out, size;  // size: the whole file unpacked
	std::uint32_t outRoom, outAt, outHas;
};
static_assert(offsetof(PackedFile, inRoom) == 0x0C && offsetof(PackedFile, at) == 0x148 && offsetof(PackedFile, packedSize) == 0x150 &&
              offsetof(PackedFile, stream) == 0x15C && offsetof(PackedFile, size) == 0x164 && offsetof(PackedFile, outHas) == 0x170);

enum class Big { No, Direct, Kept };
// More than this is left to the game: the whole file is held twice for a moment.
constexpr std::uint32_t kDirectMost = 32u << 20, kKeptMost = 4u << 20;

// A file the game would unpack in pieces, at its first read: Direct when that read takes all of it, Kept when
// the rest has to wait in the file's own buffer. The constructor has read the size word, so the packed bytes
// in the buffer begin at 4.
inline Big BigOf(const PackedFile& f, const Stream& s, std::uint32_t target, std::uint32_t bytes) {
	if (s.totalIn || s.totalOut || f.at != 4 || f.inAt != 4 || f.outAt || f.outHas || f.inHas < 4 || f.inHas > f.packedSize) return Big::No;
	if (f.packedSize < 10 || !f.size || f.size > kDirectMost || f.packedSize > kDirectMost) return Big::No;
	if (f.inHas > f.inRoom || !Buffer(f.in, f.inHas) || (f.inHas < f.packedSize && !f.archive)) return Big::No;
	if (f.inHas == f.packedSize && f.outRoom == f.size) return Big::No;  // all at hand: the call of inflate does it
	if (target && bytes >= f.size) return Separate(f.in, f.inHas, target, f.size) ? Big::Direct : Big::No;
	return bytes && f.size <= kKeptMost ? Big::Kept : Big::No;
}

}  // namespace obng::plugin::archive
