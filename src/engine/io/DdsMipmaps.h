#pragma once

// The legacy DDS layout is little-endian. Only tightly packed, single-level
// 2D textures get a new tail. A converter never supplies the original pixels.
#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

namespace obng::engine::dds {

static_assert(std::endian::native == std::endian::little);
using Bytes = std::vector<std::uint8_t>;
using View = std::span<const std::uint8_t>;
constexpr unsigned kHeader = 128;
constexpr unsigned kDxt1 = 0x31545844, kDxt3 = 0x33545844, kDxt5 = 0x35545844;
constexpr unsigned kMaxSource = kHeader + 16 * 1024 * 1024;

struct Layout {
	unsigned levels = 0;
	unsigned tail = 0;
};

inline std::uint32_t Load(View bytes, unsigned offset) {
	std::uint32_t value;
	std::memcpy(&value, bytes.data() + offset, sizeof(value));
	return value;
}

inline void Store(Bytes& bytes, unsigned offset, std::uint32_t value) {
	std::memcpy(bytes.data() + offset, &value, sizeof(value));
}

// The packed formats D3D9 has and texconv cannot write back: R8G8B8, R5G6B5,
// X1R5G5B5, A1R5G5B5 and A4R4G4B4. Their mipmaps come from BoxTail.
inline unsigned PackedSize(View header) {
	struct Format {
		unsigned flags, bits, r, g, b, a;
	};
	constexpr Format formats[] = {{0x40, 24, 0xff0000, 0xff00, 0xff, 0}, {0x40, 16, 0xf800, 0x7e0, 0x1f, 0},
	                              {0x40, 16, 0x7c00, 0x3e0, 0x1f, 0},    {0x41, 16, 0x7c00, 0x3e0, 0x1f, 0x8000},
	                              {0x41, 16, 0xf00, 0xf0, 0xf, 0xf000}};
	if (Load(header, 84) != 0) return 0;
	for (const auto& f : formats)
		if (Load(header, 80) == f.flags && Load(header, 88) == f.bits && Load(header, 92) == f.r &&
		    Load(header, 96) == f.g && Load(header, 100) == f.b && Load(header, 104) == f.a) return f.bits / 8;
	return 0;
}

inline unsigned UnitSize(View header) {
	const unsigned flags = Load(header, 80), code = Load(header, 84);
	if (flags == 4) {
		if (code == kDxt1) return 8;
		if (code == kDxt3 || code == kDxt5) return 16;
	}
	if ((flags == 0x41 || flags == 0x40) && code == 0 && Load(header, 88) == 32 &&
	    Load(header, 96) == 0xff00 && Load(header, 104) == (flags == 0x41 ? 0xff000000U : 0U)) {
		const unsigned r = Load(header, 92), b = Load(header, 100);
		if ((r == 0xff0000 && b == 0xff) || (r == 0xff && b == 0xff0000)) return 4;
	}
	return PackedSize(header);
}

inline bool Header(View h) {
	return h.size() >= kHeader && Load(h, 0) == 0x20534444 && Load(h, 4) == 124 &&
	       (Load(h, 8) & 0x801007U) == 0x1007 && Load(h, 24) <= 1 && Load(h, 76) == 32 &&
	       (Load(h, 108) & 0x1000U) && Load(h, 112) == 0;
}

inline unsigned LevelSize(unsigned unit, unsigned w, unsigned h) {
	return unit <= 4 ? w * h * unit : std::max(1U, w / 4) * std::max(1U, h / 4) * unit;
}

inline Layout Candidate(View header, std::size_t length) {
	if (length > kMaxSource || !Header(header) || Load(header, 28) > 1) return {};
	unsigned w = Load(header, 16), h = Load(header, 12);
	const unsigned unit = UnitSize(header);
	if (!unit || !std::has_single_bit(w) || !std::has_single_bit(h) ||
	    std::min(w, h) < 64 || std::max(w, h) > 8192) return {};
	const unsigned top = LevelSize(unit, w, h);
	const unsigned flags = Load(header, 8), pitch = Load(header, 20);
	// Five legacy DXT3 files set DDSD_LINEARSIZE but leave its field zero.
	// A block layout and the exact file length still determine the level.
	if (length != kHeader + top || ((flags & 0x80000) && pitch != top && (unit <= 4 || pitch)) ||
	    ((flags & 8) && (unit > 4 || pitch != w * unit))) return {};
	Layout layout{1, 0};
	while (w > 1 || h > 1) {
		w = std::max(1U, w / 2);
		h = std::max(1U, h / 2);
		layout.tail += LevelSize(unit, w, h);
		++layout.levels;
	}
	return layout;
}

// Each level is the rounded mean of the level above, channel by channel.
inline Bytes BoxTail(View source) {
	const Layout layout = Candidate(source, source.size());
	const unsigned unit = layout.levels ? PackedSize(source) : 0;
	if (!unit) return {};
	const auto pixel = [unit](const std::uint8_t* at) {
		std::uint32_t value = 0;
		std::memcpy(&value, at, unit);
		return value;
	};
	unsigned masks[4];
	for (unsigned i = 0; i < 4; ++i) masks[i] = Load(source, 92 + 4 * i);
	Bytes tail(layout.tail);
	const std::uint8_t* from = source.data() + kHeader;
	std::uint8_t* to = tail.data();
	for (unsigned w = Load(source, 16), h = Load(source, 12); w > 1 || h > 1;) {
		const unsigned nw = std::max(1U, w / 2), nh = std::max(1U, h / 2), dx = w > 1, dy = h > 1;
		std::uint8_t* const level = to;
		for (unsigned y = 0; y < nh; ++y)
			for (unsigned x = 0; x < nw; ++x, to += unit) {
				const std::uint8_t* a = from + ((y << dy) * w + (x << dx)) * unit;
				const std::uint32_t p[4] = {pixel(a), pixel(a + dx * unit), pixel(a + dy * w * unit),
				                            pixel(a + (dy * w + dx) * unit)};
				std::uint32_t out = 0;
				for (const unsigned mask : masks) {
					if (!mask) continue;
					const unsigned shift = std::countr_zero(mask);
					unsigned sum = 2;
					for (const auto value : p) sum += (value & mask) >> shift;
					out |= (sum / 4) << shift;
				}
				std::memcpy(to, &out, unit);
			}
		from = level;
		w = nw;
		h = nh;
	}
	return tail;
}

inline Bytes ExtractTail(View original, View converted) {
	const Layout layout = Candidate(original, original.size());
	if (!layout.levels || !Header(converted) || converted.size() != original.size() + layout.tail ||
	    Load(converted, 28) != layout.levels || !(Load(converted, 8) & 0x20000) ||
	    (Load(converted, 108) & 0x401008) != 0x401008 ||
	    Load(converted, 12) != Load(original, 12) || Load(converted, 16) != Load(original, 16) ||
	    UnitSize(converted) != UnitSize(original) || Load(converted, 84) != Load(original, 84)) return {};
	if (UnitSize(original) == 4 && std::memcmp(converted.data() + 80, original.data() + 80, 28) != 0) return {};
	return Bytes(converted.end() - layout.tail, converted.end());
}

inline Bytes AppendMipmaps(View original, View tail) {
	const Layout layout = Candidate(original, original.size());
	if (!layout.levels || tail.size() != layout.tail) return {};
	Bytes result(original.size() + tail.size());
	std::memcpy(result.data(), original.data(), original.size());
	std::memcpy(result.data() + original.size(), tail.data(), tail.size());
	Store(result, 8, Load(original, 8) | 0x20000);
	Store(result, 28, layout.levels);
	Store(result, 108, Load(original, 108) | 0x401008);
	return result;
}

template <class Create>
auto Upload(View source, View prepared, Create create) {
	if (!prepared.empty()) {
		const auto result = create(prepared);
		if (result >= 0) return result;
	}
	return create(source);
}

}  // namespace obng::engine::dds
