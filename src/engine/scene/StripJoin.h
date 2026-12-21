#pragma once
#include "engine/io/NifBatch.h"

namespace obng::engine::stripjoin {
using nif::merge::Indices;
using nif::merge::Points;

// Compare every oriented nondegenerate face in order, independently of
// the bridge builder. No second index buffer is needed for verification.
struct Triangle {
	std::uint16_t a, b, c;
	bool operator==(const Triangle&) const = default;
};
inline bool Next(Points strip, std::size_t& pos, Triangle& face) {
	while (pos + 2 < strip.size()) {
		const auto i = pos++;
		face = {strip[i + i % 2], strip[i + 1 - i % 2], strip[i + 2]};
		if (face.a != face.b && face.b != face.c && face.a != face.c) return true;
	}
	return false;
}

inline bool Equivalent(Points lengths, Points before, Points after) {
	Triangle a{}, b{};
	std::size_t cursor = 0;
	for (auto n : lengths) {
		if (n < 3 || n > before.size()) return false;
		std::size_t i = 0;
		while (Next(before.first(n), i, a))
			if (!Next(after, cursor, b) || a != b) return false;
		before = before.subspan(n);
	}
	return before.empty() && !Next(after, cursor, b);
}

inline Indices Build(Points lengths, Points points, unsigned vertices, unsigned triangles) {
	if (lengths.size() < 2 || !vertices || points.size() > 65535 ||
	    points.size() != triangles + 2 * lengths.size()) return {};
	std::size_t size = 0, used = 0;
	for (auto n : lengths) {
		if (n < 3) return {};
		size += (size ? 2 + size % 2 : 0) + n;
		if (size > 65535) return {};
		used += n;
	}
	if (used != points.size()) return {};
	for (auto i : points) if (i >= vertices) return {};
	Indices joined;
	joined.reserve(size);
	std::size_t at = 0;
	for (auto n : lengths) {
		nif::merge::JoinStrip(joined, points.subspan(at,n), 0);
		at += n;
	}
	if (joined.size() != size || !Equivalent(lengths, points, joined)) return {};
	return joined;
}
}  // namespace obng::engine::stripjoin
