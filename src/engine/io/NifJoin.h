#pragma once
#include "NifSkinParts.h"

#include <cmath>
#include <memory>
#include <set>

// Class C. A creature is a skeleton and a list of body part files. The engine draws every skinned
// shape of every part on its own (0x00767520, one draw a skin partition and strip), although most
// parts of one body share their texture. Here the parts that share a look become one model: one
// shape a look, its triangles in as few palettes of bones as the shader's 18 allow.
//
// Every corner keeps its bytes, its weights and its bones' bind matrices, so it comes out where it
// was. What changes: the order of the triangles, and one larger bound a look instead of one a part
// (culling and the choice of lights ask the bound).
namespace obng::engine::nif::join {

constexpr unsigned Palette = 18;  // 54 registers of three rows (read: the Bones constant in the shaders' CTAB)

struct Joined {
	Bytes bytes;                 // empty: nothing to gain, or not possible
	std::vector<bool> covered;   // the parts the joined model stands for
	unsigned shapesBefore = 0, shapesAfter = 0, drawsBefore = 0, drawsAfter = 0, vertices = 0;
	const char* reason = "joined";
};

// A bone as a corner sees it. Parts agree on it only when all three are equal.
struct Bone {
	std::string name, node, bind;
	auto operator<=>(const Bone&) const = default;
};
struct Sphere { float x = 0, y = 0, z = 0, r = 0; };
struct Weight { std::uint16_t vertex; float amount; };

struct Skinned {
	Bone bone;
	Sphere bound;
	std::vector<Weight> weights;
};

// One draw: a palette and the vertices, weights and triangles that use it.
struct Draw {
	unsigned each = 0, strips = 1;
	std::vector<unsigned> bones;  // into the shape's bones
	std::vector<std::uint16_t> vertices;
	Bytes weights, indices;       // `each` floats and `each` bytes a vertex
	triangles::List tris;         // into `vertices`
};

struct Shape {
	unsigned part = 0, block = 0;
	std::string look;
	Geometry geo;
	bool normals = false, colours = false;  // which streams `geo` has beside points and texture coordinates
	Sphere bound;
	std::vector<Skinned> bones;
	std::vector<Draw> draws;
};

struct Part {
	std::vector<std::size_t> links;
	SceneData scene;
	std::vector<Shape> shapes;
	explicit Part(View bytes) : scene(bytes, &links, true) {}
};

inline std::string Raw(View v) { return {reinterpret_cast<const char*>(v.data()), v.size()}; }

inline Sphere ReadSphere(View v) {
	Sphere s;
	std::memcpy(&s, v.data(), sizeof(s));
	Require(std::isfinite(s.x + s.y + s.z + s.r) && s.r >= 0, "bound");
	return s;
}

// The smallest sphere around both, a hair larger so that rounding never cuts a corner off.
inline Sphere Around(const Sphere& a, const Sphere& b) {
	const double x = double(b.x) - a.x, y = double(b.y) - a.y, z = double(b.z) - a.z;
	const double apart = std::sqrt(x * x + y * y + z * z);
	if (apart + b.r <= a.r) return a;
	if (apart + a.r <= b.r) return b;
	const double r = (apart + a.r + b.r) / 2, t = (r - a.r) / apart;
	return {float(a.x + x * t), float(a.y + y * t), float(a.z + z * t), float(r * 1.00001)};
}

// A block with the blocks it names in place of their numbers, which differ from file to file.
inline std::string Content(const Part& p, unsigned id, unsigned depth = 0) {
	Require(depth < 4, "property-depth");
	const auto& s = p.scene;
	const auto& b = s.blocks[id];
	std::string out = Raw(s.input.subspan(b.start, b.end - b.start)), below;
	for (auto at = std::lower_bound(p.links.begin(), p.links.end(), b.start); at != p.links.end() && *at < b.end; ++at) {
		std::uint32_t ref;
		std::memcpy(&ref, s.input.data() + *at, 4);
		if (ref == None) continue;
		std::memset(out.data() + (*at - b.start), 0, 4);
		below += '>' + Content(p, ref, depth + 1);
	}
	return std::string(b.type) + '\0' + out + below;
}

// Blended shapes are drawn from back to front, each at its own distance: those stay apart.
inline std::string Look(const Part& p, const Block& b, const Geometry& g, View skin) {
	std::set<std::string> props;
	for (auto id : b.props) {
		Require(id != None, "no-property");
		const auto type = p.scene.blocks[id].type;
		Require(type == "NiMaterialProperty" || type == "NiTexturingProperty" || type == "NiVertexColorProperty" ||
		            type == "NiSpecularProperty" || type == "NiStencilProperty", "property");
		Require(props.insert(Content(p, id)).second, "equal-properties");
	}
	std::string out = Raw(b.transform) + Raw(skin);
	const auto number = [&](std::uint64_t n) { out.append(reinterpret_cast<const char*>(&n), 8); };
	number(b.flags);
	number(g.flags);
	for (auto w : g.widths) number(w);
	for (const auto& prop : props) {
		number(prop.size());
		out += prop;
	}
	return out;
}

inline std::vector<Skinned> ReadBones(const SceneData& s, const Block& instance, unsigned vertices, View& transform) {
	const auto& data = s.blocks[instance.data];
	Require(data.type == "NiSkinData", "skin-data");
	Reader r{s.input.subspan(data.start, data.end - data.start)};
	transform = r.Take(52);
	std::vector<Skinned> bones(r.Word());
	Require(!bones.empty() && bones.size() == instance.children.size() && r.Flag(), "skin-data");
	for (std::size_t i = 0; i < bones.size(); ++i) {
		const auto id = instance.children[i];
		// Below another bone its place would be the product of both, which rounds.
		Require(id != None && s.blocks[id].type == "NiNode" && s.parent[id] == s.root, "bone-node");
		auto& b = bones[i];
		b.bone.name = std::string(s.blocks[id].name);
		b.bone.node = Raw(s.blocks[id].transform);
		b.bone.bind = Raw(r.Take(52));
		b.bound = ReadSphere(r.Take(16));
		b.weights.resize(r.Short());
		for (auto& w : b.weights) {
			w.vertex = r.Get<std::uint16_t>();
			w.amount = r.Get<float>();
			Require(w.vertex < vertices, "weight-vertex");
		}
	}
	return bones;
}

inline Draw ReadDraw(Reader& r, unsigned vertices, unsigned bones) {
	Reader again = r;
	const auto part = skin::Read(again);
	Draw d;
	const auto count = r.Short();
	r.Short();
	const auto palette = r.Short();
	r.Short();
	d.each = r.Short();
	Require(count && palette && d.each && !part.geo.indices.empty(), "skin-part");
	for (unsigned i = 0; i < palette; ++i) {
		d.bones.push_back(r.Short());
		Require(d.bones.back() < bones, "palette");
	}
	Require(r.Flag(), "vertex-map");
	const auto map = r.Take(2 * count);
	d.vertices.resize(count);
	std::memcpy(d.vertices.data(), map.data(), map.size());
	for (auto v : d.vertices) Require(v < vertices, "vertex-map");
	Require(r.Flag(), "weights");
	const auto weights = r.Take(4 * count * d.each);
	d.weights.assign(weights.begin(), weights.end());
	r.pos = part.end;
	Require(r.Flag(), "bone-indices");
	const auto indices = r.Take(count * d.each);
	d.indices.assign(indices.begin(), indices.end());
	for (auto i : d.indices) Require(i < palette, "bone-indices");
	d.strips = part.geo.strips.empty() ? 1 : static_cast<unsigned>(part.geo.strips.size());
	d.tris = triangles::Relist(part.geo, false);
	if (d.tris.empty()) d.tris = triangles::Unroll(part.geo);
	Require(!d.tris.empty(), "no-triangles");
	return d;
}

inline Shape ReadShape(const Part& p, unsigned part, unsigned id) {
	const auto& s = p.scene;
	const auto& b = s.blocks[id];
	Require(s.parent[id] == s.root && b.collision == None && b.skin != None, "not-a-body-part");
	Shape shape;
	shape.part = part;
	shape.block = id;
	const auto& data = s.blocks[b.data];
	Require(data.type == (b.type == "NiTriShape" ? "NiTriShapeData" : "NiTriStripsData") && s.users[b.data] == 1, "shape-data");
	shape.geo = data.geo;
	const auto& widths = data.geo.widths;  // the points, then normals, colours and texture coordinates where there are any
	shape.normals = widths.size() > 1 && widths[1] == 12;
	shape.colours = std::find(widths.begin(), widths.end(), 16u) != widths.end();
	shape.bound = ReadSphere(data.geo.bounds);
	Require(s.AddTangents(b, shape.geo), "extra-data");
	const auto& instance = s.blocks[b.skin];
	Require(instance.type == "NiSkinInstance" && instance.data != None && instance.collision != None, "skin");
	std::uint32_t top;
	std::memcpy(&top, s.input.data() + instance.start + 8, 4);
	Require(top == s.root, "skin-root");
	View transform;
	shape.bones = ReadBones(s, instance, shape.geo.count, transform);
	const auto& cut = s.blocks[instance.collision];
	Require(cut.type == "NiSkinPartition", "skin");
	Reader r{s.input.subspan(cut.start, cut.end - cut.start)};
	shape.draws.resize(r.Word());
	Require(!shape.draws.empty(), "skin-part");
	for (auto& d : shape.draws) d = ReadDraw(r, shape.geo.count, static_cast<unsigned>(shape.bones.size()));
	shape.look = Look(p, b, shape.geo, transform);
	return shape;
}

// The whole file, or the reason why it stays as it is. A part is taken with everything in it.
inline void ReadPart(Part& p, unsigned index) {
	const auto& s = p.scene;
	const auto& root = s.blocks[s.root];
	constexpr float still[13] = {0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 1};
	Require(!s.animated && root.type == "NiNode" && root.extras.empty() && root.props.empty() && root.collision == None &&
	            !std::memcmp(root.transform.data(), still, sizeof(still)), "root");
	for (auto child : root.children) Require(child != None && (s.blocks[child].mesh || s.blocks[child].type == "NiNode"), "child");
	for (unsigned id = 0; id < s.blocks.size(); ++id) {
		const auto& b = s.blocks[id];
		Require(b.type != "NiNode" || id == s.root || (b.extras.empty() && b.props.empty() && b.collision == None), "node");
		if (b.mesh) p.shapes.push_back(ReadShape(p, index, id));
	}
	Require(!p.shapes.empty(), "no-shapes");
}

using Group = std::vector<const Shape*>;

// Shapes put together. Bones all its shapes agree on are one, the others stay beside each other.
struct Merged {
	const Shape* first = nullptr;
	Group shapes;
	std::vector<unsigned> offsets;
	unsigned vertices = 0;
	Sphere bound;
	std::vector<Skinned> bones;
	std::vector<Draw> draws;
};

inline unsigned Together(const Draw& a, const Draw& b) {
	auto n = static_cast<unsigned>(a.bones.size());
	for (auto bone : b.bones) n += std::find(a.bones.begin(), a.bones.end(), bone) == a.bones.end();
	return n;
}

inline void Take(Draw& a, const Draw& b) {
	std::vector<std::uint8_t> now;
	for (auto bone : b.bones) {
		auto at = std::find(a.bones.begin(), a.bones.end(), bone);
		if (at == a.bones.end()) at = a.bones.insert(at, bone);
		now.push_back(static_cast<std::uint8_t>(at - a.bones.begin()));
	}
	const auto base = a.vertices.size();
	a.vertices.insert(a.vertices.end(), b.vertices.begin(), b.vertices.end());
	a.weights.insert(a.weights.end(), b.weights.begin(), b.weights.end());
	for (auto i : b.indices) a.indices.push_back(now[i]);
	for (auto i : b.tris) a.tris.push_back(static_cast<triangles::Index>(base + i));
}

// Joins the two draws that share the most bones until no two fit into one palette.
inline void Pack(std::vector<Draw>& draws, unsigned palette) {
	for (;;) {
		std::size_t left = 0, right = 0;
		int best = -1;
		for (std::size_t i = 0; i < draws.size(); ++i)
			for (std::size_t j = i + 1; j < draws.size(); ++j) {
				const auto &a = draws[i], &b = draws[j];
				const auto both = Together(a, b);
				if (both > palette || a.each != b.each || a.vertices.size() + b.vertices.size() > 65535 ||
				    a.tris.size() + b.tris.size() > 3 * 65535) continue;
				const auto shared = static_cast<int>(a.bones.size() + b.bones.size() - both);
				if (shared > best) { best = shared; left = i; right = j; }
			}
		if (best < 0) return;
		Take(draws[left], draws[right]);
		draws.erase(draws.begin() + static_cast<std::ptrdiff_t>(right));
	}
}

inline Merged Merge(const Group& group, unsigned palette) {
	Merged m;
	m.first = group.front();
	m.shapes = group;
	m.bound = m.first->bound;
	std::map<Bone, unsigned> known;
	for (const auto* s : group) {
		const auto offset = m.vertices;
		m.offsets.push_back(offset);
		m.vertices += s->geo.count;
		Require(m.vertices <= 65535, "too-many-vertices");
		m.bound = Around(m.bound, s->bound);
		std::vector<unsigned> now;
		for (const auto& b : s->bones) {
			const auto [it, fresh] = known.try_emplace(b.bone, static_cast<unsigned>(m.bones.size()));
			if (fresh) m.bones.push_back({b.bone, b.bound, {}});
			auto& mine = m.bones[it->second];
			if (!fresh) mine.bound = Around(mine.bound, b.bound);
			for (auto w : b.weights) mine.weights.push_back({static_cast<std::uint16_t>(w.vertex + offset), w.amount});
			Require(mine.weights.size() <= 65535, "too-many-weights");
			now.push_back(it->second);
		}
		for (auto d : s->draws) {
			for (auto& b : d.bones) b = now[b];
			for (auto& v : d.vertices) v = static_cast<std::uint16_t>(v + offset);
			m.draws.push_back(std::move(d));
		}
	}
	Pack(m.draws, palette);
	return m;
}

// A new block. References are noted as they are written.
struct Writer {
	Document::Item item;
	explicit Writer(const char* type) { item.type = type; }
	void Number(std::uint32_t n, unsigned width = 4) { Document::Number(item.bytes, n, width); }
	void Append(View v) { Document::Append(item.bytes, v); }
	void Append(const std::string& s) { Append(View(reinterpret_cast<const std::uint8_t*>(s.data()), s.size())); }
	void String(const std::string& s) { Number(static_cast<std::uint32_t>(s.size())); Append(s); }
	void Ref(unsigned id) { item.links.push_back(item.bytes.size()); Number(id); }
	void Refs(const std::vector<unsigned>& ids) { Number(static_cast<std::uint32_t>(ids.size())); for (auto id : ids) Ref(id); }
	void Bound(const Sphere& s) { for (float f : {s.x, s.y, s.z, s.r}) Document::Real(item.bytes, f); }
	template <typename T> void Values(const std::vector<T>& v) { Append(View(reinterpret_cast<const std::uint8_t*>(v.data()), sizeof(T) * v.size())); }
};

inline Document::Item GeometryBlock(const Merged& m) {
	const auto& g = m.first->geo;
	Writer w("NiTriShapeData");
	std::size_t stream = 0;
	const auto next = [&] {
		for (const auto* s : m.shapes) w.Append(s->geo.streams[stream]);
		++stream;
	};
	const auto channels = static_cast<unsigned>(g.flags >> 16) & 0xffff;
	w.Number(0);
	w.Number(m.vertices, 2);
	w.Number(static_cast<unsigned>(g.flags) & 0xffff, 2);
	w.Number(1, 1);
	next();
	w.Number(channels, 2);
	w.Number(m.first->normals, 1);
	if (m.first->normals) for (int i = channels & 0xf000 ? 3 : 1; i > 0; --i) next();
	w.Bound(m.bound);
	const bool colours = m.first->colours;
	w.Number(colours, 1);
	if (colours) next();
	for (unsigned i = 0; i < (channels & 63); ++i) next();
	w.Number(static_cast<unsigned>(g.flags >> 32), 2);
	w.Number(None);
	triangles::List all;
	for (std::size_t i = 0; i < m.shapes.size(); ++i)
		for (auto v : triangles::Unroll(m.shapes[i]->geo)) all.push_back(static_cast<triangles::Index>(v + m.offsets[i]));
	Require(!all.empty() && all.size() <= 3 * 65535, "too-many-triangles");
	w.Number(static_cast<unsigned>(all.size() / 3), 2);
	w.Number(static_cast<unsigned>(all.size()));
	w.Number(1, 1);
	w.Values(all);
	w.Number(0, 2);
	return std::move(w.item);
}

inline Document::Item SkinDataBlock(const Merged& m, View transform) {
	Writer w("NiSkinData");
	w.Append(transform);
	w.Number(static_cast<unsigned>(m.bones.size()));
	w.Number(1, 1);
	for (const auto& b : m.bones) {
		w.Append(b.bone.bind);
		w.Bound(b.bound);
		w.Number(static_cast<unsigned>(b.weights.size()), 2);
		for (auto v : b.weights) {
			w.Number(v.vertex, 2);
			Document::Real(w.item.bytes, v.amount);
		}
	}
	return std::move(w.item);
}

inline Document::Item PartitionBlock(const Merged& m) {
	Writer w("NiSkinPartition");
	w.Number(static_cast<unsigned>(m.draws.size()));
	for (const auto& d : m.draws) {
		w.Number(static_cast<unsigned>(d.vertices.size()), 2);
		w.Number(static_cast<unsigned>(d.tris.size() / 3), 2);
		w.Number(static_cast<unsigned>(d.bones.size()), 2);
		w.Number(0, 2);
		w.Number(d.each, 2);
		for (auto b : d.bones) w.Number(b, 2);
		w.Number(1, 1);
		w.Values(d.vertices);
		w.Number(1, 1);
		w.Append(d.weights);
		w.Number(1, 1);
		w.Values(d.tris);
		w.Number(1, 1);
		w.Append(d.indices);
	}
	return std::move(w.item);
}

// The joined model, built on the first part's file: its header, its root, everything else new.
class Build {
public:
	explicit Build(const Part& base) : doc_(base.scene, base.links), root_(doc_.root) {}

	void Add(const Part& from, const Merged& m) {
		const auto& s = from.scene;
		const auto& b = s.blocks[m.first->block];
		const auto& instance = s.blocks[b.skin];
		std::vector<unsigned> props, extras, bones;
		for (auto id : b.props) props.push_back(Copy(from, id));
		if (!b.extras.empty()) extras.push_back(Put(Tangents(m)));
		for (const auto& bone : m.bones) bones.push_back(Node(from, bone.bone));
		const auto data = Put(GeometryBlock(m));
		const auto weights = Put(SkinDataBlock(m, s.input.subspan(s.blocks[instance.data].start, 52)));
		const auto cut = Put(PartitionBlock(m));
		Writer skin("NiSkinInstance");
		skin.Ref(weights);
		skin.Ref(cut);
		skin.Ref(root_);
		skin.Refs(bones);
		const auto skinId = Put(std::move(skin.item));
		Writer w("NiTriShape");
		w.String(std::string(b.name));
		w.Refs(extras);
		w.Ref(None);
		w.Number(b.flags, 2);
		w.Append(b.transform);
		w.Refs(props);
		w.Ref(None);
		w.Ref(data);
		w.Ref(skinId);
		w.Number(0, 1);
		shapes_.push_back(Put(std::move(w.item)));
	}

	Bytes Finish(const Block& root) {
		// Shapes before bones, as in the game's files: the engine takes each bone node off the root and
		// frees it (0x00478F9D, 0x00478FCF) while it goes through the children, and a skin that has not
		// been bound to the skeleton by then points at freed nodes.
		auto children = shapes_;
		children.insert(children.end(), nodes_.begin(), nodes_.end());
		Writer list("");
		list.Refs(children);
		auto& item = doc_.items[root_];
		const auto at = root.childrenAt - root.start;
		Document::Splice(item, at, 4 + 4 * root.children.size(), list.item.bytes);
		for (auto link : list.item.links) item.links.push_back(at + link);
		return doc_.Write();
	}

private:
	unsigned Put(Document::Item item) { return doc_.Add(std::move(item), root_); }

	static Document::Item Tangents(const Merged& m) {
		const auto n = m.first->geo.streams.size();
		Writer w("NiBinaryExtraData");
		w.String(std::string(Tangent));
		w.Number(24 * m.vertices);
		for (auto stream : {n - 2, n - 1})
			for (const auto* s : m.shapes) w.Append(s->geo.streams[stream]);
		return std::move(w.item);
	}

	unsigned Node(const Part& from, const Bone& bone) {
		const auto [it, fresh] = known_.try_emplace(bone.name + '\0' + bone.node, 0u);
		if (!fresh) return it->second;
		Writer w("NiNode");
		w.String(bone.name);
		w.Number(0);
		w.Ref(None);
		w.Number(from.scene.blocks[from.scene.root].flags, 2);
		w.Append(bone.node);
		w.Number(0);
		w.Ref(None);
		w.Number(0);
		w.Number(0);
		it->second = Put(std::move(w.item));
		nodes_.push_back(it->second);
		return it->second;
	}

	// A property with what hangs on it. Equal ones are one, as within a file.
	unsigned Copy(const Part& from, unsigned id) {
		const auto [it, fresh] = known_.try_emplace(Content(from, id), 0u);
		if (!fresh) return it->second;
		const auto& s = from.scene;
		const auto& b = s.blocks[id];
		Document::Item item{std::string(b.type), Bytes(s.input.begin() + static_cast<std::ptrdiff_t>(b.start), s.input.begin() + static_cast<std::ptrdiff_t>(b.end)), {}};
		for (auto at = std::lower_bound(from.links.begin(), from.links.end(), b.start); at != from.links.end() && *at < b.end; ++at) {
			item.links.push_back(*at - b.start);
			const auto ref = Document::Word(item, item.links.back());
			if (ref != None) Document::SetWord(item, item.links.back(), Copy(from, ref));
		}
		return it->second = Put(std::move(item));
	}

	Document doc_;
	unsigned root_;
	std::vector<unsigned> nodes_, shapes_;
	std::map<std::string, unsigned> known_;
};

// The parts that can be read and share at least one look, grouped by look in the order of the list.
inline std::vector<Group> Groups(const std::vector<std::unique_ptr<Part>>& parts, std::vector<bool>& covered) {
	std::map<std::string, unsigned> looks;
	for (const auto& p : parts) if (p) for (const auto& s : p->shapes) ++looks[s.look];
	std::vector<Group> groups;
	std::map<std::string, std::size_t> at;
	for (std::size_t i = 0; i < parts.size(); ++i) {
		if (!parts[i]) continue;
		for (const auto& s : parts[i]->shapes) if (looks[s.look] > 1) covered[i] = true;
		if (!covered[i]) continue;
		for (const auto& s : parts[i]->shapes) {
			const auto [it, fresh] = at.try_emplace(s.look, groups.size());
			if (fresh) groups.emplace_back();
			groups[it->second].push_back(&s);
		}
	}
	return groups;
}

// `files`: the parts' bytes in the order of the creature's list.
inline Joined Join(std::span<const View> files, unsigned palette = Palette) {
	Joined out;
	out.covered.assign(files.size(), false);
	try {
		Require(files.size() <= 64, "too-many-parts");
		std::vector<std::unique_ptr<Part>> parts(files.size());
		for (std::size_t i = 0; i < files.size(); ++i) {
			try {
				parts[i] = std::make_unique<Part>(files[i]);
				ReadPart(*parts[i], static_cast<unsigned>(i));
			} catch (Rejected error) {
				parts[i].reset();
				out.reason = error.reason;  // the last one, for the log when nothing joins
			}
		}
		const auto groups = Groups(parts, out.covered);
		if (groups.empty()) {
			if (!std::strcmp(out.reason, "joined")) out.reason = "no-shared-look";
			return out;
		}
		const auto& base = *parts[groups.front().front()->part];
		Build build(base);
		for (const auto& group : groups) {
			const auto m = Merge(group, palette);
			build.Add(*parts[m.first->part], m);
			out.shapesBefore += static_cast<unsigned>(group.size());
			++out.shapesAfter;
			for (const auto* s : group) for (const auto& d : s->draws) out.drawsBefore += d.strips;
			out.drawsAfter += static_cast<unsigned>(m.draws.size());
			out.vertices += m.vertices;
		}
		out.bytes = build.Finish(base.scene.blocks[base.scene.root]);
		Require(SceneData(out.bytes, nullptr, true).blocks.size() > 1, "unreadable");
		out.reason = "joined";
	} catch (Rejected error) {
		out = {};
		out.covered.assign(files.size(), false);
		out.reason = error.reason;
	}
	return out;
}
}  // namespace obng::engine::nif::join
