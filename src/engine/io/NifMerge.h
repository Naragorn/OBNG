#pragma once
#include "NifRewrite.h"

namespace obng::engine::nif {
struct MergedModel {
	Bytes bytes;
	unsigned removed = 0, groups = 0;
	const char* reason = "unchanged";
};

namespace merge {
enum class Result { Original, Merged, Retry, Failed };
template <typename LoadCopy, typename LoadOriginal>
Result Submit(bool ready, LoadCopy copy, LoadOriginal fallback) {
	if (ready && copy()) return Result::Merged;
	if (!fallback()) return Result::Failed;
	return ready ? Result::Retry : Result::Original;
}

// Expand each strip independently. Skip only index-degenerate triangles,
// including bridge points, and preserve the original winding of every face.
inline void Faces(Indices& out, const Geometry& g, unsigned base) {
	auto append = [&](unsigned a, unsigned b, unsigned c) {
		if (a == b || b == c || a == c) return;
		for (auto i : {a, b, c}) out.push_back(static_cast<std::uint16_t>(i + base));
	};
	const auto& points = g.indices;
	if (g.strips.empty()) {
		for (unsigned j = 0; j < points.size(); j += 3)
			append(points[j], points[j + 1], points[j + 2]);
		return;
	}
	unsigned at = 0;
	for (unsigned n : g.strips) {
		for (unsigned i = 2; i < n; ++i) {
			auto j = at + i;
			append(points[j - 2 + i % 2], points[j - 1 - i % 2], points[j]);
		}
		at += n;
	}
}

// Everything but the growth limit, which each planner sets for itself.
inline bool SameGroup(const SceneData& src, const SceneData& dst, const Rewrite& edits, const Cluster& cluster) {
	const auto& group = cluster.shapes;
	const auto first = group.front();
	const auto& oldShape = src.blocks[first];
	const auto& combined = dst.blocks[edits.Id(first)];
	if (combined.type != oldShape.type || !combined.mesh || combined.flags != oldShape.flags ||
	    combined.props.size() != oldShape.props.size() || combined.data != edits.Id(oldShape.data) ||
	    dst.parent[edits.Id(first)] != edits.Id(src.parent[first])) return false;
	for (unsigned i = 0; i < oldShape.props.size(); ++i)
		if (combined.props[i] != edits.Id(oldShape.props[i])) return false;
	auto merged = dst.blocks[combined.data].geo;
	if (!dst.AddTangents(combined, merged) || merged.strips.size() > 1) return false;
	auto bound = ReadSphere(merged.bounds);
	if (bound != cluster.coverage.bound) return false;
	unsigned base = 0;
	Indices before, after;
	for (auto id : group) {
		const auto& b = src.blocks[id];
		auto g = src.blocks[b.data].geo;
		if (!src.AddTangents(b, g) || g.flags != merged.flags || g.widths != merged.widths ||
		    base + g.count > merged.count || std::memcmp(b.transform.data(), combined.transform.data(), 52)) return false;
		auto old = ReadSphere(g.bounds);
		if (Distance(old, bound) + old[3] > bound[3]) return false;
		for (unsigned i = 0; i < g.streams.size(); ++i)
			if (std::memcmp(merged.streams[i].data() + g.widths[i] * base, g.streams[i].data(), g.streams[i].size())) return false;
		Faces(before, g, base);
		base += g.count;
	}
	Faces(after, merged, 0);
	return base == merged.count && before == after;
}

inline bool CheckedGroup(const SceneData& src, const SceneData& dst, const Rewrite& edits, const Cluster& cluster) {
	return cluster.coverage.Cost() <= MaxGrowth && SameGroup(src, dst, edits, cluster);
}
}  // namespace merge

// Class C. Rewriting and proof both run only when the game loads a selected
// archive record. No file names, path resolution or scene traversal per frame.
inline MergedModel Merge(View input) {
	try {
		std::vector<std::size_t> links;
		SceneData src(input, &links);
		auto groups = merge::PlanGroups(src);
		if (groups.empty()) return {};
		merge::Rewrite edits(src, groups);
		edits.Children();
		edits.References(links);
		MergedModel out;
		for (const auto& group : groups) {
			edits.GeometryData(group);
			out.removed += static_cast<unsigned>(group.shapes.size() - 1);
		}
		out.bytes = edits.Apply();
		SceneData dst(out.bytes);
		Require(dst.root == edits.Id(src.root), "root-mismatch");
		for (const auto& group : groups)
			Require(merge::CheckedGroup(src, dst, edits, group), "group-mismatch");
		out.groups = static_cast<unsigned>(groups.size());
		out.reason = "merged";
		return out;
	} catch (Rejected e) {
		return {{}, 0, 0, e.reason};
	}
}
}  // namespace obng::engine::nif
