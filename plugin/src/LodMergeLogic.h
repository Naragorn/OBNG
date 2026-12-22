#pragma once

// [Route] LodMerge: the pure part. A distant cell holds one placed copy per far object (ModelLoader::PlaceDistantLOD
// 0x00435AF0 / QueuedDistantLOD::BuildDistantLOD 0x00435060: a BSFadeNode clone per placement), each a few shapes of
// 6 to 20 vertices (measured 2026-12-18, [Probe] LodMergeLook). Merging turns them into one shape per look (shader,
// textures, material, vertex layout), its vertices moved into the cell node's space - what slowLODGen does offline
// (NifMerger/NifProcessor.py process_nif_trigeometry). Here: transforms, strips to triangles, grouping by key with the
// 16-bit limits of NiTriShapeData, and filling the merged arrays. No engine types.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <vector>

namespace obng::plugin::lod_merge {

// The two lighting properties a distant copy can carry, by vtable, and the SetupGeometry of each (both vtables' slot
// +0x58, read in the shipped bytes 2026-12-22): BSShaderPPLightingProperty (the game's several passes) and
// Lighting30ShaderProperty (one pass; what [Probe] Lighting30Kinds prepares nearly every lit shape with). The second
// derives from the first, so the fields the merge reads (flags, texture sets, tangent space) stand at the same places;
// its setup calls the first's and drops the vertex colour property. 0: another kind, which the merge leaves alone.
constexpr std::uint32_t kSetupPPLighting = 0x007DA220, kSetupLighting30 = 0x00864400;
constexpr std::uint32_t SetupForLighting(std::uint32_t vtable) {
	return vtable == 0x00A91384 ? kSetupPPLighting : vtable == 0x00A9576C ? kSetupLighting30 : 0;
}

// Gamebryo's NiTransform: a row-major rotation, a translation, a uniform scale. A point goes to R * (s * p) + t.
struct Transform {
	float r[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
	float t[3] = {0, 0, 0};
	float s = 1.0f;
};

inline void Rotate(const float r[9], const float v[3], float out[3]) {
	out[0] = r[0] * v[0] + r[1] * v[1] + r[2] * v[2];
	out[1] = r[3] * v[0] + r[4] * v[1] + r[5] * v[2];
	out[2] = r[6] * v[0] + r[7] * v[1] + r[8] * v[2];
}

inline void ApplyPoint(const Transform& x, const float v[3], float out[3]) {
	const float scaled[3] = {v[0] * x.s, v[1] * x.s, v[2] * x.s};
	Rotate(x.r, scaled, out);
	out[0] += x.t[0];
	out[1] += x.t[1];
	out[2] += x.t[2];
}

// A normal turns with the rotation only and is made unit length again (a zero normal stays zero).
inline void ApplyNormal(const Transform& x, const float n[3], float out[3]) {
	Rotate(x.r, n, out);
	const float length = std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]);
	if (length > 0.0f) {
		out[0] /= length;
		out[1] /= length;
		out[2] /= length;
	}
}

// The geometry's world transform seen from the node's world transform: inverse(node) * geometry. The rotation is
// orthonormal, so its inverse is its transpose; a node scale of zero gives the identity (nothing sensible to do).
inline Transform Relative(const Transform& node, const Transform& geometry) {
	Transform out;
	if (node.s == 0.0f) {
		return out;
	}
	const float inv = 1.0f / node.s;
	float rt[9];
	for (int i = 0; i < 3; ++i) {
		for (int j = 0; j < 3; ++j) {
			rt[i * 3 + j] = node.r[j * 3 + i];
		}
	}
	for (int i = 0; i < 3; ++i) {
		for (int j = 0; j < 3; ++j) {
			float sum = 0.0f;
			for (int k = 0; k < 3; ++k) {
				sum += rt[i * 3 + k] * geometry.r[k * 3 + j];
			}
			out.r[i * 3 + j] = sum;
		}
	}
	const float d[3] = {geometry.t[0] - node.t[0], geometry.t[1] - node.t[1], geometry.t[2] - node.t[2]};
	Rotate(rt, d, out.t);
	out.t[0] *= inv;
	out.t[1] *= inv;
	out.t[2] *= inv;
	out.s = geometry.s * inv;
	return out;
}

// NiTriStripsData's strips to a triangle list: the winding flips every other triangle, and triangles with a repeated
// corner (the stitches between strips) are dropped, as NiTriStripsData::GetTriangleIndices does.
inline std::vector<std::uint16_t> StripsToTriangles(const std::uint16_t* lengths, std::uint16_t strips, const std::uint16_t* points) {
	std::vector<std::uint16_t> out;
	std::size_t at = 0;
	for (std::uint16_t s = 0; s < strips; ++s) {
		const std::uint16_t n = lengths[s];
		for (std::uint16_t i = 2; i < n; ++i) {
			std::uint16_t a = points[at + i - 2], b = points[at + i - 1];
			const std::uint16_t c = points[at + i];
			if ((i & 1) != 0) {
				const std::uint16_t swap = a;
				a = b;
				b = swap;
			}
			if (a != b && b != c && a != c) {
				out.push_back(a);
				out.push_back(b);
				out.push_back(c);
			}
		}
		at += n;
	}
	return out;
}

// One shape to merge, as read from the engine: its arrays (shared with other copies of the same model) and where it
// stands in the cell node's space.
struct Source {
	std::uint16_t vertices = 0;
	const float* points = nullptr;   // vertices * 3
	const float* normals = nullptr;  // vertices * 3 or none
	const float* colours = nullptr;  // vertices * 4 (NiColorA) or none
	const float* uvs = nullptr;      // uvSets * vertices * 2, set after set
	std::uint16_t uvSets = 0;
	std::vector<std::uint16_t> triangles;  // 3 per triangle
	Transform place;
	std::vector<std::uint32_t> key;  // what must be equal to share a merged shape
};

// A merged shape: the sources it takes (indices into the input) and their summed sizes.
struct Group {
	std::vector<std::size_t> sources;
	std::uint32_t vertices = 0;
	std::uint32_t triangles = 0;
};

constexpr std::uint32_t kMaxVertices = 0xFFFF;
constexpr std::uint32_t kMaxTriangles = 0xFFFF;

// Sources with equal keys share a group in input order; a group that would pass the 16-bit limits starts a new one.
// A source with no triangles or no vertices, or more than the limits alone, is left out (it stays as it was).
inline std::vector<Group> GroupSources(const std::vector<Source>& sources) {
	std::vector<Group> groups;
	std::map<std::vector<std::uint32_t>, std::size_t> open;
	for (std::size_t i = 0; i < sources.size(); ++i) {
		const Source& s = sources[i];
		const std::uint32_t tris = static_cast<std::uint32_t>(s.triangles.size() / 3);
		if (s.vertices == 0 || tris == 0 || s.points == nullptr || tris > kMaxTriangles) {
			continue;
		}
		auto found = open.find(s.key);
		if (found == open.end() || groups[found->second].vertices + s.vertices > kMaxVertices ||
		    groups[found->second].triangles + tris > kMaxTriangles) {
			groups.push_back(Group{});
			open[s.key] = groups.size() - 1;
			found = open.find(s.key);
		}
		Group& g = groups[found->second];
		g.sources.push_back(i);
		g.vertices += s.vertices;
		g.triangles += tris;
	}
	return groups;
}

// The merged arrays of one group, laid out as NiTriShapeData's constructor takes them.
struct Merged {
	std::vector<float> points, normals, colours, uvs;
	std::vector<std::uint16_t> triangles;
	std::uint16_t uvSets = 0;
};

inline Merged MergeGroup(const std::vector<Source>& sources, const Group& group) {
	Merged m;
	if (group.sources.empty()) {
		return m;
	}
	const Source& first = sources[group.sources.front()];
	m.uvSets = first.uvSets;
	const bool normals = first.normals != nullptr, colours = first.colours != nullptr;
	m.points.reserve(group.vertices * 3);
	m.triangles.reserve(group.triangles * 3);
	std::vector<std::vector<float>> sets(m.uvSets);
	std::uint32_t base = 0;
	for (const std::size_t index : group.sources) {
		const Source& s = sources[index];
		for (std::uint16_t v = 0; v < s.vertices; ++v) {
			float p[3];
			ApplyPoint(s.place, s.points + v * 3, p);
			m.points.insert(m.points.end(), p, p + 3);
			if (normals) {
				float n[3] = {0, 0, 1};
				if (s.normals != nullptr) {
					ApplyNormal(s.place, s.normals + v * 3, n);
				}
				m.normals.insert(m.normals.end(), n, n + 3);
			}
			if (colours) {
				const float white[4] = {1, 1, 1, 1};
				const float* c = s.colours != nullptr ? s.colours + v * 4 : white;
				m.colours.insert(m.colours.end(), c, c + 4);
			}
		}
		for (std::uint16_t set = 0; set < m.uvSets; ++set) {
			const float* uv = s.uvs != nullptr && set < s.uvSets ? s.uvs + static_cast<std::size_t>(set) * s.vertices * 2 : nullptr;
			for (std::uint16_t v = 0; v < s.vertices; ++v) {
				sets[set].push_back(uv != nullptr ? uv[v * 2] : 0.0f);
				sets[set].push_back(uv != nullptr ? uv[v * 2 + 1] : 0.0f);
			}
		}
		for (const std::uint16_t corner : s.triangles) {
			m.triangles.push_back(static_cast<std::uint16_t>(base + corner));
		}
		base += s.vertices;
	}
	for (const auto& set : sets) {
		m.uvs.insert(m.uvs.end(), set.begin(), set.end());
	}
	return m;
}

// True when every corner of the triangle list names a vertex the source has.
inline bool TrianglesInRange(const std::vector<std::uint16_t>& triangles, std::uint16_t vertices) {
	for (const std::uint16_t corner : triangles) {
		if (corner >= vertices) {
			return false;
		}
	}
	return true;
}

// When a cell node is worth merging: enough mergeable copies, and its child count has not changed for a while (the
// copies arrive one by one from the model loader). After a merge it is looked at again only when copies arrived since.
struct NodeState {
	std::uint32_t node = 0;
	std::uint16_t count = 0;
	std::uint32_t stableSince = 0;
	std::uint16_t countAfterMerge = 0;
	bool pending = false;
};

inline bool ReadyToMerge(const NodeState& s, std::uint32_t now, std::uint32_t settleMs, std::uint16_t mergeable) {
	if (s.pending || mergeable < 2 || now - s.stableSince < settleMs) {
		return false;
	}
	return s.countAfterMerge == 0 || s.count > s.countAfterMerge;
}

// The per-step update of a node's state: a new node at the slot starts over, a changed count restarts the wait.
inline void Observe(NodeState& s, std::uint32_t node, std::uint16_t count, std::uint32_t now) {
	if (s.node != node) {
		s = NodeState{};
		s.node = node;
		s.count = count;
		s.stableSince = now;
		return;
	}
	if (s.count != count) {
		s.count = count;
		s.stableSince = now;
	}
}

}  // namespace obng::plugin::lod_merge
