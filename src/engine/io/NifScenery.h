#pragma once
#include "NifMerge.h"

#include <optional>

// Class C. Merges the opaque shapes of fixed scenery that look the same, across
// nodes and transforms. NifMerge.h alone needs one parent, one transform and
// shared property blocks. Here properties compare by content and each shape's
// placement is baked into its vertices, relative to the first shape of its group.
namespace obng::engine::nif::scenery {

struct Limits {
	// A joined shape is culled and lit as one. Its sphere may be this large, or
	// this many times its largest member, whichever is more.
	double radius = 512, growth = 1.25;
};

inline std::string Lower(Text text) {
	std::string out(text);
	for (auto& c : out)
		if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
	return out;
}

// Only fixed scenery. The engine finds parts of the others by name or moves them.
inline bool PathAllowed(Text path) {
	auto p = Lower(path);
	for (auto& c : p)
		if (c == '/') c = '\\';
	const auto start = p.find("meshes\\");
	if (start == p.npos || !p.ends_with(".nif") || p.ends_with("_far.nif")) return false;
	p.erase(0, start + 7);
	const auto file = p.substr(p.rfind('\\') == p.npos ? 0 : p.rfind('\\') + 1);
	for (Text marker : {"marker", "furnituremarker", "editormarker"})
		if (file.starts_with(marker)) return false;
	for (std::size_t at = 0, end; (end = p.find('\\', at)) != p.npos; at = end + 1) {
		const Text folder = Text(p).substr(at, end - at);
		for (Text special : {"armor", "clothes", "weapons", "creatures", "characters", "magiceffects",
		                     "effects", "menus", "sky", "lockpicking"})
			if (folder == special) return false;
	}
	return true;
}

struct Placement {
	double rotate[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}, move[3] = {}, scale = 1;

	static Placement Read(View bytes) {
		float f[13];
		std::memcpy(f, bytes.data(), sizeof(f));
		for (float v : f) Require(std::isfinite(v), "nonfinite-transform");
		Placement p;
		std::copy(f, f + 3, p.move);
		std::copy(f + 3, f + 12, p.rotate);
		p.scale = f[12];
		return p;
	}
	std::array<double, 3> Turn(const double* v) const {
		std::array<double, 3> out;
		for (int i = 0; i < 3; ++i) out[i] = rotate[3 * i] * v[0] + rotate[3 * i + 1] * v[1] + rotate[3 * i + 2] * v[2];
		return out;
	}
	std::array<double, 3> Point(const double* v) const {
		auto out = Turn(v);
		for (int i = 0; i < 3; ++i) out[i] = out[i] * scale + move[i];
		return out;
	}
	Placement operator*(const Placement& child) const {
		Placement out;
		for (int i = 0; i < 3; ++i)
			for (int j = 0; j < 3; ++j) {
				out.rotate[3 * i + j] = 0;
				for (int k = 0; k < 3; ++k) out.rotate[3 * i + j] += rotate[3 * i + k] * child.rotate[3 * k + j];
			}
		const auto at = Point(child.move);
		std::copy(at.begin(), at.end(), out.move);
		out.scale = scale * child.scale;
		return out;
	}
	// A true rotation, neither sheared nor mirrored, with a usable size.
	bool Rigid() const {
		if (!(scale > 1e-4 && scale < 1e4)) return false;
		for (int i = 0; i < 3; ++i)
			for (int j = i; j < 3; ++j) {
				double dot = 0;
				for (int k = 0; k < 3; ++k) dot += rotate[3 * i + k] * rotate[3 * j + k];
				if (std::abs(dot - (i == j)) > 1e-3) return false;
			}
		const auto& r = rotate;
		return r[0] * (r[4] * r[8] - r[5] * r[7]) - r[1] * (r[3] * r[8] - r[5] * r[6]) + r[2] * (r[3] * r[7] - r[4] * r[6]) > 0;
	}
	Placement Inverse() const {
		Placement out;
		for (int i = 0; i < 3; ++i)
			for (int j = 0; j < 3; ++j) out.rotate[3 * i + j] = rotate[3 * j + i];
		out.scale = 1 / scale;
		const auto at = out.Turn(move);
		for (int i = 0; i < 3; ++i) out.move[i] = -at[i] * out.scale;
		return out;
	}
};

// Placement below the root. The root's own transform applies to all alike.
inline Placement Place(const SceneData& s, unsigned id) {
	auto out = Placement::Read(s.blocks[id].transform);
	unsigned depth = 0;
	for (auto p = s.parent[id]; p != None && p != s.root; p = s.parent[p]) {
		Require(++depth < 64, "depth");
		out = Placement::Read(s.blocks[p].transform) * out;
	}
	return out;
}

inline bool Fixed(const SceneData& s) {
	if (s.blocks[s.root].type != "NiNode") return false;
	for (const auto& b : s.blocks) {
		if ((b.type == "bhkRigidBody" || b.type == "bhkRigidBodyT") && b.flags != 7) return false;
		if (b.type == "NiStringExtraData" && Lower(b.name) == "prn") return false;
		if (b.type != "NiNode" && !b.mesh) continue;
		const auto name = Lower(b.name);
		if (name.starts_with("arrow") || name.starts_with("quiver") || name.starts_with("scb")) return false;
	}
	return true;
}

using Links = std::vector<std::size_t>;

// A property by content, with the blocks it refers to in place of their numbers.
// Its name only counts where the engine picks a shader by it.
inline void Content(const SceneData& s, const Links& links, unsigned id, std::string& out, unsigned depth = 0) {
	Require(depth < 6 && out.size() < 65536, "property-depth");
	const auto& b = s.blocks[id];
	const auto* bytes = reinterpret_cast<const char*>(s.input.data());
	out.append(b.type).push_back('|');
	if (b.type == "NiMaterialProperty") {
		const auto name = Lower(b.name);
		for (Text shader : {"envmap", "skin", "hair", "dynalpha", "hidesecret", "lava"})
			if (name.find(shader) != name.npos) { out += name; break; }
	}
	auto at = b.start + 4 + b.name.size();
	for (auto link = std::lower_bound(links.begin(), links.end(), at); link != links.end() && *link < b.end; ++link) {
		out.append(bytes + at, *link - at);
		unsigned ref;
		std::memcpy(&ref, bytes + *link, 4);
		if (ref == None) out.push_back('-');
		else Content(s, links, ref, out, depth + 1);
		at = *link + 4;
	}
	out.append(bytes + at, b.end - at);
}

// The look of a shape, or nothing when it has to stay on its own.
inline std::optional<std::string> Look(const SceneData& s, const Links& links, unsigned id) {
	const auto& b = s.blocks[id];
	if (!b.mesh || b.flags & 1 || b.collision != None || b.props.empty() || !merge::OrdinaryParent(s, s.parent[id])) return {};
	const auto& d = s.blocks[b.data];
	Require(d.type == (b.type == "NiTriShape" ? "NiTriShapeData" : "NiTriStripsData"), "shape-data");
	auto geo = d.geo;
	if (s.users[b.data] != 1 || geo.groups || !s.AddTangents(b, geo)) return {};
	std::vector<std::string> props;
	for (auto p : b.props) {
		if (p == None) return {};
		// Blended shapes are sorted by distance, so they stay apart.
		if (s.blocks[p].type == "NiAlphaProperty" && s.input[s.blocks[p].end - 3] & 1) return {};
		Content(s, links, p, props.emplace_back());
	}
	std::sort(props.begin(), props.end());
	std::string key(b.type);
	auto add = [&](std::uint64_t n) { key.append(reinterpret_cast<const char*>(&n), sizeof(n)); };
	add(b.flags); add(geo.flags); add(b.extras.size());
	for (auto w : geo.widths) add(w);
	for (const auto& p : props) { add(p.size()); key += p; }
	return key;
}

inline merge::Sphere Moved(const merge::Sphere& s, const Placement& p) {
	const double c[] = {s[0], s[1], s[2]};
	const auto at = p.Point(c);
	return {static_cast<float>(at[0]), static_cast<float>(at[1]), static_cast<float>(at[2]), merge::Outward(s[3] * p.scale * 1.0001)};
}

struct Member { unsigned id; Placement place; merge::Sphere bound; };
struct Open { std::vector<Member> members; merge::Sphere bound{}; float largest = 0; unsigned vertices = 0, points = 0; };

inline bool Join(Open& group, const SceneData& s, const Member& m, const Limits& limits) {
	const auto& g = s.blocks[s.blocks[m.id].data].geo;
	const auto n = merge::PointCount(g);
	const bool strip = !g.strips.empty();
	if (!merge::Fits(group.vertices, g.count, group.points, n, strip)) return false;
	const auto bound = group.members.empty() ? m.bound : merge::Enclose(group.bound, m.bound);
	const auto largest = std::max(group.largest, m.bound[3]);
	if (!group.members.empty() && bound[3] > std::max(limits.radius, limits.growth * largest)) return false;
	group.points += n + (strip && group.points ? 2 + group.points % 2 : 0);
	group.vertices += g.count;
	group.bound = bound;
	group.largest = largest;
	group.members.push_back(m);
	return true;
}

inline std::vector<Open> Plan(const SceneData& s, const Links& links, const Limits& limits) {
	std::vector<Open> done;
	std::map<std::string, std::vector<Open>> looks;
	for (unsigned id = 0; id < s.blocks.size(); ++id) {
		if (!s.blocks[id].mesh) continue;
		auto look = Look(s, links, id);
		if (!look) continue;
		Member m{id, Place(s, id), {}};
		if (!m.place.Rigid()) continue;
		const auto measured = merge::Measure(s.blocks[s.blocks[id].data].geo);
		if (!measured.bound[3]) continue;
		m.bound = Moved(measured.bound, m.place);
		auto& open = looks[std::move(*look)];
		bool joined = false;
		for (auto& group : open)
			if ((joined = Join(group, s, m, limits))) break;
		Open fresh;
		if (!joined && open.size() < 32 && Join(fresh, s, m, limits)) open.push_back(std::move(fresh));
	}
	for (auto& [look, open] : looks)
		for (auto& group : open)
			if (group.members.size() > 1) done.push_back(std::move(group));
	return done;
}

// Rewrites a stream of vectors in place. Directions keep their length.
inline void Bake(Bytes& bytes, std::size_t at, unsigned count, const Placement& p, bool points) {
	for (unsigned i = 0; i < count; ++i, at += 12) {
		float f[3];
		std::memcpy(f, bytes.data() + at, 12);
		const double v[] = {f[0], f[1], f[2]};
		const auto moved = points ? p.Point(v) : p.Turn(v);
		for (int k = 0; k < 3; ++k) {
			f[k] = static_cast<float>(moved[k]);
			Require(std::isfinite(f[k]), "nonfinite-vertex");
		}
		std::memcpy(bytes.data() + at, f, 12);
	}
}

// Same length, same layout: every member of a group ends in the space of the first.
inline Bytes Baked(const SceneData& s, const std::vector<Open>& groups) {
	Bytes out(s.input.begin(), s.input.end());
	auto pos = [&](View v) { return static_cast<std::size_t>(v.data() - s.input.data()); };
	for (const auto& group : groups) {
		const auto& first = group.members.front();
		const auto back = first.place.Inverse();
		for (const auto& m : group.members) {
			if (&m == &first) continue;
			const auto& b = s.blocks[m.id];
			const auto to = back * m.place;
			auto geo = s.blocks[b.data].geo;
			Require(s.AddTangents(b, geo), "tangents");
			for (unsigned i = 0; i < geo.streams.size(); ++i)
				if (geo.widths[i] == 12) Bake(out, pos(geo.streams[i]), geo.count, to, i == 0);
			const auto bound = Moved(merge::ReadSphere(geo.bounds), to);
			std::memcpy(out.data() + pos(geo.bounds), bound.data(), 16);
			std::memcpy(out.data() + pos(b.transform), s.blocks[first.id].transform.data(), 52);
		}
	}
	return out;
}

// Independent of the baking: where every vertex stood in the model, and where it stands now.
inline bool SamePlaces(const SceneData& before, const std::vector<Open>& groups, const SceneData& after, const merge::Rewrite& edits) {
	for (const auto& group : groups) {
		const auto id = edits.Id(group.members.front().id);
		const auto place = Place(after, id);
		const auto now = after.blocks[after.blocks[id].data].geo.streams.front();
		std::size_t at = 0;
		for (const auto& m : group.members) {
			const auto& g = before.blocks[before.blocks[m.id].data].geo;
			const auto was = Place(before, m.id);
			for (unsigned i = 0; i < g.count; ++i, at += 12) {
				float a[3], b[3];
				std::memcpy(a, g.streams.front().data() + i * 12, 12);
				std::memcpy(b, now.data() + at, 12);
				const double da[] = {a[0], a[1], a[2]}, db[] = {b[0], b[1], b[2]};
				const auto pa = was.Point(da), pb = place.Point(db);
				for (int k = 0; k < 3; ++k)
					if (!(std::abs(pa[k] - pb[k]) <= 2e-3 + 1e-6 * std::abs(pa[k]))) return false;
			}
		}
	}
	return true;
}

inline MergedModel Merge(View input, const Limits& limits = {}) {
	try {
		Links links;
		SceneData src(input, &links);
		std::sort(links.begin(), links.end());
		Require(Fixed(src), "not-scenery");
		const auto groups = Plan(src, links, limits);
		if (groups.empty()) return {};
		const auto bytes = Baked(src, groups);
		SceneData baked(bytes);
		merge::Clusters clusters;
		for (const auto& group : groups) {
			merge::Cluster c;
			for (const auto& m : group.members) {
				const auto part = merge::Measure(baked.blocks[baked.blocks[m.id].data].geo);
				c.coverage = c.shapes.empty() ? part : merge::Combine(c.coverage, part);
				c.shapes.push_back(m.id);
			}
			clusters.push_back(std::move(c));
		}
		merge::Rewrite edits(baked, clusters);
		edits.Children();
		edits.References(links);
		MergedModel out;
		for (const auto& c : clusters) {
			edits.GeometryData(c);
			out.removed += static_cast<unsigned>(c.shapes.size() - 1);
		}
		out.bytes = edits.Apply();
		SceneData dst(out.bytes);
		Require(dst.root == edits.Id(baked.root), "root-mismatch");
		for (const auto& c : clusters) Require(merge::SameGroup(baked, dst, edits, c), "group-mismatch");
		Require(SamePlaces(src, groups, dst, edits), "moved-vertex");
		out.groups = static_cast<unsigned>(clusters.size());
		out.reason = "merged";
		return out;
	} catch (Rejected e) {
		return {{}, 0, 0, e.reason};
	}
}
}  // namespace obng::engine::nif::scenery
