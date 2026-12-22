#pragma once
#include "NifCollide.h"
#include "NifSkinParts.h"
#include "NifTriangles.h"

// Class C. What PyFFI's "optimize" does to a file on disk, done to a model in memory:
// clean lists and texture paths, equal vertices and equal blocks once, a better order
// of triangles, simpler collision. Look and collision stay within the tolerances of
// NifTriangles.h (0.001 units) and NifCollide.h.
namespace obng::engine::nif::tidy {

// `trees`: the plugin's hook that has the engine build them is in place.
// `bodies`: other files or the engine count on this model's vertices and blocks, so only the
// order of its triangles changes.
struct Options { bool look = true, collision = true, trees = true, distant = false, bodies = false; };
struct Tidied {
	Bytes bytes;
	unsigned vertices = 0, shapes = 0, blocks = 0, fixes = 0, draws = 0;
	collide::Counts collision;
	const char* reason = "unchanged";
};

// Where the parts of a shape or node lie in its bytes as they are now.
struct Fields {
	std::size_t extras, props, collision;
	Fields(const Document::Item& item) : extras(4 + static_cast<std::size_t>(Document::Word(item, 0))) {
		props = extras + 4 + 4 * static_cast<std::size_t>(Document::Word(item, extras)) + 4 + 2 + 52;
		collision = props + 4 + 4 * static_cast<std::size_t>(Document::Word(item, props));
	}
};

inline std::string Folders(Text path) {
	std::string p(path);
	for (auto& c : p) {
		if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
		if (c == '/') c = '\\';
	}
	const auto start = p.find("meshes\\");
	return start == p.npos || !p.ends_with(".nif") ? std::string() : p.substr(start + 7);
}

enum class Kind { None, Bodies, Full, Distant };

// Heads, hair and headgear are bent by .egm and .tri files that count on the order of the
// vertices, and the engine changes bodies and effects block by block. The sky is coloured
// vertex by vertex, and "lod" holds the land. Models lying on the ground are plain.
inline Kind KindOf(Text path) {
	const auto p = Folders(path);
	if (p.empty()) return Kind::None;
	auto kind = p.ends_with("_far.nif") ? Kind::Distant : Kind::Full;
	for (std::size_t at = 0, end; (end = p.find('\\', at)) != p.npos; at = end + 1) {
		const Text folder = Text(p).substr(at, end - at);
		for (Text never : {"menus", "sky", "lockpicking", "lod"})
			if (folder == never) return Kind::None;
		for (Text body : {"creatures", "characters", "magiceffects", "effects"})
			if (folder == body) kind = Kind::Bodies;
		if ((folder == "armor" || folder == "clothes") && !p.ends_with("_gnd.nif")) kind = Kind::Bodies;
	}
	return kind;
}

inline std::string FixedPath(Text path) {
	std::string out;
	for (char c : path) {
		if (c == '\n') out += "\\n";
		else if (c == '\r') out += "\\r";
		else if (c != '/' && c != '\\') out += c;
		else if (out.empty() || out.back() != '\\') out += '\\';
	}
	auto lower = out;
	for (auto& c : lower) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
	const auto at = lower.find("textures\\");
	if (at != lower.npos && at > 0 && lower[at - 1] == '\\') out.erase(0, at);
	return out;
}

// `lists`: empty and repeated entries may go. Bodies and animated models keep every place.
inline unsigned Repairs(const SceneData& s, Document& doc, bool lists) {
	unsigned fixes = 0;
	for (unsigned id = 0; id < s.blocks.size(); ++id) {
		const auto& b = s.blocks[id];
		auto& item = doc.items[id];
		if (b.type == "NiSourceTexture") {
			const auto at = 4 + b.name.size() + 4 + 4 * b.extras.size() + 4 + 1;
			const auto length = Document::Word(item, at);
			const Text path(reinterpret_cast<const char*>(item.bytes.data()) + at + 4, length);
			const auto fixed = FixedPath(path);
			if (fixed == path) continue;
			Document::Splice(item, at + 4, length, View(reinterpret_cast<const std::uint8_t*>(fixed.data()), fixed.size()));
			Document::SetWord(item, at, static_cast<std::uint32_t>(fixed.size()));
			++fixes;
		} else if (b.type == "NiMaterialProperty") {
			const auto at = item.bytes.size() - 4;
			const auto alpha = collide::Real(item.bytes, at);
			if (!(alpha > 1 || alpha < 0)) continue;
			const float clamped = alpha > 1 ? 1.f : 0.f;
			std::memcpy(item.bytes.data() + at, &clamped, 4);
			++fixes;
		} else if (lists && (b.type == "NiNode" || b.mesh)) {
			const Fields f(item);
			auto clean = [&](std::size_t at) {
				std::set<unsigned> seen;
				fixes += doc.Filter(item, at, [&](unsigned ref) { return ref == None || !seen.insert(ref).second; });
			};
			// From the back, so that the places in front stay.
			if (b.type == "NiNode") clean(f.collision + 4);
			clean(f.props);
			clean(f.extras);
		}
	}
	return fixes;
}

// Distant models: nothing collides with them, and their shader takes neither tangents nor gloss.
// PyFFI also takes their alpha and vertex colours. Those can show, so they stay.
inline unsigned Far(const SceneData& s, Document& doc) {
	unsigned gone = 0;
	for (unsigned id = 0; id < s.blocks.size(); ++id) {
		const auto& b = s.blocks[id];
		if (b.type != "NiNode" && !b.mesh) continue;
		auto& item = doc.items[id];
		const Fields f(item);
		if (b.collision != None) { Document::SetWord(item, f.collision, None); ++gone; }
		gone += doc.Filter(item, f.props, [&](unsigned ref) { return ref != None && s.blocks[ref].type == "NiSpecularProperty"; });
		gone += doc.Filter(item, f.extras, [&](unsigned ref) {
			if (ref == None) return false;
			const auto& x = s.blocks[ref];
			return x.type == "BSXFlags" || x.type == "NiStringExtraData" || (x.type == "NiBinaryExtraData" && x.name == Tangent);
		});
	}
	return gone;
}

inline bool Blended(const SceneData& s, const Block& b) {
	for (auto p : b.props)
		if (p != None && s.blocks[p].type == "NiAlphaProperty" && s.input[s.blocks[p].end - 3] & 1) return true;
	return false;
}

// Rewrites a shape's data and tangents after a plan, as plain triangles.
inline void Write(const SceneData& s, Document& doc, unsigned id, const Geometry& all, const triangles::Plan& plan) {
	const auto& b = s.blocks[id];
	const auto& d = s.blocks[b.data];
	const auto& g = d.geo;
	const auto count = static_cast<unsigned>(plan.keep.size());
	auto kept = [&](std::size_t stream) {
		const auto w = all.widths[stream];
		Bytes out(static_cast<std::size_t>(w) * count);
		for (unsigned i = 0; i < count; ++i) std::memcpy(out.data() + i * w, all.streams[stream].data() + plan.keep[i] * w, w);
		return out;
	};
	auto& data = doc.items[b.data];
	Bytes tail;
	const auto points = static_cast<unsigned>(plan.tris.size());
	Document::Number(tail, points / 3, 2);
	Document::Number(tail, points, 4);
	tail.push_back(1);
	Document::Append(tail, View(reinterpret_cast<const std::uint8_t*>(plan.tris.data()), points * 2));
	Document::Number(tail, 0, 2);
	// From the back, so that the places in front stay.
	const auto tailAt = g.trianglesAt - d.start;
	Document::Splice(data, tailAt, data.bytes.size() - tailAt, tail);
	for (auto j = g.streams.size(); j--;)
		Document::Splice(data, static_cast<std::size_t>(g.streams[j].data() - s.input.data()) - d.start, g.streams[j].size(), kept(j));
	const auto n = static_cast<std::uint16_t>(count);
	std::memcpy(data.bytes.data() + g.countAt - d.start, &n, 2);
	data.type = "NiTriShapeData";
	doc.items[id].type = "NiTriShape";
	if (all.streams.size() == g.streams.size()) return;
	auto& extra = doc.items[b.extras.front()];
	const auto size = s.blocks[b.extras.front()].extra.size();
	auto tangents = kept(g.streams.size());
	Document::Append(tangents, kept(g.streams.size() + 1));
	const auto at = extra.bytes.size() - size;
	Document::SetWord(extra, at - 4, static_cast<std::uint32_t>(tangents.size()));
	Document::Splice(extra, at, size, tangents);
}

// Collision that uses the drawn mesh gets a copy, as it is before the change.
inline void Detach(const SceneData& s, Document& doc, unsigned data) {
	const auto copy = doc.Add(Document::Item(doc.items[data]), data);
	for (unsigned id = 0; id < s.blocks.size(); ++id) {
		if (s.blocks[id].type != "bhkNiTriStripsShape") continue;
		auto& item = doc.items[id];
		for (auto at : item.links)
			if (Document::Word(item, at) == data) Document::SetWord(item, at, copy);
	}
}

inline triangles::Plan InPlace(const Geometry& g, bool ordered) {
	triangles::Plan plan;
	plan.tris = triangles::Relist(g, ordered);
	if (!(plan.worth = !plan.tris.empty())) return plan;
	for (unsigned i = 0; i < g.count; ++i) plan.keep.push_back(static_cast<triangles::Index>(i));
	return plan;
}

// The parts of skinned shapes. Returns whether there are skins at all.
inline bool Skins(const SceneData& s, Document& doc, Tidied& out) {
	std::map<unsigned, bool> parts;
	bool any = false;
	for (const auto& b : s.blocks) {
		if (!b.mesh || b.skin == None) continue;
		any = true;
		Require(s.blocks[b.skin].type == "NiSkinInstance", "skin");
		const auto id = s.blocks[b.skin].collision;
		if (id == None) continue;
		Require(s.blocks[id].type == "NiSkinPartition", "skin-part");
		parts[id] |= Blended(s, b);
	}
	skin::Counts counts;
	for (auto [id, ordered] : parts) skin::Tidy(doc.items[id], ordered, counts);
	out.shapes += counts.parts;
	out.draws += counts.draws;
	return any;
}

inline void Shapes(const SceneData& s, Document& doc, const Options& options, Tidied& out) {
	std::vector<unsigned> drawn(s.blocks.size());
	for (const auto& b : s.blocks) if (b.mesh) ++drawn[b.data];
	for (unsigned id = 0; id < s.blocks.size(); ++id) {
		const auto& b = s.blocks[id];
		if (!b.mesh || b.skin != None) continue;
		const auto& d = s.blocks[b.data];
		Require(d.type == (b.type == "NiTriShape" ? "NiTriShapeData" : "NiTriStripsData"), "shape-data");
		if (drawn[b.data] != 1 || d.geo.groups) continue;
		auto geo = d.geo;
		if (!options.distant && !options.bodies && !s.AddTangents(b, geo)) continue;
		const auto plan = options.bodies ? InPlace(geo, Blended(s, b)) : triangles::Tidy(geo, Blended(s, b));
		if (!plan.worth) continue;
		if (s.users[b.data] != 1) Detach(s, doc, b.data);
		Write(s, doc, id, geo, plan);
		++out.shapes;
		if (geo.strips.size() > 1) out.draws += static_cast<unsigned>(geo.strips.size() - 1);
		out.vertices += geo.count - static_cast<unsigned>(plan.keep.size());
	}
}

// Equal properties, textures, vertex data and tangents once. Nodes, shapes and Havok's blocks stay.
inline unsigned Merge(const SceneData& s, Document& doc) {
	auto shareable = [&](unsigned id) {
		const auto& t = doc.items[id].type;
		return t.ends_with("Property") || t == "NiSourceTexture" || t == "NiBinaryExtraData" ||
		       ((t == "NiTriShapeData" || t == "NiTriStripsData") && s.users[id] == 1);
	};
	std::vector<bool> collision(s.blocks.size());
	for (const auto& b : s.blocks)
		if (b.type == "bhkNiTriStripsShape") for (auto data : b.children) collision[data] = true;
	std::vector<bool> gone(s.blocks.size());
	std::vector<unsigned> now(s.blocks.size());
	for (unsigned id = 0; id < now.size(); ++id) now[id] = id;
	unsigned merged = 0;
	// A texture first, then what refers to it.
	for (int pass = 0; pass < 4; ++pass) {
		std::unordered_map<std::string, unsigned> seen;
		const auto before = merged;
		for (unsigned id = 0; id < s.blocks.size(); ++id) {
			if (gone[id] || collision[id] || !shareable(id)) continue;
			const auto& item = doc.items[id];
			std::string key = item.type + '|';
			key.append(reinterpret_cast<const char*>(item.bytes.data()), item.bytes.size());
			const auto [it, fresh] = seen.try_emplace(std::move(key), id);
			if (fresh) continue;
			now[id] = it->second;
			gone[id] = true;
			++merged;
		}
		if (merged == before) break;
		doc.Redirect(now);
	}
	return merged;
}

inline Tidied Tidy(View input, Options options) {
	try {
		std::vector<std::size_t> links;
		const SceneData s(input, &links, true);
		Document doc(s, links);
		// Morphs count on the vertices, and controllers change shapes and properties one by one.
		options.bodies |= s.animated;
		options.distant &= !s.animated;
		Tidied out;
		bool skinned = false;
		if (options.look) {
			if (options.distant) out.fixes += Far(s, doc);
			Shapes(s, doc, options, out);
			skinned = Skins(s, doc, out);
			out.fixes += Repairs(s, doc, !options.bodies);
		}
		if (options.collision && !options.distant && !options.bodies) out.collision = collide::Tidy(s, doc, options.trees);
		if (options.look && !options.bodies && !skinned) out.blocks = Merge(s, doc);
		const auto& c = out.collision;
		if (!(out.fixes + out.shapes + out.blocks + c.boxes + c.trees + c.points + c.repaired)) return out;
		out.bytes = doc.Write();
		const SceneData check(out.bytes, nullptr, true);
		Require(check.blocks[check.root].type == doc.items[doc.root].type, "root-mismatch");
		out.reason = "tidied";
		return out;
	} catch (Rejected e) {
		Tidied out;
		out.reason = e.reason;
		return out;
	}
}
}  // namespace obng::engine::nif::tidy
