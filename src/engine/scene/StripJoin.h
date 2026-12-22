#pragma once
#include <algorithm>
#include <cstdint>
#include <span>
#include <vector>

namespace obng::engine::stripjoin {
using Indices = std::vector<std::uint16_t>;
using Points = std::span<const std::uint16_t>;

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

inline bool Repeated(std::uint16_t a, std::uint16_t b, std::uint16_t c) {
	return a == b || b == c || a == c;
}

// Keep the incoming strip at even parity. Reuse an edge or an existing
// degenerate seam before adding any padding. A single triangle can also
// start at odd parity if we swap the first two indices.
inline std::size_t Append(std::uint16_t* out, std::size_t at, Points src) {
	if (at) {
		const auto l = out[at - 2], r = out[at - 1], a = src[0], b = src[1];
		const bool odd = at % 2 != 0;
		if (!odd && l == a && r == b) {
			src = src.subspan(2);
		} else if (odd && r == a && Repeated(l,r,b)) {
			src = src.subspan(1);
		} else if (odd && Repeated(l,r,a)) {
			out[at++] = a;
		} else if (odd && Repeated(r,a,b)) {
			out[at++] = r;
		} else if (odd && src.size() == 3) {
			out[at++] = r;
			out[at++] = b;
			out[at++] = b;
			out[at++] = a;
			out[at++] = src[2];
			return at;
		} else if (odd || !Repeated(l,r,a) || !Repeated(r,a,b)) {
			if (odd) out[at++] = r;
			out[at++] = r;
			out[at++] = a;
		}
	}
	std::copy(src.begin(),src.end(),out + at);
	return at + src.size();
}

// The old even-aligned bridge is an upper bound. Each step costs at
// most round_up(previous_length, 2) + 2 + incoming_length, monotone
// in previous_length. Allocate once and validate before publishing.
template<class Allocate>
std::size_t BuildInto(Points lengths, Points points, unsigned vertices, unsigned triangles, Allocate allocate) {
	if (lengths.size() < 2 || !vertices || points.size() > 65535 ||
	    lengths.size() > points.size()/3 || triangles > 65535 ||
	    points.size() != triangles + 2 * lengths.size()) return 0;
	std::size_t size = 0, used = 0;
	for (auto n : lengths) {
		if (n < 3) return 0;
		size += (size ? 2 + size % 2 : 0) + n;
		if (size > 65535) return 0;
		used += n;
	}
	if (used != points.size()) return 0;
	for (auto i : points) if (i >= vertices) return 0;
	const auto out = allocate(size);
	if (out.size() < size) return 0;
	std::size_t at = 0, written = 0;
	for (auto n : lengths) {
		written = Append(out.data(), written, points.subspan(at,n));
		at += n;
	}
	return Equivalent(lengths,points,out.first(written)) ? written : 0;
}

inline Indices Build(Points lengths, Points points, unsigned vertices, unsigned triangles) {
	Indices joined;
	const auto size = BuildInto(lengths,points,vertices,triangles,[&](std::size_t n) {
		joined.resize(n);
		return std::span(joined);
	});
	joined.resize(size);
	return joined;
}
}  // namespace obng::engine::stripjoin
