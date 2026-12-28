#pragma once

#include <cstring>
#include <string_view>

#include "SoundFileCacheLogic.h"

namespace obng::engine::sound::birds {

inline constexpr const char* kFolders[] = {
    R"(data\sound\fx\ambient\regions\birds\forest\)",
    R"(data\sound\fx\ambient\regions\birds\generic\)",
};
constexpr std::size_t kMaxAttempts = 48;
constexpr std::size_t kByteLimit = 8u << 20;

enum class Mode { Off, Compare, Serve };

constexpr Mode ModeOf(unsigned setting, file_cache::Mode cache) {
	if (cache == file_cache::Mode::Off || (setting != 1 && setting != 2)) return Mode::Off;
	return setting == 1 || cache == file_cache::Mode::Check ? Mode::Compare : Mode::Serve;
}

// Only full, canonical keys returned by the game's own folder listing.
// Ignore subfolders, special paths and malformed names in a modified archive.
constexpr bool Candidate(std::string_view key, std::string_view folder) {
	if (!key.starts_with(folder) || key.size() >= file_cache::kPathMax) return false;
	const auto leaf = key.substr(folder.size());
	return leaf.size() > 4 && leaf.front() != '.' && leaf.ends_with(".wav") &&
	       leaf.find_first_of("\\/:*?") == std::string_view::npos && leaf.find('\0') == std::string_view::npos;
}

// A read that stops short must never become the answer to a later open.
inline bool Complete(const file_cache::Bytes& bytes) {
	if (bytes.size() < 44 || bytes.size() > file_cache::kFileMax) return false;
	const auto* b = bytes.data();
	const std::uint32_t size = b[4] | (std::uint32_t(b[5]) << 8) | (std::uint32_t(b[6]) << 16) |
	                           (std::uint32_t(b[7]) << 24);
	return !std::memcmp(b, "RIFF", 4) && !std::memcmp(b + 8, "WAVE", 4) && size == bytes.size() - 8;
}

struct Budget {
	std::size_t attempts{}, files{}, bytes{};

	bool Full() const { return attempts >= kMaxAttempts || bytes >= kByteLimit; }
	bool Fits(std::size_t size) const { return size <= kByteLimit - bytes; }
	void Added(std::size_t size) {
		++files;
		bytes += size;
	}
};

}  // namespace obng::engine::sound::birds
