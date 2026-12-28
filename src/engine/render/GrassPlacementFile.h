#pragma once

#include <bit>
#include <span>

#include "GrassPlacementCache.h"

namespace obng::engine::render::grass_cache {

// Little-endian, no raw addresses. Only the count live blades in each patch go to disk.
using Byte = std::uint8_t;
using View = std::span<const Byte>;
constexpr Word kMagic = 0x3143474f;  // OGC1
struct Header {
	Word magic, count;
	std::uint64_t profile;
	Word bytes, checksum;
};
constexpr Word kFixed = offsetof(Patch, positions);
static_assert(std::endian::native == std::endian::little);
static_assert(sizeof(Header) == 24 && kFixed == 152);

inline Word Checksum(View bytes) {
	Word hash = 2166136261u;
	for (Byte b : bytes) hash = (hash ^ b) * 16777619u;
	return hash;
}

class Writer {
	std::span<Byte> m_space;
	std::size_t m_end = sizeof(Header);
	Word m_count = 0;

	void Append(const void* data, std::size_t bytes) {
		std::memcpy(m_space.data() + m_end, data, bytes);
		m_end += bytes;
	}

public:
	explicit Writer(std::span<Byte> space) : m_space(space) {}
	bool Add(const Patch& patch) {
		if (!Valid(patch) || m_end + kFixed + 16 * patch.count > m_space.size()) return false;
		Append(&patch, kFixed);
		Append(patch.positions, sizeof(Point) * patch.count);
		Append(patch.shades, sizeof(float) * patch.count);
		++m_count;
		return true;
	}

	View Finish(std::uint64_t profile) {
		if (m_end > m_space.size() || !m_count) return {};
		View used = m_space.first(m_end);
		const Header h{kMagic, m_count, profile, static_cast<Word>(m_end), Checksum(used.subspan(sizeof(Header)))};
		std::memcpy(m_space.data(), &h, sizeof(h));
		return used;
	}
};

inline bool Next(View& bytes, Patch& patch) {
	if (bytes.size() < kFixed) return false;
	std::memcpy(&patch, bytes.data(), kFixed);
	bytes = bytes.subspan(kFixed);
	if (!patch.count || patch.count > kBlades || bytes.size() < 16 * patch.count) return false;
	const auto xyz = sizeof(Point) * patch.count;
	std::memcpy(patch.positions, bytes.data(), xyz);
	std::memcpy(patch.shades, bytes.data() + xyz, sizeof(float) * patch.count);
	bytes = bytes.subspan(16 * patch.count);
	return Valid(patch);
}

// Validate the entire snapshot before exposing even its first record.
template<class Cache>
Word Restore(View bytes, std::uint64_t profile, Cache& cache) {
	Header h;
	if (bytes.size() < sizeof(h)) return 0;
	std::memcpy(&h, bytes.data(), sizeof(h));
	if (h.magic != kMagic || h.bytes != bytes.size() || h.profile != profile || !h.count || h.count > Cache::capacity) return 0;
	bytes = bytes.subspan(sizeof(h));
	if (Checksum(bytes) != h.checksum) return 0;
	Patch patch;
	auto scan = bytes;
	for (Word i = 0; i < h.count; ++i)
		if (!Next(scan, patch)) return 0;
	if (!scan.empty()) return 0;
	Word loaded = 0;
	while (!bytes.empty() && Next(bytes, patch))
		if (cache.Keep(patch)) ++loaded;
	return loaded;
}
}  // namespace obng::engine::render::grass_cache
