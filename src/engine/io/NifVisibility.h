#pragma once
#include "NifAssets.h"

#include <array>
#include <cmath>
#include <limits>

namespace obng::engine::nif::merge {
using Group = std::vector<unsigned>;
using Groups = std::vector<Group>;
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

inline float Outward(double radius) {
	float r = static_cast<float>(radius);
	if (r < radius) r = std::nextafter(r, std::numeric_limits<float>::infinity());
	Require(std::isfinite(r), "bound-overflow");
	return r;
}

// The enclosing center lies on the line between the two centers. Recheck
// distances from the stored float center, including at large coordinates.
inline Sphere Enclose(const Sphere& a, const Sphere& b) {
	const double d = Distance(a, b);
	if (d + b[3] <= a[3]) return a;
	if (d + a[3] <= b[3]) return b;
	const double t = (d + b[3] - a[3]) / (2 * d);
	Sphere out{};
	for (unsigned i = 0; i < 3; ++i)
		out[i] = static_cast<float>(a[i] + t * (static_cast<double>(b[i]) - a[i]));
	out[3] = Outward(std::max(Distance(out, a) + a[3], Distance(out, b) + b[3]));
	return out;
}

struct Coverage {
	Sphere bound{};
	double weightedArea = 0;
	unsigned triangles = 0;
	float smallest = 0;

	// Projected sphere area at equal depth is proportional to radius squared.
	// Limit growth for the whole group and for the smallest member separately.
	double Cost() const {
		if (!weightedArea || bound[3] > 1.5 * smallest) return std::numeric_limits<double>::infinity();
		return static_cast<double>(bound[3]) * bound[3] * triangles / weightedArea;
	}
};

inline Coverage Measure(const Geometry& g) {
	auto sphere = ReadSphere(g.bounds);
	const float radius = sphere[3];
	if (!radius) return {};
	double extent = radius;
	for (unsigned j = 0; j < g.count; ++j) {
		Sphere point{};
		std::memcpy(point.data(), g.streams.front().data() + j * 12, 12);
		const double d = Distance(sphere, point);
		Require(std::isfinite(d), "nonfinite-position");
		extent = std::max(extent, d);
	}
	sphere[3] = Outward(extent);
	return {sphere, static_cast<double>(radius) * radius * g.triangles, g.triangles, radius};
}

inline Coverage Combine(const Coverage& a, const Coverage& b) {
	return {Enclose(a.bound, b.bound), a.weightedArea + b.weightedArea,
	        a.triangles + b.triangles, std::min(a.smallest, b.smallest)};
}

struct Cluster {
	Group shapes;
	Coverage coverage;
};
using Clusters = std::vector<Cluster>;
constexpr double MaxGrowth = 1.25;

// Keep a bounded set of alternatives per compatible batch. This handles
// interleaved distant parts without searching all pairs or reordering children.
inline void Split(const SceneData& s, const Group& group, Clusters& out) {
	std::array<Cluster, 8> open{};
	unsigned used = 0, oldest = 0;
	auto finish = [&](Cluster& c) {
		if (c.shapes.size() > 1) out.push_back(std::move(c));
	};
	for (auto id : group) {
		const auto item = Measure(s.blocks[s.blocks[id].data].geo);
		if (item.Cost() > MaxGrowth) continue;
		unsigned best = used;
		double lowest = std::numeric_limits<double>::infinity();
		Coverage chosen = item;
		for (unsigned i = 0; i < used; ++i) {
			auto candidate = Combine(open[i].coverage, item);
			const double cost = candidate.Cost();
			if (cost <= MaxGrowth && cost < lowest) {
				best = i;
				chosen = candidate;
				lowest = cost;
			}
		}
		if (best == open.size()) {
			best = oldest;
			oldest = (oldest + 1) % open.size();
			finish(open[best]);
			open[best].shapes.clear();
		} else if (best == used) ++used;
		open[best].coverage = chosen;
		open[best].shapes.push_back(id);
	}
	for (unsigned i = 0; i < used; ++i) finish(open[i]);
}
}  // namespace obng::engine::nif::merge
