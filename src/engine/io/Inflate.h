#pragma once

#include <emmintrin.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

// A whole zlib stream (RFC 1950 and 1951) unpacked in one go, for the game's packed archive files and
// plugin records. The game does it with zlib 1.2.1, which can stop and go on at any byte; here all the
// input and room for all the output are at hand, so none of that is needed.
//
// Unpack says true only for a stream that ends well, fills the output exactly and has the right
// checksum. For everything else it says false and the caller lets the game's own zlib decide, so what
// is unusual here (a code with gaps, a preset dictionary) need not be told from what is broken.
namespace obng::engine::inflate {

constexpr unsigned kLitBits = 10, kDistBits = 8, kMaxCode = 15;
constexpr unsigned kLitCodes = 288, kDistCodes = 32;
// The most entries a table can need: the root, and for each root entry with longer codes a second
// table. A complete code of n symbols has fewer than n second tables' worth of entries times two to the
// longest length less the root; Build checks the room, so these are sizes and not promises.
constexpr std::size_t kLitRoom = (1u << kLitBits) + 1600, kDistRoom = (1u << kDistBits) + 700;

// An entry: bits 0-4 the bits to take (the code, and what follows it for a length or distance), 8-11
// the code's bits alone, 16-31 the value (a literal, a base, where the second table starts).
constexpr std::uint32_t kLiteral = 1u << 12, kSecond = 1u << 13, kEnd = 1u << 14, kBad = 1u << 15;

struct Tables {
	std::array<std::uint32_t, kLitRoom> lit;
	std::array<std::uint32_t, kDistRoom> dist;
	bool fixed = false;  // the tables hold the fixed code
};

constexpr std::uint32_t Take(std::uint32_t entry) { return entry & 31; }
constexpr std::uint32_t CodeBits(std::uint32_t entry) { return entry >> 8 & 15; }
constexpr std::uint32_t Mask(std::uint32_t bits) { return (1u << bits) - 1; }

// What a symbol means, its code's bits not yet added.
constexpr std::uint32_t LitMeaning(unsigned symbol) {
	constexpr std::uint16_t base[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
	constexpr std::uint8_t extra[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
	if (symbol < 256) return kLiteral | symbol << 16;
	if (symbol == 256) return kEnd;
	return symbol < 286 ? static_cast<std::uint32_t>(base[symbol - 257]) << 16 | extra[symbol - 257] : kBad;
}
constexpr std::uint32_t DistMeaning(unsigned symbol) {
	if (symbol >= 30) return kBad;
	if (symbol < 4) return (symbol + 1) << 16;
	const auto extra = symbol / 2 - 1;
	return (((2 + (symbol & 1)) << extra) + 1) << 16 | extra;
}

constexpr std::uint32_t Reverse(std::uint32_t code, unsigned bits) {
	std::uint32_t back = 0;
	for (; bits; --bits, code >>= 1) back = back << 1 | (code & 1);
	return back;
}

// The table of a code given by its lengths. False for a code with gaps or overlaps, except the one
// distance code of one bit that RFC 1951 allows, whose other half is bad.
template <class Meaning>
bool Build(std::span<const std::uint8_t> lengths, unsigned root, std::span<std::uint32_t> table, Meaning meaning, bool oneAllowed) {
	std::array<std::uint16_t, kMaxCode + 1> count{};
	for (const auto length : lengths) ++count[length];
	count[0] = 0;
	std::uint32_t code = 0, used = 0, codes = 0;
	std::array<std::uint32_t, kMaxCode + 2> next{};
	for (unsigned bits = 1; bits <= kMaxCode; ++bits) {
		next[bits] = code;
		code = (code + count[bits]) << 1;
		used += static_cast<std::uint32_t>(count[bits]) << (kMaxCode - bits);
		codes += count[bits];
	}
	if (used != 1u << kMaxCode) {
		if (!oneAllowed || codes > 1 || (codes == 1 && count[1] != 1)) return false;
		for (std::size_t i = 0; i < std::size_t{1} << root; ++i) table[i] = kBad | 1;
	}
	// In the order of the lengths, so a second table's first code is its shortest and the sizes follow
	// from the codes still to come.
	std::array<std::uint16_t, kLitCodes> order;
	std::array<std::uint16_t, kMaxCode + 2> at{};
	for (unsigned bits = 1; bits <= kMaxCode; ++bits) at[bits + 1] = static_cast<std::uint16_t>(at[bits] + count[bits]);
	for (std::size_t symbol = 0; symbol < lengths.size(); ++symbol)
		if (lengths[symbol]) order[at[lengths[symbol]]++] = static_cast<std::uint16_t>(symbol);

	std::size_t end = std::size_t{1} << root, start = 0;
	std::uint32_t prefix = ~0u;
	unsigned second = 0;
	for (std::uint32_t i = 0; i < codes; ++i) {
		const auto symbol = order[i];
		const unsigned length = lengths[symbol];
		const auto reversed = Reverse(next[length]++, length);
		const auto what = meaning(symbol);
		if (length <= root) {
			const auto entry = (what + length) | (length << 8);
			for (std::size_t slot = reversed; slot < std::size_t{1} << root; slot += std::size_t{1} << length) table[slot] = entry;
			--count[length];
			continue;
		}
		if ((reversed & Mask(root)) != prefix) {
			prefix = reversed & Mask(root);
			second = length - root;
			for (auto room = 1u << second; second + root < kMaxCode;) {
				if (room <= count[second + root]) break;
				room = (room - count[second + root]) << 1;
				++second;
			}
			start = end;
			end += std::size_t{1} << second;
			if (end > table.size()) return false;
			table[prefix] = kSecond | static_cast<std::uint32_t>(start) << 16 | second << 8 | root;
		}
		const auto rest = length - root;
		const auto entry = (what + rest) | (rest << 8);
		for (std::size_t slot = reversed >> root; slot < std::size_t{1} << second; slot += std::size_t{1} << rest) table[start + slot] = entry;
		--count[length];
	}
	return true;
}

inline std::uint32_t Load32(const std::uint8_t* at) {
	std::uint32_t value;
	std::memcpy(&value, at, sizeof(value));
	return value;
}

// The input as bits, the next one lowest. Past the end it gives zeros and counts them.
struct Bits {
	const std::uint8_t* in;
	const std::uint8_t* end;
	std::uint32_t buffer = 0, count = 0, beyond = 0;

	// At least 24 bits. The bits above count are the right ones already, or zero.
	void Fill() {
		if (end - in >= 4) {
			buffer |= Load32(in) << count;
			in += (31 - count) >> 3;
			count |= 24;
			return;
		}
		if (count >= 24) return;
		buffer &= Mask(count);
		for (; count < 24; count += 8) {
			if (in < end) buffer |= static_cast<std::uint32_t>(*in++) << count;
			else ++beyond;
		}
	}
	void Drop(std::uint32_t bits) {
		buffer >>= bits;
		count -= bits;
	}
	std::uint32_t Get(std::uint32_t bits) {
		const auto value = buffer & Mask(bits);
		Drop(bits);
		return value;
	}
	// To the next whole byte, the bytes taken too early given back. False when the input had ended.
	bool Align() {
		Drop(count & 7);
		const auto whole = count >> 3;
		if (beyond > whole) return false;
		in -= whole - beyond;
		buffer = count = beyond = 0;
		return true;
	}
};

inline bool ReadCodes(Bits& bits, Tables& tables) {
	constexpr std::uint8_t order[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
	tables.fixed = false;
	bits.Fill();
	const auto lits = bits.Get(5) + 257, dists = bits.Get(5) + 1, lengths = bits.Get(4) + 4;
	if (lits > 286 || dists > 30) return false;
	std::array<std::uint8_t, 19> first{};
	for (std::uint32_t i = 0; i < lengths; ++i) {
		bits.Fill();
		first[order[i]] = static_cast<std::uint8_t>(bits.Get(3));
	}
	std::array<std::uint32_t, 128> table;
	if (!Build(first, 7, table, [](unsigned symbol) { return symbol << 16; }, false)) return false;
	std::array<std::uint8_t, 286 + 30> all;
	for (std::uint32_t i = 0; i < lits + dists;) {
		bits.Fill();
		const auto entry = table[bits.buffer & 127];
		bits.Drop(Take(entry));
		const auto symbol = entry >> 16;
		if (symbol < 16) {
			all[i++] = static_cast<std::uint8_t>(symbol);
			continue;
		}
		if (symbol == 16 && !i) return false;
		const auto times = symbol == 16 ? 3 + bits.Get(2) : symbol == 17 ? 3 + bits.Get(3) : 11 + bits.Get(7);
		if (times > lits + dists - i) return false;
		std::memset(&all[i], symbol == 16 ? all[i - 1] : 0, times);
		i += times;
	}
	if (!all[256]) return false;
	const std::span codes(all);
	return Build(codes.first(lits), kLitBits, tables.lit, LitMeaning, false) && Build(codes.subspan(lits, dists), kDistBits, tables.dist, DistMeaning, true);
}

inline bool FixedCodes(Tables& tables) {
	if (tables.fixed) return true;
	std::array<std::uint8_t, kLitCodes> lit;
	std::memset(&lit[0], 8, 144);
	std::memset(&lit[144], 9, 112);
	std::memset(&lit[256], 7, 24);
	std::memset(&lit[280], 8, 8);
	std::array<std::uint8_t, kDistCodes> dist;
	dist.fill(5);
	return tables.fixed = Build(lit, kLitBits, tables.lit, LitMeaning, false) && Build(dist, kDistBits, tables.dist, DistMeaning, false);
}

// length bytes from distance back. May write up to 16 bytes past the end.
inline void CopyWide(std::uint8_t* out, std::uint32_t distance, std::uint32_t length) {
	const auto* from = out - distance;
	const auto* const end = out + length;
	if (distance >= 16) {
		do {
			_mm_storeu_si128(reinterpret_cast<__m128i*>(out), _mm_loadu_si128(reinterpret_cast<const __m128i*>(from)));
			out += 16, from += 16;
		} while (out < end);
	} else if (distance >= 8) {
		do {
			_mm_storel_epi64(reinterpret_cast<__m128i*>(out), _mm_loadl_epi64(reinterpret_cast<const __m128i*>(from)));
			out += 8, from += 8;
		} while (out < end);
	} else if (distance == 1) {
		const auto same = _mm_set1_epi8(static_cast<char>(*from));
		do {
			_mm_storeu_si128(reinterpret_cast<__m128i*>(out), same);
			out += 16;
		} while (out < end);
	} else if (distance >= 4) {
		do {
			const auto word = Load32(from);
			std::memcpy(out, &word, 4);
			out += 4, from += 4;
		} while (out < end);
	} else {
		do *out++ = *from++;
		while (out < end);
	}
}

struct Output {
	std::uint8_t* const start;
	std::uint8_t* out;
	std::uint8_t* const end;
};

// The codes of one block while there is room to read and write without looking. True when the block
// ended; false with bits.in and to.out where the careful loop goes on, or with bad set.
inline bool FastCodes(Bits& state, Output& to, const Tables& tables, bool& bad) {
	constexpr std::ptrdiff_t kInRoom = 16, kOutRoom = 258 + 16 + 4;
	if (state.end - state.in < kInRoom || to.end - to.out < kOutRoom) return false;
	const auto* const inStop = state.end - kInRoom;
	auto* const outStop = to.end - kOutRoom;
	const auto* in = state.in;
	auto* out = to.out;
	auto buffer = state.buffer, count = state.count;
	const auto fill = [&] {
		buffer |= Load32(in) << count;
		in += (31 - count) >> 3;
		count |= 24;
	};
	const auto drop = [&](std::uint32_t bits) {
		buffer >>= bits;
		count -= bits;
	};
	const auto leave = [&](bool ended) {
		state.in = in, state.buffer = buffer, state.count = count, to.out = out;
		return ended;
	};
	while (in <= inStop && out <= outStop) {
		fill();
		auto entry = tables.lit[buffer & Mask(kLitBits)];
		if (entry & kLiteral) {
			// 24 bits hold two literals of the root table, and the look at what follows them.
			drop(Take(entry));
			*out++ = static_cast<std::uint8_t>(entry >> 16);
			entry = tables.lit[buffer & Mask(kLitBits)];
			if (entry & kLiteral) {
				drop(Take(entry));
				*out++ = static_cast<std::uint8_t>(entry >> 16);
				continue;
			}
			fill();
		}
		if (entry & kSecond) {
			drop(kLitBits);
			entry = tables.lit[(entry >> 16) + (buffer & Mask(CodeBits(entry)))];
			if (entry & kLiteral) {
				drop(Take(entry));
				*out++ = static_cast<std::uint8_t>(entry >> 16);
				continue;
			}
		}
		if (entry & (kEnd | kBad)) {
			bad = entry & kBad;
			drop(Take(entry));
			return leave(!bad);
		}
		const auto length = (entry >> 16) + ((buffer & Mask(Take(entry))) >> CodeBits(entry));
		drop(Take(entry));
		fill();
		entry = tables.dist[buffer & Mask(kDistBits)];
		if (entry & kSecond) {
			drop(kDistBits);
			entry = tables.dist[(entry >> 16) + (buffer & Mask(CodeBits(entry)))];
		}
		if (Take(entry) > count) fill();
		const auto distance = (entry >> 16) + ((buffer & Mask(Take(entry))) >> CodeBits(entry));
		drop(Take(entry));
		if (entry & kBad || distance > static_cast<std::size_t>(out - to.start)) {
			bad = true;
			return leave(false);
		}
		CopyWide(out, distance, length);
		out += length;
	}
	return leave(false);
}

// The same near either end, every step looked at.
inline bool CarefulCodes(Bits& bits, Output& to, const Tables& tables) {
	for (;;) {
		bits.Fill();
		auto entry = tables.lit[bits.buffer & Mask(kLitBits)];
		if (entry & kSecond) {
			bits.Drop(kLitBits);
			entry = tables.lit[(entry >> 16) + (bits.buffer & Mask(CodeBits(entry)))];
		}
		if (entry & kBad || bits.beyond > 4) return false;
		if (entry & kEnd) {
			bits.Drop(Take(entry));
			return true;
		}
		const auto length = (entry >> 16) + ((bits.buffer & Mask(Take(entry))) >> CodeBits(entry));
		bits.Drop(Take(entry));
		if (entry & kLiteral) {
			if (to.out == to.end) return false;
			*to.out++ = static_cast<std::uint8_t>(entry >> 16);
			continue;
		}
		bits.Fill();
		entry = tables.dist[bits.buffer & Mask(kDistBits)];
		if (entry & kSecond) {
			bits.Drop(kDistBits);
			entry = tables.dist[(entry >> 16) + (bits.buffer & Mask(CodeBits(entry)))];
		}
		if (entry & kBad) return false;
		bits.Fill();
		const auto distance = (entry >> 16) + ((bits.buffer & Mask(Take(entry))) >> CodeBits(entry));
		bits.Drop(Take(entry));
		if (distance > static_cast<std::size_t>(to.out - to.start) || length > static_cast<std::size_t>(to.end - to.out)) return false;
		for (std::uint32_t i = 0; i < length; ++i, ++to.out) *to.out = to.out[-static_cast<std::ptrdiff_t>(distance)];
	}
}

inline bool Stored(Bits& bits, Output& to) {
	if (!bits.Align() || bits.end - bits.in < 4) return false;
	const std::uint32_t both = Load32(bits.in), size = both & 0xFFFF;
	bits.in += 4;
	if (size != (~both >> 16) || size > static_cast<std::size_t>(bits.end - bits.in) || size > static_cast<std::size_t>(to.end - to.out)) return false;
	if (size) std::memcpy(to.out, bits.in, size);
	bits.in += size, to.out += size;
	return true;
}

// Adler-32, sixteen bytes at a step.
inline std::uint32_t Checksum(const std::uint8_t* data, std::size_t size) {
	constexpr std::uint32_t kPrime = 65521;
	std::uint32_t a = 1, b = 0;
	const auto zero = _mm_setzero_si128();
	const auto high = _mm_set_epi16(9, 10, 11, 12, 13, 14, 15, 16), low = _mm_set_epi16(1, 2, 3, 4, 5, 6, 7, 8);
	while (size >= 16) {
		// 5552 bytes is what 32 bits hold before the remainder is due (as zlib's NMAX).
		auto steps = (size < 5552 ? size : 5552) / 16;
		size -= steps * 16;
		b += a * static_cast<std::uint32_t>(steps * 16);
		auto sums = zero, before = zero, weighted = zero;
		for (; steps; --steps, data += 16) {
			const auto bytes = _mm_loadu_si128(reinterpret_cast<const __m128i*>(data));
			before = _mm_add_epi32(before, sums);
			sums = _mm_add_epi32(sums, _mm_sad_epu8(bytes, zero));
			weighted = _mm_add_epi32(weighted, _mm_add_epi32(_mm_madd_epi16(_mm_unpacklo_epi8(bytes, zero), high), _mm_madd_epi16(_mm_unpackhi_epi8(bytes, zero), low)));
		}
		weighted = _mm_add_epi32(weighted, _mm_slli_epi32(before, 4));
		alignas(16) std::uint32_t lanes[4], sum[4];
		_mm_store_si128(reinterpret_cast<__m128i*>(lanes), weighted);
		_mm_store_si128(reinterpret_cast<__m128i*>(sum), sums);
		a = (a + sum[0] + sum[2]) % kPrime;
		b = (b % kPrime + lanes[0] % kPrime + lanes[1] % kPrime + lanes[2] % kPrime + lanes[3] % kPrime) % kPrime;
	}
	for (; size; --size) a += *data++, b += a;
	return b % kPrime << 16 | a % kPrime;
}

// used: the bytes of input the stream took, its checksum included.
inline bool Unpack(std::span<const std::uint8_t> input, std::span<std::uint8_t> output, Tables& tables, std::size_t& used) {
	if (input.size() < 6 || (input[0] & 15) != 8 || input[0] >> 4 > 7 || input[1] & 32 || (input[0] * 256u + input[1]) % 31) return false;
	Bits bits{input.data() + 2, input.data() + input.size()};
	Output to{output.data(), output.data(), output.data() + output.size()};
	for (bool last = false; !last;) {
		bits.Fill();
		last = bits.Get(1);
		const auto kind = bits.Get(2);
		if (kind == 0) {
			if (!Stored(bits, to)) return false;
			continue;
		}
		if (kind == 3 || !(kind == 1 ? FixedCodes(tables) : ReadCodes(bits, tables))) return false;
		bool bad = false;
		if (!FastCodes(bits, to, tables, bad) && (bad || !CarefulCodes(bits, to, tables))) return false;
	}
	if (to.out != to.end || !bits.Align() || bits.end - bits.in < 4) return false;
	const auto sum = static_cast<std::uint32_t>(bits.in[0]) << 24 | bits.in[1] << 16 | bits.in[2] << 8 | bits.in[3];
	used = static_cast<std::size_t>(bits.in + 4 - input.data());
	return sum == Checksum(output.data(), output.size());
}

}  // namespace obng::engine::inflate
