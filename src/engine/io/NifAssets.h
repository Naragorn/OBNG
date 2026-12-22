#pragma once
#include "NifAnimation.h"
#include "NifParticles.h"

#include <algorithm>
#include <map>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>

namespace obng::engine::nif {

struct Stats {
	bool valid = false;
	unsigned shapes = 0, vertices = 0, duplicates = 0, unreferenced = 0, drawCandidates = 0;
	unsigned bare = 0, bareTriangles = 0, trees = 0, protectedShapes = 0;
	const char* reason = "ok";
};

struct Remap {
	std::vector<std::uint16_t> keep, index;
	unsigned unused = 0;
};

inline Remap Plan(const Geometry& g) {
	unsigned stride = 0;
	for (unsigned width : g.widths) stride += width;
	std::string packed(g.count * stride, '\0');
	unsigned offset = 0;
	for (unsigned i = 0; i < g.widths.size(); ++i) {
		const auto w = g.widths[i];
		const auto stream = g.streams[i];
		for (unsigned j = 0; j < g.count; ++j)
			std::memcpy(packed.data() + j * stride + offset, stream.data() + j * w, w);
		offset += w;
	}
	Remap map;
	constexpr std::uint16_t missing = 65535;
	map.index.assign(g.count, missing);
	for (auto i : g.indices) map.index[i] = 0;
	std::unordered_map<Text, std::uint16_t> seen;
	seen.reserve(g.count);
	for (unsigned i = 0; i < g.count; ++i) {
		if (map.index[i] == missing) { ++map.unused; continue; }
		Text point(packed.data() + i * stride, stride);
		const auto [it, fresh] = seen.try_emplace(point, static_cast<std::uint16_t>(map.keep.size()));
		if (fresh) map.keep.push_back(static_cast<std::uint16_t>(i));
		map.index[i] = it->second;
	}
	return map;
}

constexpr Text Tangent = "Tangent space (binormal & tangent vectors)";

struct SceneData {
	View input;
	std::vector<Block> blocks;
	std::vector<unsigned> parent, users, extraUsers;
	unsigned root = None;
	std::size_t blockCountAt = 0, typeTableAt = 0;
	bool animated = false;

	explicit SceneData(View source, std::vector<std::size_t>* links = nullptr, bool moving = false) : input(source) {
		Reader r{input};
		r.moving = moving;
		r.links = links;
		blocks = Header(r);
		blockCountAt = r.blockCountAt;
		typeTableAt = r.typeTableAt;
		for (auto& b : blocks) {
			const auto has = [&](Text part) { return b.type.find(part) != Text::npos; };
			animated |= has("Controller") || has("Interpolator") || has("Morph");
			if (!moving && (animated || has("Skin"))) throw Rejected{"animated"};
		}
		for (auto& b : blocks) {
			b.start = r.pos;
			if (moving && (particles::Read(r, b) || animation::Read(r, b))) b.end = r.pos;
			else ReadBlock(r, b);
		}
		animated |= r.live;
		Roots(r);
		Require(root != None && r.pos == input.size(), "footer");
		parent.resize(blocks.size(), None);
		users.resize(blocks.size());
		extraUsers.resize(blocks.size());
		for (unsigned i = 0; i < blocks.size(); ++i) {
			const auto& b = blocks[i];
			if (b.type == "NiNode" || b.type == "NiBillboardNode") {
				for (auto child : b.children) {
					if (child == None) continue;
					Require(child != root && parent[child] == None, "shared-child");
					parent[child] = i;
				}
			}
			if (b.data != None) ++users[b.data];
			for (auto x : b.extras) if (x != None) ++extraUsers[x];
			if (b.type == "bhkNiTriStripsShape") {
				for (auto data : b.children) {
					Require(data != None && blocks[data].type == "NiTriStripsData", "collision-data");
					++users[data];
				}
			}
		}
	}

	// A few files name properties or skins as roots of their own beside the scene. Nothing shows
	// them there, and Document writes the scene alone.
	void Roots(Reader& r) {
		const auto n = r.Word();
		Require(n && n <= 64 && (n == 1 || r.moving), "roots");
		auto* links = std::exchange(r.links, nullptr);
		root = r.Ref();
		for (unsigned i = 1; i < n; ++i) {
			const auto extra = r.Ref();
			if (extra == None) continue;
			const auto t = blocks[extra].type;
			Require(t.ends_with("Property") || t.starts_with("NiSkin") || t == "NiSourceTexture", "roots");
		}
		r.links = links;
	}

	bool AddTangents(const Block& b, Geometry& g) const {
		if (b.extras.empty()) return true;
		if (b.extras.size() != 1 || b.extras.front() == None) return false;
		if (extraUsers[b.extras.front()] != 1) return false;
		const auto& x = blocks[b.extras.front()];
		if (x.type != "NiBinaryExtraData" || x.name != Tangent || x.extra.size() != g.count * 24) return false;
		g.streams.push_back(x.extra.first(g.count * 12));
		g.streams.push_back(x.extra.last(g.count * 12));
		g.widths.insert(g.widths.end(), {12, 12});
		return true;
	}

	bool Opaque(const Block& b) const {
		if (b.props.empty() || b.props.size() > 16 || b.collision != None || b.flags & 1) return false;
		for (auto prop : b.props) {
			if (prop == None) return false;
			const auto& p = blocks[prop];
			if (p.type == "NiMaterialProperty") {
				float alpha;
				std::memcpy(&alpha, input.data() + p.end - 4, 4);
				if (alpha != 1.f) return false;
			} else if (p.type != "NiTexturingProperty" && p.type != "NiVertexColorProperty" &&
			           p.type != "NiSpecularProperty") return false;
		}
		return true;
	}

	Stats Analyze() const {
		Stats stats;
		using Key = std::tuple<unsigned, Text, unsigned, Text, std::vector<unsigned>, std::uint64_t, std::vector<unsigned>, bool>;
		std::map<Key, std::pair<unsigned, unsigned>> groups;
		for (unsigned i = 0; i < blocks.size(); ++i) {
			const auto& b = blocks[i];
			if (b.type == "bhkMoppBvTreeShape") ++stats.trees;
			if ((b.type == "bhkRigidBody" || b.type == "bhkRigidBodyT") && b.flags == 7 &&
			    b.data != None && blocks[b.data].type == "bhkNiTriStripsShape" && users[b.data] == 1) {
				++stats.bare;
				for (unsigned k : blocks[b.data].children) stats.bareTriangles += blocks[k].geo.triangles;
			}
			if (!b.mesh) continue;
			++stats.shapes;
			const auto& d = blocks[b.data];
			Require(d.type == (b.type == "NiTriShape" ? "NiTriShapeData" : "NiTriStripsData"), "shape-data");
			if (users[b.data] != 1 || d.geo.groups) { ++stats.protectedShapes; continue; }
			auto geo = d.geo;
			if (!AddTangents(b, geo)) { ++stats.protectedShapes; continue; }
			auto plan = Plan(geo);
			stats.vertices += geo.count;
			stats.unreferenced += plan.unused;
			stats.duplicates += geo.count - plan.unused - static_cast<unsigned>(plan.keep.size());
			if (parent[i] == None || !Opaque(b)) continue;
			Text transform(reinterpret_cast<const char*>(b.transform.data()), b.transform.size());
			auto& batch = groups[{parent[i], b.type, b.flags, transform, b.props, geo.flags, geo.widths, !b.extras.empty()}];
			if (batch.first + geo.count > 65535 || batch.second + geo.triangles > 65535) batch = {};
			if (batch.first) ++stats.drawCandidates;
			batch.first += geo.count;
			batch.second += geo.triangles;
		}
		stats.valid = true;
		return stats;
	}
};

inline Stats Inspect(View bytes) {
	try {
		return SceneData(bytes).Analyze();
	} catch (Rejected error) {
		Stats stats;
		stats.reason = error.reason;
		return stats;
	}
}
}  // namespace obng::engine::nif
