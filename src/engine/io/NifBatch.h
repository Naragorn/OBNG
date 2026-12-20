#pragma once
#include "NifAssets.h"

#include <array>
#include <cmath>
#include <limits>

namespace obng::engine::nif::merge {
using Indices = std::vector<std::uint16_t>;
using Points = std::span<const std::uint16_t>;
using Group = std::vector<unsigned>;
using Groups = std::vector<Group>;

// There is a ushort vertex count, a ushort triangle count and, for
// strips, one ushort length. A bridge must also fit in the latter.
inline bool Fits(unsigned v, unsigned more, unsigned n, unsigned add, bool strip) {
	return v <= 65535 && more <= 65535 - v &&
	       std::uint64_t(n) + add + (strip && n ? 2 + n % 2 : 0) <= (strip ? 65535u : 196605u);
}

inline void JoinStrip(Indices& out, Points src, unsigned base) {
	Require(src.size() >= 3, "short-strip");
	if (!out.empty()) {
		const auto last = out.back();
		if (out.size() % 2) out.push_back(last);
		out.push_back(last);
		out.push_back(static_cast<std::uint16_t>(base + src.front()));
	}
	for (auto ix : src) out.push_back(static_cast<std::uint16_t>(base + ix));
}

inline unsigned PointCount(const Geometry& g) {
	if (g.strips.empty()) return static_cast<unsigned>(g.indices.size());
	unsigned n = 0;
	for (unsigned size : g.strips) n += (n ? 2 + n % 2 : 0) + size;
	return n;
}

inline bool OrdinaryParent(const SceneData& s, unsigned parent) {
	for (unsigned depth = 0; depth < 64 && parent != None; ++depth) {
		const auto& b = s.blocks[parent];
		if (b.type != "NiNode" || (b.flags & 1) || !b.props.empty()) return false;
		if (parent == s.root) return true;
		parent = s.parent[parent];
	}
	return false;
}

inline bool Eligible(const SceneData& s, const Block& b) {
	if (!b.mesh || !s.Opaque(b)) return false;
	const auto& d = s.blocks[b.data];
	Require(d.type == (b.type == "NiTriShape" ? "NiTriShapeData" : "NiTriStripsData"), "shape-data");
	if (s.users[b.data] != 1 || d.geo.groups) return false;
	if (b.extras.empty()) return true;
	auto geo = d.geo;
	return s.AddTangents(b, geo);
}

struct Batch {
	unsigned vertices = 0, points = 0;
	Group shapes;
};

inline Groups PlanGroups(const SceneData& s) {
	using Key = std::tuple<Text, unsigned, Text, std::vector<unsigned>, std::uint64_t, std::vector<unsigned>, bool>;
	Groups groups;
	for (unsigned parent = 0; parent < s.blocks.size(); ++parent) {
		const auto& node = s.blocks[parent];
		if (node.children.size() < 2 || !OrdinaryParent(s, parent)) continue;
		std::map<Key, Batch> batches;
		for (auto id : node.children) {
			if (id == None) continue;
			const auto& b = s.blocks[id];
			if (!Eligible(s, b)) continue;
			const auto& g = s.blocks[b.data].geo;
			Text transform(reinterpret_cast<const char*>(b.transform.data()), b.transform.size());
			auto& batch = batches[{b.type, b.flags, transform, b.props, g.flags, g.widths, !b.extras.empty()}];
			const auto n = PointCount(g);
			const bool strip = !g.strips.empty();
			if (!Fits(0, g.count, 0, n, strip)) continue;
			if (!Fits(batch.vertices, g.count, batch.points, n, strip)) {
				if (batch.shapes.size() > 1) groups.push_back(std::move(batch.shapes));
				batch = {};
			}
			batch.points += n + (strip && batch.points ? 2 + batch.points % 2 : 0);
			batch.vertices += g.count;
			batch.shapes.push_back(id);
		}
		for (auto& pair : batches)
			if (pair.second.shapes.size() > 1) groups.push_back(std::move(pair.second.shapes));
	}
	return groups;
}

using Sphere = std::array<float, 4>;
inline Sphere ReadSphere(View bytes) {
	Sphere sphere;
	std::memcpy(sphere.data(), bytes.data(), 16);
	for (float f : sphere) Require(std::isfinite(f), "nonfinite-bound");
	Require(sphere[3] >= 0, "negative-radius");
	return sphere;
}

inline double Distance(const Sphere& a, const Sphere& b) {
	double d2 = 0;
	for (unsigned i = 0; i < 3; ++i) {
		const double x = static_cast<double>(a[i]) - b[i];
		d2 += x * x;
	}
	return std::sqrt(d2);
}

// Expand to cover both the old culling volumes and actual positions.
// Only identical local transforms can have reached this step.
inline Sphere CombinedBounds(const SceneData& s, const Group& group) {
	Sphere lo{}, hi{};
	bool first = true;
	for (auto id : group) {
		auto old = ReadSphere(s.blocks[s.blocks[id].data].geo.bounds);
		for (unsigned i = 0; i < 3; ++i) {
			const auto low = old[i] - old[3], high = old[i] + old[3];
			lo[i] = first ? low : std::min(low, lo[i]);
			hi[i] = first ? high : std::max(high, hi[i]);
		}
		first = false;
	}
	Sphere out{};
	for (unsigned i = 0; i < 3; ++i) out[i] = lo[i] * 0.5f + hi[i] * 0.5f;
	double radius = 0;
	for (auto id : group) {
		const auto& g = s.blocks[s.blocks[id].data].geo;
		auto old = ReadSphere(g.bounds);
		radius = std::max(radius, Distance(out, old) + old[3]);
		for (unsigned j = 0; j < g.count; ++j) {
			Sphere point{};
			std::memcpy(point.data(), g.streams.front().data() + j * 12, 12);
			const double d = Distance(out, point);
			Require(std::isfinite(d), "nonfinite-position");
			radius = std::max(radius, d);
		}
	}
	out[3] = std::nextafter(static_cast<float>(radius), std::numeric_limits<float>::infinity());
	Require(std::isfinite(out[3]), "bound-overflow");
	return out;
}

inline Indices Joined(const SceneData& s, const Group& group) {
	Indices out;
	unsigned base = 0;
	for (auto id : group) {
		const auto& g = s.blocks[s.blocks[id].data].geo;
		if (g.strips.empty()) {
			for (auto ix : g.indices) out.push_back(static_cast<std::uint16_t>(base + ix));
		} else {
			unsigned at = 0;
			for (auto n : g.strips) {
				JoinStrip(out, Points(g.indices).subspan(at, n), base);
				at += n;
			}
		}
		base += g.count;
	}
	return out;
}
}  // namespace obng::engine::nif::merge
