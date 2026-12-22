#pragma once

// Uncompressed textures as DXT1 or DXT5: which ones, and whether a converter's result is close enough to the original
// to be used in its place. The converter is somebody else's; everything it wrote is checked here.
#include "DdsMipmaps.h"

#include <array>
#include <cmath>

namespace obng::engine::dds {

using Key = std::array<std::uint64_t, 2>;

constexpr unsigned kLeastSide = 256;
constexpr unsigned kMostPacked = kHeader + 24 * 1024 * 1024;  // 2048 x 2048 in 32 bits with its mipmaps
constexpr double kLeastDecibels = 36.0;

struct Plain {
	unsigned width = 0, height = 0, levels = 0, bytes = 0;  // bytes a pixel, 0: not one of these
	unsigned r = 0, g = 0, b = 0;                           // the channels' places in the pixel
	bool alpha = false;
};

inline unsigned Levels(unsigned w, unsigned h) {
	return static_cast<unsigned>(std::bit_width(std::max(w, h)));
}

inline unsigned ChainSize(unsigned unit, unsigned w, unsigned h, unsigned levels) {
	unsigned size = 0;
	for (; levels; --levels, w = std::max(1U, w / 2), h = std::max(1U, h / 2)) size += LevelSize(unit, w, h);
	return size;
}

// 24 and 32 bits, sides of a power of two, one level or all of them, nothing else in the file.
inline Plain PlainOf(View source) {
	if (source.size() < kHeader || source.size() > kMostPacked || Load(source, 0) != 0x20534444 || Load(source, 4) != 124 ||
	    Load(source, 76) != 32 || Load(source, 112) != 0 || Load(source, 24) > 1 || Load(source, 84) != 0) return {};
	const unsigned flags = Load(source, 80), bits = Load(source, 88);
	const unsigned r = Load(source, 92), g = Load(source, 96), b = Load(source, 100), a = Load(source, 104);
	if ((flags != 0x40 && flags != 0x41) || (bits != 24 && bits != 32) || g != 0xff00) return {};
	if (!(r == 0xff0000 && b == 0xff) && !(bits == 32 && r == 0xff && b == 0xff0000)) return {};
	if (flags == 0x41 && (bits != 32 || a != 0xff000000U)) return {};
	Plain p{Load(source, 16), Load(source, 12), std::max(1U, Load(source, 28)), bits / 8, r == 0xff ? 0U : 2U, 1, r == 0xff ? 2U : 0U, false};
	if (!std::has_single_bit(p.width) || !std::has_single_bit(p.height) || std::min(p.width, p.height) < kLeastSide ||
	    std::max(p.width, p.height) > 4096 || (p.levels != 1 && p.levels != Levels(p.width, p.height)) ||
	    source.size() != kHeader + ChainSize(p.bytes, p.width, p.height, p.levels)) return {};
	if (flags == 0x41)
		for (std::size_t i = kHeader + 3, end = kHeader + std::size_t{4} * p.width * p.height; i < end && !p.alpha; i += 4) p.alpha = source[i] != 255;
	return p;
}

// Tells textures apart, not friend from foe: two sums over the whole file, each step of which can be undone.
inline Key KeyOf(View data) {
	Key k{0x9E3779B97F4A7C15ULL ^ data.size(), 0xC2B2AE3D27D4EB4FULL + data.size()};
	const auto mix = [&](std::uint64_t v) {
		k[0] = std::rotl(k[0] ^ v, 27) * 0x9FB21C651E98DF25ULL;
		k[1] = (std::rotl(k[1], 31) + v) * 0xD6E8FEB86659FD93ULL;
	};
	std::size_t i = 0;
	for (; i + 8 <= data.size(); i += 8) {
		std::uint64_t v;
		std::memcpy(&v, data.data() + i, 8);
		mix(v);
	}
	std::uint64_t rest = 0;
	if (i < data.size()) std::memcpy(&rest, data.data() + i, data.size() - i);
	mix(rest);
	k[0] ^= k[0] >> 32;
	k[1] ^= k[1] >> 29;
	return k;
}

// One 4 x 4 block's colours, r g b a. DXT5's colour half always has four colours.
inline void ReadColours(const std::uint8_t* block, bool four, std::uint8_t (&out)[16][4]) {
	unsigned ends[2], bits;
	ends[0] = block[0] | block[1] << 8, ends[1] = block[2] | block[3] << 8;
	std::memcpy(&bits, block + 4, 4);
	int c[4][4]{};
	for (int i = 0; i < 2; ++i) {
		const int r = ends[i] >> 11, g = ends[i] >> 5 & 63, b = ends[i] & 31;
		c[i][0] = r << 3 | r >> 2, c[i][1] = g << 2 | g >> 4, c[i][2] = b << 3 | b >> 2, c[i][3] = 255;
	}
	const bool thirds = four || ends[0] > ends[1];
	for (int j = 0; j < 3; ++j) {
		c[2][j] = thirds ? (2 * c[0][j] + c[1][j]) / 3 : (c[0][j] + c[1][j]) / 2;
		c[3][j] = thirds ? (c[0][j] + 2 * c[1][j]) / 3 : 0;
	}
	c[2][3] = 255, c[3][3] = thirds ? 255 : 0;
	for (int i = 0; i < 16; ++i, bits >>= 2)
		for (int j = 0; j < 4; ++j) out[i][j] = static_cast<std::uint8_t>(c[bits & 3][j]);
}

inline void ReadAlpha(const std::uint8_t* block, std::uint8_t (&out)[16][4]) {
	int a[8]{block[0], block[1]};
	for (int i = 1; i < 7; ++i)
		a[i + 1] = a[0] > a[1] ? ((7 - i) * a[0] + i * a[1]) / 7 : i < 5 ? ((5 - i) * a[0] + i * a[1]) / 5 : i == 5 ? 0 : 255;
	std::uint64_t bits = 0;
	std::memcpy(&bits, block + 2, 6);
	for (int i = 0; i < 16; ++i, bits >>= 3) out[i][3] = static_cast<std::uint8_t>(a[bits & 7]);
}

// The largest level against the original's: the colours where something is to be seen, and the alpha, each in dB.
struct Loss {
	double colour = 0, alpha = 0;
};

inline Loss LossOf(View source, const Plain& p, View packed) {
	double colour = 0, alpha = 0;
	std::uint64_t seen = 0;
	const unsigned unit = p.alpha ? 16 : 8;
	const auto* block = packed.data() + kHeader;
	for (unsigned y = 0; y < p.height; y += 4)
		for (unsigned x = 0; x < p.width; x += 4, block += unit) {
			std::uint8_t got[16][4];
			ReadColours(block + (p.alpha ? 8 : 0), p.alpha, got);
			if (p.alpha) ReadAlpha(block, got);
			for (unsigned i = 0; i < 16; ++i) {
				const auto* at = source.data() + kHeader + ((y + i / 4) * std::size_t{p.width} + x + i % 4) * p.bytes;
				const int a = p.alpha ? at[3] : 255, da = a - got[i][3];
				alpha += da * da;
				if (!a) continue;
				const int dr = at[p.r] - got[i][0], dg = at[p.g] - got[i][1], db = at[p.b] - got[i][2];
				colour += dr * dr + dg * dg + db * db;
				++seen;
			}
		}
	const auto decibels = [](double sum, double count) { return sum == 0 ? 99.0 : 10 * std::log10(65025.0 * count / sum); };
	return {decibels(colour, 3.0 * static_cast<double>(seen)), decibels(alpha, static_cast<double>(p.width) * p.height)};
}

// The converter's file: the format asked for, the same size, all mipmaps, nothing else.
inline bool Sound(const Plain& p, View packed) {
	const unsigned levels = Levels(p.width, p.height);
	return packed.size() == kHeader + ChainSize(p.alpha ? 16 : 8, p.width, p.height, levels) && Header(packed) &&
	       Load(packed, 80) == 4 && Load(packed, 84) == (p.alpha ? kDxt5 : kDxt1) && Load(packed, 12) == p.height &&
	       Load(packed, 16) == p.width && Load(packed, 28) == levels && (Load(packed, 8) & 0x20000);
}

inline bool Small(const Loss& loss) {
	return loss.colour >= kLeastDecibels && loss.alpha >= kLeastDecibels;
}

inline bool Close(View source, const Plain& p, View packed) {
	if (!p.bytes || !Sound(p, packed)) return false;
	return Small(LossOf(source, p, packed));
}

}  // namespace obng::engine::dds
