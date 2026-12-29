#pragma once

// Check a local section of the 32-bit image before redirecting any of its
// code. A mod may replace individual instructions well beyond the entry.
// This is a conservative compatibility check, performed at installation.
#include <cstddef>
#include <cstdint>

namespace obng::engine::diagnostics {
inline bool MatchesBytes(const std::uint8_t* bytes, std::size_t count, std::uint32_t expected) {
	std::uint32_t hash = 2166136261u;
	for (std::size_t i = 0; i != count; ++i) hash = (hash ^ bytes[i]) * 16777619u;
	return hash == expected;
}

inline bool MatchesImage(std::uint32_t start, std::uint32_t end, std::uint32_t expected) {
	const auto* bytes = reinterpret_cast<const std::uint8_t*>(static_cast<std::uintptr_t>(start));
	return end > start && MatchesBytes(bytes, end-start, expected);
}
}  // namespace obng::engine::diagnostics
