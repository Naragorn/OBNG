#pragma once

// A zlib stream (RFC 1950 and 1951) unpacked into memory the caller has made: for the compressed records of a plugin
// ([Route] LodLists). Accepted and refused as the game does it in TESFile::DecompressCurrentForm 0x00450550: the
// stream has to end, with the right check sum, inside the room given; it may end before the room is full.
// Written for many small streams: no memory of its own, small tables. Nothing is read or written past the ends given.

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace obng::plugin::inflate {

inline std::uint32_t Adler32(const std::uint8_t* data, std::size_t size) {
	std::uint32_t a = 1, b = 0;
	while (size > 0) {
		const std::size_t run = size < 5552 ? size : 5552;  // the most bytes before b can pass 32 bits
		for (std::size_t i = 0; i < run; ++i) {
			a += data[i];
			b += a;
		}
		a %= 65521;
		b %= 65521;
		data += run;
		size -= run;
	}
	return (b << 16) | a;
}

namespace detail {

constexpr int kMostBits = 15;
constexpr int kLiterals = 288;
constexpr int kDistances = 30;

struct Bits {
	const std::uint8_t* at;
	const std::uint8_t* end;
	std::uint32_t held = 0;
	int count = 0;
	bool bad = false;  // more bits asked for than there are

	std::uint32_t Take(int bits) {
		while (count < bits) {
			if (at == end) {
				bad = true;
				return 0;
			}
			held |= static_cast<std::uint32_t>(*at++) << count;
			count += 8;
		}
		const std::uint32_t value = held & ((1u << bits) - 1);
		held >>= bits;
		count -= bits;
		return value;
	}
};

struct Out {
	std::uint8_t* data;
	std::size_t room;
	std::size_t made = 0;
};

// A canonical Huffman code: how many codes of each length, and the symbols in code order.
struct Code {
	std::uint16_t count[kMostBits + 1];
	std::uint16_t symbol[kLiterals];

	// False for lengths that say more codes than there can be, or fewer - but for the single code zlib allows.
	bool Make(const std::uint8_t* lengths, int size) {
		std::memset(count, 0, sizeof(count));
		for (int i = 0; i < size; ++i) {
			++count[lengths[i]];
		}
		const int used = size - count[0];
		count[0] = 0;
		int left = 1;
		std::uint16_t next[kMostBits + 1] = {};
		for (int bits = 1; bits <= kMostBits; ++bits) {
			left = left * 2 - count[bits];
			if (left < 0) {
				return false;
			}
			next[bits] = static_cast<std::uint16_t>(next[bits - 1] + count[bits - 1]);
		}
		for (int i = 0; i < size; ++i) {
			if (lengths[i] != 0) {
				symbol[next[lengths[i]]++] = static_cast<std::uint16_t>(i);
			}
		}
		return left == 0 || used == 0 || (used == 1 && count[1] == 1);
	}

	int Read(Bits& bits) const {
		int code = 0, first = 0, index = 0;
		for (int length = 1; length <= kMostBits; ++length) {
			code |= static_cast<int>(bits.Take(1));
			if (bits.bad) {
				return -1;
			}
			const int here = count[length];
			if (code - here < first) {
				return symbol[index + (code - first)];
			}
			index += here;
			first = (first + here) * 2;
			code *= 2;
		}
		return -1;
	}
};

inline bool Stored(Bits& bits, Out& out) {
	bits.held = 0;  // never a whole byte: Take holds at most seven bits over
	bits.count = 0;
	if (bits.end - bits.at < 4) {
		return false;
	}
	const std::size_t size = static_cast<std::size_t>(bits.at[0] | bits.at[1] << 8);
	const std::size_t inverse = static_cast<std::size_t>(bits.at[2] | bits.at[3] << 8);
	bits.at += 4;
	if (size != (inverse ^ 0xFFFF) || static_cast<std::size_t>(bits.end - bits.at) < size || out.room - out.made < size) {
		return false;
	}
	if (size != 0) {
		std::memcpy(out.data + out.made, bits.at, size);
	}
	bits.at += size;
	out.made += size;
	return true;
}

inline bool Packed(Bits& bits, Out& out, const Code& literals, const Code& distances) {
	static constexpr std::uint16_t kLength[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
	                                              31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
	static constexpr std::uint8_t kLengthBits[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
	static constexpr std::uint16_t kDistance[kDistances] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
	                                                        193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
	for (;;) {
		int symbol = literals.Read(bits);
		if (symbol < 0) {
			return false;
		}
		if (symbol < 256) {
			if (out.made == out.room) {
				return false;
			}
			out.data[out.made++] = static_cast<std::uint8_t>(symbol);
			continue;
		}
		if (symbol == 256) {
			return true;
		}
		symbol -= 257;
		if (symbol >= 29) {
			return false;
		}
		const std::size_t length = kLength[symbol] + bits.Take(kLengthBits[symbol]);
		const int code = distances.Read(bits);
		if (code < 0 || code >= kDistances) {
			return false;
		}
		const std::size_t distance = kDistance[code] + bits.Take(code < 4 ? 0 : code / 2 - 1);
		if (bits.bad || distance > out.made || out.room - out.made < length) {
			return false;
		}
		for (std::size_t i = 0; i < length; ++i, ++out.made) {  // byte by byte: a match may overlap itself
			out.data[out.made] = out.data[out.made - distance];
		}
	}
}

inline bool Fixed(Bits& bits, Out& out) {
	struct Pair {
		Code literals, distances;
		Pair() {
			std::uint8_t lengths[kLiterals];
			for (int i = 0; i < kLiterals; ++i) {
				lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
			}
			literals.Make(lengths, kLiterals);
			std::memset(lengths, 5, 32);
			distances.Make(lengths, 32);
		}
	};
	static const Pair s_pair;
	return Packed(bits, out, s_pair.literals, s_pair.distances);
}

inline bool Dynamic(Bits& bits, Out& out) {
	static constexpr std::uint8_t kOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
	const int literalCount = static_cast<int>(bits.Take(5)) + 257;
	const int distanceCount = static_cast<int>(bits.Take(5)) + 1;
	const int lengthCount = static_cast<int>(bits.Take(4)) + 4;
	if (bits.bad || literalCount > 286 || distanceCount > kDistances) {
		return false;
	}
	std::uint8_t lengths[286 + kDistances] = {};
	for (int i = 0; i < lengthCount; ++i) {
		lengths[kOrder[i]] = static_cast<std::uint8_t>(bits.Take(3));
	}
	Code literals, distances;
	if (bits.bad || !literals.Make(lengths, 19)) {
		return false;
	}
	std::memset(lengths, 0, sizeof(lengths));
	for (int i = 0; i < literalCount + distanceCount;) {
		const int symbol = literals.Read(bits);
		if (symbol < 0) {
			return false;
		}
		if (symbol < 16) {
			lengths[i++] = static_cast<std::uint8_t>(symbol);
			continue;
		}
		if (symbol == 16 && i == 0) {
			return false;
		}
		const std::uint8_t again = symbol == 16 ? lengths[i - 1] : 0;
		const int times = symbol == 16 ? 3 + static_cast<int>(bits.Take(2)) : symbol == 17 ? 3 + static_cast<int>(bits.Take(3)) : 11 + static_cast<int>(bits.Take(7));
		if (bits.bad || i + times > literalCount + distanceCount) {
			return false;
		}
		std::memset(lengths + i, again, static_cast<std::size_t>(times));
		i += times;
	}
	return lengths[256] != 0 && literals.Make(lengths, literalCount) && distances.Make(lengths + literalCount, distanceCount) &&
	       Packed(bits, out, literals, distances);
}

}  // namespace detail

// Unpacks `data` into `out`, `made` bytes of its `room`. False for a stream that is broken, cut off or longer than the
// room; the room's content is then of no use.
inline bool Zlib(const std::uint8_t* data, std::size_t size, std::uint8_t* out, std::size_t room, std::size_t& made) {
	made = 0;
	// The header: deflate, a window of up to 32 KB, no preset dictionary, the two bytes a multiple of 31.
	if (size < 6 || (data[0] & 0x0F) != 8 || (data[0] >> 4) > 7 || (data[1] & 0x20) != 0 || (data[0] * 256 + data[1]) % 31 != 0) {
		return false;
	}
	detail::Bits bits{data + 2, data + size};
	detail::Out target{out, room};
	for (bool last = false; !last;) {
		last = bits.Take(1) != 0;
		const std::uint32_t kind = bits.Take(2);
		if (bits.bad || kind == 3) {
			return false;
		}
		if (!(kind == 0 ? detail::Stored(bits, target) : kind == 1 ? detail::Fixed(bits, target) : detail::Dynamic(bits, target))) {
			return false;
		}
	}
	if (bits.end - bits.at < 4) {
		return false;
	}
	const std::uint32_t check = static_cast<std::uint32_t>(bits.at[0]) << 24 | static_cast<std::uint32_t>(bits.at[1]) << 16 |
	                            static_cast<std::uint32_t>(bits.at[2]) << 8 | bits.at[3];
	if (check != Adler32(out, target.made)) {
		return false;
	}
	made = target.made;
	return true;
}

}  // namespace obng::plugin::inflate
