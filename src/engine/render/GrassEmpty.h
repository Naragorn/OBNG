#pragma once

#include "GrassPlacementCache.h"

namespace obng::engine::render::grass_empty {

using grass_cache::Word;

enum class Mode { Off, Compare, Skip };

// Recording must still call the original builder for every request.
constexpr Mode Select(Word setting, bool recording, bool originalSampler) {
	if (!originalSampler || (setting != 1 && setting != 2)) return Mode::Off;
	return setting == 1 || recording ? Mode::Compare : Mode::Skip;
}

inline bool AllZero(const grass_cache::Density& weights) {
	constexpr grass_cache::Density zero{};
	return std::memcmp(&weights, &zero, sizeof(zero)) == 0;
}

// With n samples the last coordinate is 3*(n-1)/n. At n=6 this is exactly
// 2.5, rounded to the even index 2. At n=7 the nearest index is already 3.
// Only skip if the game's entire interpolation footprint stays in the 3x3 grid.
inline bool Bounded(Word evaluation, Word minimum, float spacing, std::uint16_t control) {
	if ((control & 0x0c3f) != 0x003f) return false;  // x87 nearest, exceptions masked
	if (evaluation != 1 && evaluation != 2 && evaluation != 4 && evaluation != 8) return false;
	const Word extent = evaluation * 256;
	if (!minimum || minimum > extent || !(spacing >= 1 && spacing <= float(extent))) return false;
	// Either the integer cap or the truncated spacing quotient bounds n.
	// Use a whole-unit bound to keep a margin at the division threshold.
	const Word threshold = extent / 7 + 1;
	return minimum >= threshold || spacing >= float(threshold);
}

}  // namespace obng::engine::render::grass_empty
