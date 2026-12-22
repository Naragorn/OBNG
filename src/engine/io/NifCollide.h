#pragma once
#include "NifDocument.h"

#include <array>
#include <cmath>
#include <optional>
#include <set>

// The collision side of what PyFFI's "optimize" does: box-shaped meshes become boxes,
// fixed meshes without a search tree get one, equal points are kept once.
namespace obng::engine::nif::collide {
using Vec = std::array<double, 3>;
struct Mesh {
	std::vector<Vec> points;
	std::vector<std::array<unsigned, 3>> tris;
};
struct Box { Vec half, middle; };
struct Counts { unsigned boxes = 0, trees = 0, points = 0, repaired = 0; };

inline float Real(View bytes, std::size_t at) {
	Require(at + 4 <= bytes.size(), "edit-range");
	float f;
	std::memcpy(&f, bytes.data() + at, 4);
	return f;
}
inline unsigned Short(View bytes, std::size_t at) {
	Require(at + 2 <= bytes.size(), "edit-range");
	return bytes[at] | static_cast<unsigned>(bytes[at + 1]) << 8;
}

// A closed box along the axes: twelve triangles, each wholly on one side of it and
// wound outward, two a side. A room is wound inward and has to stay hollow.
inline std::optional<Box> AsBox(const Mesh& m) {
	if (m.tris.size() != 12) return {};
	Vec lo{1e30, 1e30, 1e30}, hi{-1e30, -1e30, -1e30}, size;
	for (const auto& t : m.tris)
		for (auto i : t) {
			if (i >= m.points.size()) return {};
			for (int k = 0; k < 3; ++k) {
				if (!std::isfinite(m.points[i][k])) return {};
				lo[k] = std::min(lo[k], m.points[i][k]);
				hi[k] = std::max(hi[k], m.points[i][k]);
			}
		}
	for (int k = 0; k < 3; ++k)
		if (!((size[k] = hi[k] - lo[k]) > 1e-3)) return {};
	std::array<std::vector<unsigned>, 6> sides;  // the corner each of its triangles leaves out
	for (const auto& t : m.tris) {
		std::array<unsigned, 3> corner{};
		for (int c = 0; c < 3; ++c)
			for (int k = 0; k < 3; ++k) {
				const auto at = (m.points[t[c]][k] - lo[k]) / size[k];
				if (at > 0.005 && at < 0.995) return {};
				corner[c] |= (at > 0.5 ? 1u : 0u) << k;
			}
		if (corner[0] == corner[1] || corner[1] == corner[2] || corner[0] == corner[2]) return {};
		const auto common = ~((corner[0] ^ corner[1]) | (corner[0] ^ corner[2])) & 7;
		if (std::popcount(common) != 1) return {};
		const int axis = std::countr_zero(common), side = corner[0] >> axis & 1;
		const auto &a = m.points[t[0]], &b = m.points[t[1]], &c = m.points[t[2]];
		const int u = (axis + 1) % 3, v = (axis + 2) % 3;
		const auto outward = (b[u] - a[u]) * (c[v] - a[v]) - (b[v] - a[v]) * (c[u] - a[u]);
		if ((outward > 0) != (side == 1)) return {};
		// The four corners of a side are XOR zero, so this is the one left out.
		sides[2 * axis + side].push_back(corner[0] ^ corner[1] ^ corner[2]);
	}
	for (const auto& s : sides)
		if (s.size() != 2 || std::popcount(s[0] ^ s[1]) != 2) return {};
	Box box;
	for (int k = 0; k < 3; ++k) box.half[k] = size[k] / 2, box.middle[k] = (lo[k] + hi[k]) / 2;
	return box;
}

inline bool UnitScale(View bytes, std::size_t at) {
	return Real(bytes, at) == 1 && Real(bytes, at + 4) == 1 && Real(bytes, at + 8) == 1;
}

struct Source { Mesh mesh; std::uint32_t material = 0; };

// bhkNiTriStripsShape: one part, in game units, seven to Havok's one.
inline std::optional<Source> Strips(const SceneData& s, const Block& b) {
	const auto bytes = s.input.subspan(b.start, b.end - b.start);
	if (b.children.size() != 1 || !UnitScale(bytes, 32)) return {};
	const auto& g = s.blocks[b.children.front()].geo;
	if (g.triangles > 64) return {};
	Source out;
	std::memcpy(&out.material, bytes.data(), 4);
	for (unsigned i = 0; i < g.count; ++i)
		out.mesh.points.push_back({Real(g.streams[0], 12 * i) / 7., Real(g.streams[0], 12 * i + 4) / 7., Real(g.streams[0], 12 * i + 8) / 7.});
	std::size_t at = 0;
	for (auto length : g.strips) {
		for (unsigned i = 0; i + 2 < length; ++i) {
			unsigned p = g.indices[at + i], q = g.indices[at + i + 1], r = g.indices[at + i + 2];
			if (i % 2) std::swap(p, q);
			if (p != q && q != r && p != r) out.mesh.tris.push_back({p, q, r});
		}
		at += length;
	}
	return out;
}

// bhkPackedNiTriStripsShape: one part, on the same layer as the body that carries it.
inline std::optional<Source> Packed(const SceneData& s, const Block& b, unsigned layer) {
	const auto bytes = s.input.subspan(b.start, b.end - b.start);
	if (Short(bytes, 0) != 1 || b.data == None || !UnitScale(bytes, 14 + 16) || bytes[2] != layer) return {};
	const auto& d = s.blocks[b.data];
	const auto data = s.input.subspan(d.start, d.end - d.start);
	std::uint32_t tris, points;
	std::memcpy(&tris, data.data(), 4);
	if (tris != 12) return {};
	std::memcpy(&points, data.data() + 4 + 240, 4);
	Source out;
	std::memcpy(&out.material, bytes.data() + 10, 4);
	for (unsigned i = 0; i < points; ++i)
		out.mesh.points.push_back({Real(data, 248 + 12 * i), Real(data, 252 + 12 * i), Real(data, 256 + 12 * i)});
	for (unsigned i = 0; i < tris; ++i)
		out.mesh.tris.push_back({Short(data, 4 + 20 * i), Short(data, 6 + 20 * i), Short(data, 8 + 20 * i)});
	return out;
}

inline bool Body(const Block& b) { return b.type == "bhkRigidBody" || b.type == "bhkRigidBodyT"; }

inline void PutBox(Document& doc, unsigned body, const Box& box, std::uint32_t material) {
	auto shape = [&](const char* type) {
		Document::Item item{type, {}, {}};
		return item;
	};
	auto head = [&](Bytes& out) {
		Document::Number(out, material, 4);
		Document::Real(out, 0.1f);  // The engine takes its own default, the same 0.1.
		Document::Number(out, 0, 4);
		Document::Number(out, 0, 4);
	};
	auto item = shape("bhkBoxShape");
	head(item.bytes);
	for (auto h : box.half) Document::Real(item.bytes, static_cast<float>(h));
	Document::Real(item.bytes, static_cast<float>(*std::min_element(box.half.begin(), box.half.end())));
	auto top = doc.Add(std::move(item), body);
	if (std::abs(box.middle[0]) + std::abs(box.middle[1]) + std::abs(box.middle[2]) > 1e-5) {
		auto moved = shape("bhkConvexTransformShape");
		Document::Number(moved.bytes, top, 4);
		moved.links.push_back(0);
		head(moved.bytes);
		for (int i = 0; i < 12; ++i) Document::Real(moved.bytes, i % 5 ? 0.f : 1.f);
		for (auto m : box.middle) Document::Real(moved.bytes, static_cast<float>(m));
		Document::Real(moved.bytes, 1.f);
		top = doc.Add(std::move(moved), body);
	}
	Document::SetWord(doc.items[body], 0, top);
}

// An empty code: the plugin has the engine build it when it sets the shape up.
inline void PutTree(Document& doc, unsigned body, unsigned shape, std::uint32_t material) {
	Document::Item item{"bhkMoppBvTreeShape", {}, {0}};
	Document::Number(item.bytes, shape, 4);
	Document::Number(item.bytes, material, 4);
	Document::Number(item.bytes, 0, 4);
	Document::Number(item.bytes, 0, 4);
	Document::Real(item.bytes, 1.f);
	Document::Number(item.bytes, 0, 4);
	for (int i = 0; i < 4; ++i) Document::Real(item.bytes, 0.f);
	const auto tree = doc.Add(std::move(item), body);
	Document::SetWord(doc.items[body], 0, tree);
}

// The counts of points per part have to add up to the points there are.
inline bool Repair(const SceneData& s, Document& doc, unsigned id) {
	const auto& b = s.blocks[id];
	if (b.data == None) return false;
	auto& item = doc.items[id];
	const auto parts = Short(item.bytes, 0);
	const auto& data = doc.items[b.data];
	const auto points = Document::Word(data, 4 + 20 * static_cast<std::size_t>(Document::Word(data, 0)));
	std::uint64_t sum = 0;
	for (unsigned i = 0; i < parts; ++i) sum += Document::Word(item, 2 + 12 * i + 4);
	if (!parts || sum == points) return false;
	for (auto i = parts; i--;) {
		const auto at = 2 + 12 * static_cast<std::size_t>(i) + 4;
		const std::uint64_t mine = Document::Word(item, at);
		if (mine + points >= sum) {
			Document::SetWord(item, at, static_cast<std::uint32_t>(mine + points - sum));
			break;
		}
		sum -= mine;
		Document::SetWord(item, at, 0);
	}
	return true;
}

// Equal points once, part by part. The triangles keep their numbers, which the tree uses.
inline unsigned Points(const SceneData& s, Document& doc, unsigned id) {
	const auto& b = s.blocks[id];
	if (b.data == None || s.users[b.data] != 1) return 0;
	auto &shape = doc.items[id], &data = doc.items[b.data];
	const auto tris = Document::Word(data, 0);
	const auto pointsAt = 4 + 20 * static_cast<std::size_t>(tris);
	const auto points = Document::Word(data, pointsAt);
	Bytes kept;
	std::vector<unsigned> now(points);
	std::vector<std::pair<std::size_t, unsigned>> counts;
	unsigned from = 0, count = 0;
	for (unsigned part = 0; part < Short(shape.bytes, 0); ++part) {
		const auto at = 2 + 12 * static_cast<std::size_t>(part) + 4;
		const auto n = Document::Word(shape, at);
		if (n > points - from) return 0;
		std::map<std::array<std::int32_t, 3>, unsigned> seen;
		const auto first = count;
		for (unsigned i = from; i < from + n; ++i) {
			std::array<std::int32_t, 3> key;
			for (int k = 0; k < 3; ++k) {
				const auto v = Real(data.bytes, pointsAt + 4 + 12 * static_cast<std::size_t>(i) + 4 * k) * 1000.;
				if (!(std::abs(v) < 2e9)) return 0;
				key[k] = static_cast<std::int32_t>(std::floor(v + 0.5));
			}
			const auto [it, fresh] = seen.try_emplace(key, count);
			if (fresh) {
				++count;
				Document::Append(kept, View(data.bytes).subspan(pointsAt + 4 + 12 * static_cast<std::size_t>(i), 12));
			}
			now[i] = it->second;
		}
		counts.push_back({at, count - first});
		from += n;
	}
	if (from != points || count == points || count > 65535) return 0;
	for (unsigned t = 0; t < tris; ++t)
		for (int k = 0; k < 3; ++k) if (Short(data.bytes, 4 + 20 * static_cast<std::size_t>(t) + 2 * k) >= points) return 0;
	for (unsigned t = 0; t < tris; ++t)
		for (int k = 0; k < 3; ++k) {
			const auto at = 4 + 20 * static_cast<std::size_t>(t) + 2 * k;
			const auto i = static_cast<std::uint16_t>(now[Short(data.bytes, at)]);
			std::memcpy(data.bytes.data() + at, &i, 2);
		}
	for (auto [at, n] : counts) Document::SetWord(shape, at, n);
	Document::SetWord(data, pointsAt, count);
	Document::Splice(data, pointsAt + 4, 12 * static_cast<std::size_t>(points), kept);
	return points - count;
}

constexpr unsigned FixedMotion = 7, TreeFrom = 16;

inline Counts Tidy(const SceneData& s, Document& doc, bool trees) {
	Counts out;
	for (unsigned id = 0; id < s.blocks.size(); ++id)
		if (s.blocks[id].type == "bhkPackedNiTriStripsShape") {
			out.repaired += Repair(s, doc, id);
			out.points += Points(s, doc, id);
		}
	for (unsigned id = 0; id < s.blocks.size(); ++id) {
		const auto& body = s.blocks[id];
		if (!Body(body) || body.data == None) continue;
		auto top = body.data;
		const bool tree = s.blocks[top].type == "bhkMoppBvTreeShape";
		if (tree) top = s.blocks[top].data;
		if (top == None) continue;
		const auto& shape = s.blocks[top];
		const bool strips = shape.type == "bhkNiTriStripsShape";
		if (!strips && shape.type != "bhkPackedNiTriStripsShape") continue;
		// The body's layer: the first byte of its filter, right behind its shape.
		const auto source = strips ? Strips(s, shape) : Packed(s, shape, s.input[body.start + 4]);
		if (const auto box = source ? AsBox(source->mesh) : std::nullopt) {
			PutBox(doc, id, *box, source->material);
			++out.boxes;
			continue;
		}
		if (tree || !trees || body.flags != FixedMotion) continue;
		unsigned triangles = 0;
		if (strips) for (auto part : shape.children) triangles += s.blocks[part].geo.triangles;
		else if (shape.data != None) triangles = Document::Word(doc.items[shape.data], 0);
		if (triangles < TreeFrom) continue;
		PutTree(doc, id, top, strips ? Document::Word(doc.items[top], 0) : Document::Word(doc.items[top], 10));
		++out.trees;
	}
	return out;
}
}  // namespace obng::engine::nif::collide
