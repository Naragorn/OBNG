// The unpacker against streams written here (stored, the fixed code with every length and distance), streams of
// zlib with codes of their own, and broken ones: whatever comes in, nothing outside the buffers is touched
// (build with -fsanitize=address to see it) and a wrong stream is refused.
#include "engine/io/Inflate.h"

#include <cstdio>
#include <random>
#include <vector>

#include "../plugin/src/ArchiveInflateLogic.h"
#include "InflateStreams.h"

namespace {
using namespace obng::engine::inflate;
using Bytes = std::vector<std::uint8_t>;
int g_failed = 0;

void Check(bool good, const char* what) {
	if (!good) ++g_failed, std::printf("FAIL %s\n", what);
}

struct Writer {
	Bytes out{0x78, 0x9C};
	std::uint32_t buffer = 0, count = 0;

	void Put(std::uint32_t value, unsigned bits) {
		for (unsigned i = 0; i < bits; ++i) {
			buffer |= (value >> i & 1) << count;
			if (++count == 8) out.push_back(static_cast<std::uint8_t>(buffer)), buffer = count = 0;
		}
	}
	void Literal(unsigned symbol) {
		if (symbol < 144) Put(Reverse(0x30 + symbol, 8), 8);
		else if (symbol < 256) Put(Reverse(0x190 + symbol - 144, 9), 9);
		else if (symbol < 280) Put(Reverse(symbol - 256, 7), 7);
		else Put(Reverse(0xC0 + symbol - 280, 8), 8);
	}
	void Match(std::uint32_t length, std::uint32_t distance) {
		unsigned symbol = length == 258 ? 285 : 284;
		while ((LitMeaning(symbol) >> 16) > length) --symbol;
		Literal(symbol);
		Put(length - (LitMeaning(symbol) >> 16), Take(LitMeaning(symbol)));
		symbol = 29;
		while ((DistMeaning(symbol) >> 16) > distance) --symbol;
		Put(Reverse(symbol, 5), 5);
		Put(distance - (DistMeaning(symbol) >> 16), Take(DistMeaning(symbol)));
	}
	void Stored(const Bytes& data, bool last) {
		Put(last, 3);
		while (count) Put(0, 1);
		const auto size = static_cast<std::uint32_t>(data.size());
		Put(size, 16), Put(size ^ 0xFFFF, 16);
		out.insert(out.end(), data.begin(), data.end());
	}
	Bytes End(const Bytes& plain) {
		while (count) Put(0, 1);
		const auto sum = Checksum(plain.data(), plain.size());
		for (int shift = 24; shift >= 0; shift -= 8) out.push_back(static_cast<std::uint8_t>(sum >> shift));
		return out;
	}
};

bool Try(const Bytes& packed, Bytes& out, std::size_t* taken = nullptr) {
	static Tables tables;
	std::size_t used = 0;
	const bool good = Unpack(packed, out, tables, used);
	if (taken) *taken = used;
	return good;
}

std::uint32_t PlainChecksum(const Bytes& data) {
	std::uint32_t a = 1, b = 0;
	for (const auto byte : data) a = (a + byte) % 65521, b = (b + a) % 65521;
	return b << 16 | a;
}

void Checksums() {
	std::mt19937 random(3);
	for (const std::size_t size : {0u, 1u, 15u, 16u, 17u, 5551u, 5552u, 5568u, 70001u}) {
		Bytes data(size, 0xFF);
		Check(Checksum(data.data(), size) == PlainChecksum(data), "checksum of 0xFF");
		for (auto& byte : data) byte = static_cast<std::uint8_t>(random());
		Check(Checksum(data.data(), size) == PlainChecksum(data), "checksum");
	}
}

// Every distance up to 40 and the far ones, every length, near the ends and far from them.
void FixedCode() {
	std::mt19937 random(5);
	for (std::uint32_t round = 0; round < 60; ++round) {
		Writer writer;
		Bytes plain;
		writer.Put(1, 1), writer.Put(1, 2);
		for (std::uint32_t i = 0; i < 300; ++i) {
			if (plain.empty() || random() % 3 == 0) {
				plain.push_back(static_cast<std::uint8_t>(random()));
				writer.Literal(plain.back());
				continue;
			}
			const auto most = static_cast<std::uint32_t>(std::min<std::size_t>(plain.size(), 32768));
			const auto distance = 1 + random() % (random() % 2 ? most : std::min(most, 40u));
			const auto length = 3 + random() % 256;
			writer.Match(length, distance);
			for (std::uint32_t k = 0; k < length; ++k) plain.push_back(plain[plain.size() - distance]);
		}
		writer.Literal(256);
		auto packed = writer.End(plain);
		const auto size = packed.size();
		if (round & 1) packed.insert(packed.end(), 40, 0xA5);
		Bytes out(plain.size());
		std::size_t used = 0;
		Check(Try(packed, out, &used) && out == plain && used == size, "fixed code");
		out.resize(plain.size() - 1);
		Check(!Try(packed, out), "too little room is refused");
		out.resize(plain.size() + 1);
		Check(!Try(packed, out), "too much room is refused");
	}
}

void StoredBlocks() {
	Writer writer;
	Bytes first(500, 7), plain = first;
	writer.Stored(first, false);
	writer.Stored({}, false);
	writer.Put(1, 1), writer.Put(1, 2), writer.Match(100, 500), writer.Literal(256);
	plain.insert(plain.end(), 100, 7);
	const auto packed = writer.End(plain);
	Bytes out(plain.size());
	Check(Try(packed, out) && out == plain, "stored, then a match into it");
	Writer empty;
	empty.Stored({}, true);
	Bytes none;
	Check(Try(empty.End(none), none), "an empty stream");
}

// Every byte broken in turn and every shorter input. Adler-32 is weak: one of these changes gives other bytes
// with the same checksum, and zlib takes that stream too. So what is taken must have the right checksum.
void Broken(const Bytes& packed, std::size_t size, const char* what) {
	Bytes plain(size);
	Check(Try(packed, plain), what);
	std::mt19937 random(11);
	unsigned wrong = 0;
	for (std::size_t i = 0; i < packed.size(); ++i) {
		for (int kind = 0; kind < 4; ++kind) {
			auto changed = packed;
			changed[i] ^= static_cast<std::uint8_t>(kind < 3 ? 1u << random() % 8 : random() | 1);
			Bytes out(size);
			wrong += Try(changed, out) && PlainChecksum(out) != PlainChecksum(plain);
		}
		Bytes out(size);
		Check(!Try(Bytes(packed.begin(), packed.begin() + static_cast<std::ptrdiff_t>(i)), out), "a cut stream is refused");
	}
	Check(!wrong, "nothing with a wrong checksum is taken");
}

void Streams() {
	using namespace obng::plugin::archive;
	constexpr std::uint32_t room = 0x200000;
	Stream s{};
	s.nextIn = 1000, s.nextOut = 5000, s.availIn = 100, s.availOut = 1000, s.reserved = kMark;  // a mark left in the memory by an earlier file
	Check(WayOf(s, room) == Way::Whole && s.reserved == 0, "a fresh stream, the old mark gone");
	s.totalIn = s.totalOut = 50;
	Check(WayOf(s, room) == Way::Game, "one the game is in the middle of stays the game's");
	s = {};
	s.nextIn = 1000, s.nextOut = 5000, s.availIn = 100, s.availOut = 1000;
	Finish(s, 90, 77);
	Check(s.nextIn == 1090 && s.availIn == 10 && s.totalIn == 90 && s.nextOut == 6000 && !s.availOut && s.totalOut == 1000 && s.adler == 77, "the end as zlib leaves it");
	s.availIn = 100, s.availOut = 1000;
	Check(WayOf(s, room) == Way::Done, "read again after its end");
	s = {}, s.nextIn = 1000, s.nextOut = 5000, s.availIn = 100, s.availOut = room;
	Check(WayOf(s, room) == Way::Game && WayOf(s, 0) == Way::Whole, "a full buffer may be a part");
	s.availIn = room - 4, s.availOut = 100;
	Check(WayOf(s, room) == Way::Game, "a full input may be a part");
	s = {};
	Check(WayOf(s, room) == Way::Game, "nothing at hand");
}

void StreamBounds() {
	using namespace obng::plugin::archive;
	constexpr std::uint32_t room = 0x20000;
	Stream s{};
	s.nextIn = 0x2000, s.nextOut = 0x1000, s.availIn = 128, s.availOut = 0x1000;
	Check(WayOf(s, room) == Way::Whole, "output ending where input starts");
	++s.availOut;
	Check(WayOf(s, room) == Way::Game, "output overlaps the input by one byte");
	s.nextOut = s.nextIn + s.availIn;
	Check(WayOf(s, room) == Way::Whole, "input ending where output starts");
	--s.nextOut;
	Check(WayOf(s, 0) == Way::Game, "overlap in a packed record");
	s.nextOut = 0x10000;
	s.availIn = UINT32_MAX;
	Check(WayOf(s, room) == Way::Game, "packed count plus size word would wrap");
	s.availIn = 100;
	s.nextIn = UINT32_MAX - 99;
	Check(WayOf(s, 0) == Way::Game, "record input cursor would wrap");
	s.nextIn = 0;
	Check(WayOf(s, room) == Way::Game, "null packed input");
	s.nextIn = 0x1000, s.nextOut = 0;
	Check(WayOf(s, room) == Way::Game, "null destination");
	s.nextOut = UINT32_MAX - s.availOut + 1;
	Check(WayOf(s, 0) == Way::Game, "expanded cursor would wrap");
	s.nextOut = 0x100, s.availOut = 0x80000000u, s.nextIn = 0xf0000000u;
	Check(WayOf(s, 0) == Way::Game, "distance outside signed x86 pointer range");
	s.availIn = 8, s.availOut = 1;
	Check(WayOf(s, 4) == Way::Game && WayOf(s, 12) == Way::Game && WayOf(s, 13) == Way::Whole, "size word boundaries");
}

void BigBounds() {
	using namespace obng::plugin::archive;
	constexpr std::uint32_t target = 0x400000;
	Stream s{};
	PackedFile f{};
	f.at = f.inAt = 4, f.inHas = 0x20000, f.packedSize = 800000, f.size = 1100000;
	f.in = 0x300000, f.inRoom = f.outRoom = f.inHas - 1, f.archive = 1;
	Check(BigOf(f, s, target, f.size) == Big::No, "more bytes reported than the input buffer holds");
	f.inRoom = f.inHas;
	Check(BigOf(f, s, target, f.size) == Big::Direct, "capacity is enough");
	f.in = 0;
	Check(BigOf(f, s, target, f.size) == Big::No, "missing prefix");
	f.in = UINT32_MAX - f.inHas + 1;
	Check(BigOf(f, s, target, f.size) == Big::No, "prefix cursor wraps");
	f.in = 0x300000;
	Check(BigOf(f, s, UINT32_MAX - f.size + 1, f.size) == Big::No, "destination wraps");
	Check(BigOf(f, s, f.in + f.inHas - 1, f.size) == Big::No, "destination touches the last input byte");
	Check(BigOf(f, s, f.in + f.inHas, f.size) == Big::Direct, "adjacent buffers");
	f.archive = 0;
	Check(BigOf(f, s, target, f.size) == Big::No, "remaining bytes but no backing archive");
	f.packedSize = f.inHas;
	Check(BigOf(f, s, target, f.size) == Big::Direct, "full prefix needs no archive read");
}

void BigFiles() {
	using namespace obng::plugin::archive;
	Stream s{};
	PackedFile f{};
	constexpr std::uint32_t target = 0x400000;
	f.archive = 1, f.in = 0x10000;
	f.at = f.inAt = 4, f.inHas = f.inRoom = f.outRoom = 0x20000, f.packedSize = 900000, f.size = 1400000;
	Check(BigOf(f, s, target, f.size) == Big::Direct, "read whole, straight to its place");
	Check(BigOf(f, s, target, 128) == Big::Kept && BigOf(f, s, 0, f.size) == Big::Kept, "a part, or skipped: kept");
	Check(BigOf(f, s, target, 0) == Big::No, "a read of nothing");
	f.size = kKeptMost + 1;
	Check(BigOf(f, s, target, 128) == Big::No && BigOf(f, s, target, f.size) == Big::Direct, "too large to keep");
	f.size = kDirectMost + 1;
	Check(BigOf(f, s, target, f.size) == Big::No, "too large");
	f.size = 1400000;
	s.totalOut = 1;
	Check(BigOf(f, s, target, f.size) == Big::No, "the game has begun");
	s.totalOut = 0, f.outHas = 5;
	Check(BigOf(f, s, target, f.size) == Big::No, "bytes waiting in the buffer");
	f.outHas = 0, f.inHas = f.packedSize + 1;
	Check(BigOf(f, s, target, f.size) == Big::No, "a buffer that cannot be");
	f.packedSize = f.inHas = 50000, f.size = f.outRoom = 90000;
	Check(BigOf(f, s, target, f.size) == Big::No, "a small file, all at hand");
	f.size = 200000, f.outRoom = 0x20000;
	Check(BigOf(f, s, target, f.size) == Big::Direct, "small packed, large unpacked");
}
}  // namespace

int main() {
	Checksums();
	FixedCode();
	StoredBlocks();
	Broken(Bytes(std::begin(kWords), std::end(kWords)), kWordsSize, "words");
	Broken(Bytes(std::begin(kSkewed), std::end(kSkewed)), kSkewedSize, "skewed");
	Streams();
	BigFiles();
	StreamBounds();
	BigBounds();
	std::puts(g_failed ? "InflateTest: FAIL" : "InflateTest: PASS");
	return g_failed != 0;
}
