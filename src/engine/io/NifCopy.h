#pragma once
#include "NifAssets.h"

// Offline experiment only. The output is a separate byte buffer. Neither
// the game nor the archive reader uses the result as a replacement asset.
namespace obng::engine::nif {

inline bool SameCorners(const Geometry& before, const Geometry& after) {
	if (before.flags != after.flags || before.widths != after.widths ||
	    before.triangles != after.triangles || before.strips != after.strips ||
	    before.indices.size() != after.indices.size() ||
	    !std::equal(before.bounds.begin(), before.bounds.end(), after.bounds.begin(), after.bounds.end())) return false;
	for (unsigned j = 0; j < before.widths.size(); ++j) {
		const auto w = before.widths[j];
		for (unsigned i = 0; i < before.indices.size(); ++i) {
			auto* a = before.streams[j].data() + w * before.indices[i];
			auto* b = after.streams[j].data() + w * after.indices[i];
			if (std::memcmp(a, b, w)) return false;
		}
	}
	return true;
}

inline bool Equivalent(const SceneData& src, const SceneData& dst) {
	if (src.blocks.size() != dst.blocks.size() || src.root != dst.root) return false;
	for (unsigned i = 0; i < src.blocks.size(); ++i) {
		const auto& a = src.blocks[i];
		const auto& b = dst.blocks[i];
		if (a.type != b.type || a.data != b.data || a.extras != b.extras) return false;
		if (!a.mesh) continue;
		auto x = src.blocks[a.data].geo;
		auto y = dst.blocks[b.data].geo;
		if (src.AddTangents(a, x) != dst.AddTangents(b, y) || !SameCorners(x, y)) return false;
	}
	return true;
}

// Keep the original degeneracy pattern including triangle-strip connectors.
inline bool SafeRemap(const Geometry& g, const Remap& m) {
	unsigned pos = 0;
	auto distinct = [&](unsigned a, unsigned b) {
		auto x = g.indices[a], y = g.indices[b];
		return x == y || m.index[x] != m.index[y];
	};
	auto triangle = [&](unsigned c) {
		return distinct(c - 2, c - 1) && distinct(c - 1, c) && distinct(c, c - 2);
	};
	if (g.strips.empty()) {
		for (unsigned c = 2; c < g.indices.size(); c += 3) if (!triangle(c)) return false;
	} else {
		for (auto length : g.strips) {
			for (unsigned c = 2; c < length; ++c) if (!triangle(pos + c)) return false;
			pos += length;
		}
	}
	return true;
}

struct Edits {
	View input;
	struct Change { std::size_t offset, length; Bytes bytes; };
	std::vector<Change> changes;

	void Number(std::size_t offset, unsigned n, unsigned width) {
		Bytes bytes(width);
		std::memcpy(bytes.data(), &n, width);
		changes.push_back({offset, width, std::move(bytes)});
	}

	void Patch(const Geometry& g, const Remap& m) {
		const auto count = static_cast<unsigned>(m.keep.size());
		Number(g.countAt, count, 2);
		for (unsigned j = 0; j < g.widths.size(); ++j) {
			const auto w = g.widths[j];
			const auto s = g.streams[j];
			Bytes bytes(w * count);
			for (unsigned i = 0; i < count; ++i)
				std::memcpy(bytes.data() + i * w, s.data() + m.keep[i] * w, w);
			changes.push_back({static_cast<std::size_t>(s.data() - input.data()), s.size(), std::move(bytes)});
		}
		Bytes indices(g.indices.size() * 2);
		for (unsigned i = 0; i < g.indices.size(); ++i)
			std::memcpy(indices.data() + i * 2, &m.index[g.indices[i]], 2);
		changes.push_back({g.indexAt, indices.size(), std::move(indices)});
	}

	Bytes Apply() {
		if (changes.empty()) return {};
		std::sort(changes.begin(), changes.end(), [](const Change& a, const Change& b) { return a.offset < b.offset; });
		Bytes out;
		out.reserve(input.size());
		std::size_t at = 0;
		for (const auto& change : changes) {
			Require(at <= change.offset && change.offset <= input.size() &&
			        change.length <= input.size() - change.offset && change.bytes.size() <= change.length, "overlap");
			out.insert(out.end(), input.data() + at, input.data() + change.offset);
			out.insert(out.end(), change.bytes.begin(), change.bytes.end());
			at = change.offset + change.length;
		}
		out.insert(out.end(), input.data() + at, input.data() + input.size());
		return out;
	}
};

inline Bytes BuildCopy(const SceneData& scene) {
	Edits edits{scene.input, {}};
	for (const auto& b : scene.blocks) {
		if (!b.mesh) continue;
		const auto& d = scene.blocks[b.data];
		Require(d.type == (b.type == "NiTriShape" ? "NiTriShapeData" : "NiTriStripsData"), "shape-data");
		if (scene.users[b.data] != 1 || d.geo.groups || b.collision != None) continue;
		auto g = d.geo;
		if (!scene.AddTangents(b, g)) continue;
		auto m = Plan(g);
		if (m.keep.size() == g.count || !SafeRemap(g, m)) continue;
		edits.Patch(g, m);
		if (!b.extras.empty()) {
			const auto& x = scene.blocks[b.extras.front()];
			edits.Number(x.end - x.extra.size() - 4, static_cast<unsigned>(m.keep.size()) * 24, 4);
		}
	}
	auto out = edits.Apply();
	if (!out.empty()) Require(Equivalent(scene, SceneData(out)), "verification");
	return out;
}

inline Bytes Compact(View input) {
	try {
		return BuildCopy(SceneData(input));
	} catch (Rejected) {
		return {};
	}
}

}  // namespace obng::engine::nif
