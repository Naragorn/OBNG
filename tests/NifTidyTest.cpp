#include "Check.h"
#include "NifFixture.h"
#include "engine/io/NifScenery.h"
#include "engine/io/NifTidy.h"

#include <set>

namespace {
using tidy::Tidy;

float Get(View b, std::size_t at) {
	float f;
	std::memcpy(&f, b.data() + at, 4);
	return f;
}

// The corners of every triangle, each turned to start with its smallest corner.
std::multiset<std::string> Drawn(const SceneData& s) {
	std::multiset<std::string> out;
	for (const auto& b : s.blocks) {
		if (!b.mesh) continue;
		const auto& g = s.blocks[b.data].geo;
		const auto tris = triangles::Unroll(g);
		for (std::size_t i = 0; i < tris.size(); i += 3) {
			std::string c[3];
			for (int k = 0; k < 3; ++k)
				for (std::size_t j = 0; j < g.streams.size(); ++j)
					c[k].append(reinterpret_cast<const char*>(g.streams[j].data()) + tris[i + k] * g.widths[j], g.widths[j]);
			const auto first = std::min_element(c, c + 3) - c;
			out.insert(c[first] + c[(first + 1) % 3] + c[(first + 2) % 3]);
		}
	}
	return out;
}

struct Raw : Fixture {
	void f32(float f) { std::uint32_t n; std::memcpy(&n, &f, 4); u32(n); }
	void head(std::initializer_list<const char*> types, std::initializer_list<unsigned> order) {
		const std::string signature = "Gamebryo File Format, Version 20.0.0.5\n";
		bytes.assign(signature.begin(), signature.end());
		u32(0x14000005); u8(1); u32(11); u32(static_cast<unsigned>(order.size())); u32(11);
		for (int i = 0; i < 3; ++i) { u8(1); u8(0); }
		u16(static_cast<unsigned>(types.size()));
		for (auto t : types) text(t);
		for (auto i : order) u16(i);
		u32(0);
	}
};

enum class Look { Box, Inward, Bent, Layer };

// Root, a body with a packed mesh of a box from (1,2,3) to (3,5,7), its data.
// Points 8 and 9 repeat points 0 and 7. `grid` adds loose triangles for a search tree.
Bytes Hull(Look look, unsigned motion = 7, unsigned grid = 0, unsigned claimed = 0) {
	Raw f;
	f.head({"hkPackedNiTriStripsData", "bhkPackedNiTriStripsShape", "bhkRigidBody", "bhkCollisionObject", "NiNode"}, {0, 1, 2, 3, 4});
	std::vector<std::array<unsigned, 3>> tris;
	for (int axis = 0; axis < 3; ++axis)
		for (int side = 0; side < 2; ++side) {
			const unsigned u = 1u << (axis + 1) % 3, v = 1u << (axis + 2) % 3, at = side ? 1u << axis : 0u;
			tris.push_back({at, at | u, at | u | v});
			tris.push_back({at, at | u | v, at | v});
			if ((side == 0) != (look == Look::Inward))
				for (auto t = tris.end() - 2; t != tris.end(); ++t) std::swap((*t)[1], (*t)[2]);
		}
	for (auto& t : tris) for (auto& i : t) if (&t == &tris.back()) i = i == 0 ? 8 : i == 7 ? 9 : i;
	for (unsigned i = 0; i < grid; ++i) tris.push_back({i % 8, (i + 1) % 8, (i + 3) % 8});
	f.u32(static_cast<unsigned>(tris.size()));
	for (const auto& t : tris) { for (auto i : t) f.u16(i); f.u16(0); for (int k = 0; k < 3; ++k) f.f32(0); }
	f.u32(10);
	for (unsigned p : {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 0u, 7u}) {
		f.f32(p & 1 ? 3.f : look == Look::Bent && p == 4 ? 1.5f : 1.f); f.f32(p & 2 ? 5.f : 2.f); f.f32(p & 4 ? 7.f : 3.f);
	}
	f.u16(1); f.u32(look == Look::Layer ? 2 : 1); f.u32(claimed ? claimed : 10); f.u32(9);
	f.u32(0); f.u32(0); f.f32(0.1f); f.u32(0);
	for (int i = 0; i < 4; ++i) f.f32(i < 3);
	f.f32(0.1f);
	for (int i = 0; i < 4; ++i) f.f32(i < 3);
	f.u32(0);
	f.u32(1); f.u32(1);
	for (int i = 0; i < 51; ++i) f.u32(0);
	f.u8(motion); for (int i = 0; i < 15; ++i) f.u8(0);
	f.u32(0); f.u32(0);
	f.u32(4); f.u16(1); f.u32(2);
	f.text("Root"); f.u32(0); f.u32(None); f.u16(14);
	for (int i = 0; i < 13; ++i) f.f32(i == 3 || i == 7 || i == 11 || i == 12);
	f.u32(0); f.u32(3); f.u32(0); f.u32(0);
	f.u32(1); f.u32(4);
	return f.bytes;
}

void Meshes() {
	for (bool strip : {false, true}) {
		const auto src = Scene(false, false, false, 0, strip);
		const auto out = Tidy(src, {});
		Check(!out.bytes.empty(), "equal vertex data is shared");
		if (out.bytes.empty()) continue;
		const SceneData a(src), b(out.bytes);
		std::set<unsigned> used;
		unsigned shapes = 0;
		for (const auto& x : b.blocks) if (x.mesh) { used.insert(x.data); ++shapes; }
		Check(shapes == 2 && used.size() == 1, "both shapes use one mesh");
		Check(Drawn(a) == Drawn(b), "the same triangles, wound the same way");
		Check(Tidy(out.bytes, {}).bytes.empty(), "reaches a fixed point");
	}
}

Geometry Grid(unsigned n, std::vector<float>& points, bool doubled) {
	Geometry g;
	for (unsigned y = 0; y <= n; ++y) for (unsigned x = 0; x <= n; ++x) points.insert(points.end(), {float(x), float(y), 0});
	if (doubled) for (unsigned i = 0; i < 3 * (n + 1); ++i) points.push_back(points[i] + 0.0001f);
	g.count = static_cast<unsigned>(points.size() / 3);
	g.widths = {12};
	g.streams = {View(reinterpret_cast<const std::uint8_t*>(points.data()), points.size() * 4)};
	auto at = [&](unsigned x, unsigned y) { return static_cast<std::uint16_t>(doubled && !y && x % 2 ? (n + 1) * (n + 1) + x : y * (n + 1) + x); };
	for (unsigned k = 0; k < n * n; ++k) {
		const unsigned i = k * 37 % (n * n), x = i % n, y = i / n;
		g.indices.insert(g.indices.end(), {at(x, y), at(x + 1, y), at(x, y + 1), at(x + 1, y), at(x + 1, y + 1), at(x, y + 1)});
	}
	return g;
}

void Order() {
	std::vector<float> points;
	const auto g = Grid(20, points, true);
	const auto plan = triangles::Tidy(g, false);
	Check(plan.worth && plan.keep.size() == 21 * 21, "vertices within the tolerance once, unused ones gone");
	Check(plan.tris.size() == g.indices.size(), "every triangle once");
	Check(triangles::Transforms(plan.tris, g.count) * 2 < triangles::Transforms(triangles::Unroll(g), g.count), "half the vertex work");
	auto corners = [](const triangles::List& tris, auto name) {
		std::multiset<std::array<unsigned, 3>> out;
		for (std::size_t i = 0; i < tris.size(); i += 3) {
			std::array<unsigned, 3> t{name(tris[i]), name(tris[i + 1]), name(tris[i + 2])};
			std::rotate(t.begin(), std::min_element(t.begin(), t.end()), t.end());
			out.insert(t);
		}
		return out;
	};
	const auto first = triangles::Same(g);
	Check(corners(triangles::Unroll(g), [&](unsigned i) { return unsigned(first[i]); }) ==
	      corners(plan.tris, [&](unsigned i) { return unsigned(plan.keep[i]); }), "the same triangles after all");
	const auto blended = triangles::Tidy(g, true);
	const auto was = triangles::Unroll(g);
	bool same = blended.tris.size() == was.size();
	for (std::size_t i = 0; same && i < was.size(); ++i) same = blended.keep[blended.tris[i]] == first[was[i]];
	Check(same, "a blended mesh keeps its order");
	points[4] = std::numeric_limits<float>::quiet_NaN();
	Check(!triangles::Tidy(g, false).worth, "a value that is no number leaves the mesh alone");
}

void Boxes() {
	const auto src = Hull(Look::Box);
	const auto out = Tidy(src, {});
	Check(out.collision.boxes == 1 && !out.bytes.empty(), "a box mesh becomes a box");
	if (out.bytes.empty()) return;
	const SceneData s(out.bytes);
	bool box = false, moved = false, old = false;
	for (const auto& b : s.blocks) {
		if (b.type == "bhkBoxShape") {
			box = Get(s.input, b.start + 16) == 1 && Get(s.input, b.start + 20) == 1.5f && Get(s.input, b.start + 24) == 2;
			Check(s.input[b.start] == 9, "the material stays");
		}
		if (b.type == "bhkConvexTransformShape")
			moved = Get(s.input, b.start + 68) == 2 && Get(s.input, b.start + 72) == 3.5f && Get(s.input, b.start + 76) == 5;
		old |= b.type == "bhkPackedNiTriStripsShape" || b.type == "hkPackedNiTriStripsData";
	}
	Check(box && moved && !old, "its size, its place, and the mesh gone");
	Check(Tidy(out.bytes, {}).bytes.empty(), "a box stays a box");
	Check(!Tidy(Hull(Look::Inward), {}).collision.boxes, "a room stays hollow");
	Check(!Tidy(Hull(Look::Bent), {}).collision.boxes, "a bent box stays a mesh");
	Check(!Tidy(Hull(Look::Layer), {}).collision.boxes, "a part on another layer stays a mesh");
}

void Trees() {
	const auto src = Hull(Look::Box, 7, 8);
	const auto out = Tidy(src, {});
	Check(out.collision.trees == 1 && out.collision.points == 2, "a fixed mesh gets a tree and loses equal points");
	if (!out.bytes.empty()) {
		const SceneData s(out.bytes);
		unsigned mesh = None, tree = None, body = None;
		for (unsigned i = 0; i < s.blocks.size(); ++i) {
			if (s.blocks[i].type == "bhkPackedNiTriStripsShape") mesh = i;
			if (s.blocks[i].type == "bhkMoppBvTreeShape") tree = i;
			if (s.blocks[i].type == "bhkRigidBody") body = i;
		}
		Check(mesh < tree && tree < body && s.blocks[tree].data == mesh && s.blocks[body].data == tree, "parts before what uses them");
		Check(s.input[s.blocks[mesh].start + 6] == 8, "the part counts its points");
		Check(Tidy(out.bytes, {}).bytes.empty(), "one tree is enough");
	}
	for (unsigned more = 0; more < 12; ++more) {
		std::vector<std::size_t> links;
		Document doc(SceneData(src, &links), links);
		for (unsigned i = 0; i < more; ++i) doc.Add({"BSXFlags", Bytes(8), {}}, 0);
		collide::PutTree(doc, 2, 1, 9);
		Check(Document::Word(doc.items[2], 0) == 5 + more, "the body finds its tree whatever room the list had");
	}
	Check(!Tidy(src, {true, true, false, false}).collision.trees, "no tree without the engine's help");
	Check(!Tidy(Hull(Look::Box, 2, 8), {}).collision.trees, "a moving body gets none");
	Check(Tidy(src, {true, false, true, false}).bytes.empty(), "collision switched off");
	const auto wrong = Tidy(Hull(Look::Box, 7, 8, 6), {});
	Check(wrong.collision.repaired == 1 && wrong.collision.points == 2, "a wrong count is put right first");
}

void Broken() {
	for (const auto& src : {Hull(Look::Box, 7, 8), Scene(false, false, false, 4), Scene(false, false, false, 0, true)}) {
		bool all = true;
		for (std::size_t i = 0; i < src.size(); ++i) all &= Tidy(View(src).first(i), {}).bytes.empty();
		Check(all, "refuse all truncated copies");
		// Any byte wrong: refused or still a readable model, never a crash.
		for (std::size_t i = 0; i < src.size(); ++i)
			for (std::uint8_t x : {0x01, 0x80, 0xff}) {
				auto bad = src;
				bad[i] ^= x;
				const auto out = Tidy(bad, {});
				if (!out.bytes.empty()) (void)SceneData(out.bytes);
			}
	}
}

// Two parts: four strips over five vertices, then one plain list. The numbers of the vertices,
// their weights and the bones have to come out as they went in.
void SkinParts() {
	Raw f;
	f.u32(2);
	const std::vector<std::vector<unsigned>> strips{{0, 1, 2, 3}, {2, 3, 4}, {4, 3, 3, 1}, {0, 2, 4}};
	f.u16(5); f.u16(6); f.u16(2); f.u16(4); f.u16(1); f.u16(7); f.u16(9);
	f.u8(1); for (unsigned i = 0; i < 5; ++i) f.u16(10 + i);
	f.u8(1); for (unsigned i = 0; i < 5; ++i) f.f32(float(i));
	for (const auto& s : strips) f.u16(static_cast<unsigned>(s.size()));
	f.u8(1); for (const auto& s : strips) for (auto i : s) f.u16(i);
	f.u8(1); for (unsigned i = 0; i < 5; ++i) f.u8(i % 2);
	const auto second = f.bytes.size();
	f.u16(3); f.u16(1); f.u16(0); f.u16(0); f.u16(0); f.u8(0); f.u8(0); f.u8(1); f.u16(0); f.u16(1); f.u16(2); f.u8(0);
	Document::Item item{"NiSkinPartition", f.bytes, {}};
	skin::Counts counts;
	skin::Tidy(item, true, counts);
	Check(counts.parts == 1 && counts.draws == 3, "four strips become one draw");
	Reader r{item.bytes};
	Check(r.Word() == 2, "both parts are there");
	const auto part = skin::Read(r);
	const triangles::List want{0, 1, 2, 2, 1, 3, 2, 3, 4, 0, 2, 4};
	Check(part.geo.strips.empty() && part.geo.indices == want && part.geo.triangles == 4, "the same triangles, the empty ones gone");
	const auto head = [&](const Bytes& b) { return Bytes(b.begin() + 14, b.begin() + 14 + 4 + 1 + 10 + 1 + 20 - 4); };
	Check(head(item.bytes) == head(f.bytes), "bones, vertices and weights stay");
	Check(Bytes(item.bytes.end() - static_cast<std::ptrdiff_t>(f.bytes.size() - second + 6), item.bytes.end()) ==
	      Bytes(f.bytes.begin() + static_cast<std::ptrdiff_t>(second - 6), f.bytes.end()), "palette and second part stay");
	auto broken = f.bytes;
	broken.resize(broken.size() - 1);
	Document::Item cut{"NiSkinPartition", broken, {}};
	bool refused = false;
	try { skin::Tidy(cut, true, counts); } catch (Rejected) { refused = true; }
	Check(refused && cut.bytes == broken, "a cut part is refused untouched");
}

// A node moved by a transform controller, over a shape with two strips.
Bytes Animated(unsigned keys = 2) {
	Raw f;
	f.head({"NiNode", "NiTransformController", "NiTransformInterpolator", "NiTransformData", "NiTriStrips", "NiTriStripsData"}, {0, 1, 2, 3, 4, 5});
	auto object = [&](unsigned controller) {
		f.text("Part"); f.u32(0); f.u32(controller); f.u16(14);
		for (int i = 0; i < 13; ++i) f.f32(i == 3 || i == 7 || i == 11 || i == 12);
		f.u32(0); f.u32(None);
	};
	object(1); f.u32(1); f.u32(4); f.u32(0);
	f.u32(None); f.u16(8); for (int i = 0; i < 4; ++i) f.f32(1); f.u32(0); f.u32(2);
	for (int i = 0; i < 8; ++i) f.f32(0);
	f.u32(3);
	f.u32(1); f.u32(4); f.u32(1); f.u32(2); for (int i = 0; i < 4; ++i) f.f32(0); f.u32(0); f.u32(0);
	f.u32(keys); f.u32(3); for (int i = 0; i < 2 * 7; ++i) f.f32(0);
	f.u32(0);
	object(None); f.u32(5); f.u32(None); f.u8(0);
	f.u32(0); f.u16(5); f.u8(0); f.u8(0); f.u8(1);
	for (float x : {0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 1.f, 0.f, 1.f, 1.f, 0.f, 0.f, 0.f, 0.f}) f.f32(x);
	f.u16(0); f.u8(0); for (int i = 0; i < 4; ++i) f.f32(1);
	f.u8(0); f.u16(0x4000); f.u32(None); f.u16(2); f.u16(2); f.u16(3); f.u16(3); f.u8(1);
	for (unsigned i : {0u, 1u, 2u, 2u, 1u, 3u}) f.u16(i);
	f.u32(1); f.u32(0);
	return f.bytes;
}

void Moving() {
	const auto src = Animated();
	const auto out = Tidy(src, {});
	Check(out.draws == 1 && out.vertices == 0 && out.blocks == 0, "an animated model only gets its strips joined");
	if (!out.bytes.empty()) {
		const SceneData s(out.bytes, nullptr, true);
		Check(s.animated && s.blocks[5].geo.count == 5, "vertices nothing draws stay, a morph may count them");
		Check(Drawn(SceneData(src, nullptr, true)) == Drawn(s), "the same triangles");
	}
	Check(scenery::Merge(src).bytes.empty(), "and its shapes are never joined");
	Check(Tidy(Animated(3), {}).bytes.empty(), "a wrong number of keys is refused");
	bool all = true;
	for (std::size_t i = 0; i < src.size(); ++i) all &= Tidy(View(src).first(i), {}).bytes.empty();
	Check(all, "refuse all truncated copies");
}

// Blocks the engine keeps hold of: each is read to its last byte, and marks the file as living.
void Living() {
	auto read = [](Text type, const Raw& f) {
		Reader r{f.bytes};
		r.count = 9;
		r.moving = true;
		Block b;
		b.type = type;
		return particles::Read(r, b) && r.live && r.pos == f.bytes.size();
	};
	Raw spring;
	spring.u32(2); spring.u32(1); spring.u32(2); spring.u32(1);
	for (int i = 0; i < 9; ++i) spring.f32(0);
	Check(read("bhkStiffSpringConstraint", spring), "a spring");
	for (auto [kind, floats] : {std::pair{1u, 20}, {2u, 31}, {6u, 35}, {7u, 30}, {8u, 9}}) {
		Raw f;
		f.u32(2); f.u32(1); f.u32(2); f.u32(1);
		f.u32(kind); f.u32(2); f.u32(1); f.u32(2); f.u32(1);
		for (int i = 0; i < floats + 2; ++i) f.f32(0);
		Check(read("bhkMalleableConstraint", f), "a joint inside a soft one");
	}
	Raw cloud;
	cloud.u32(0); cloud.u16(2); cloud.u8(0); cloud.u8(0); cloud.u8(0); cloud.u16(0); cloud.u8(0);
	for (int i = 0; i < 4; ++i) cloud.f32(1);
	cloud.u8(0); cloud.u16(0x4000); cloud.u32(None);
	cloud.u8(1); cloud.f32(1); cloud.f32(1); cloud.u16(0);
	for (int i = 0; i < 4; ++i) cloud.u8(0);
	for (int i = 0; i < 2 * 7; ++i) cloud.f32(0);
	cloud.u8(0); cloud.u32(0);
	Check(read("NiPSysData", cloud), "particles without vertices yet");
	bool refused = false;
	try { read("NiPSysUnheardOfModifier", spring); } catch (Rejected) { refused = true; }
	Check(refused, "an unknown modifier is refused");
}

void Names() {
	Check(tidy::FixedPath("Data/Textures//a\nb.dds") == "Textures\\a\\nb.dds", "slashes, a lost letter and a leading folder");
	Check(tidy::FixedPath("textures\\a.dds") == "textures\\a.dds", "a good path stays");
	Check(tidy::FixedPath("mytextures\\a.dds") == "mytextures\\a.dds", "a folder that only ends like it");
	using tidy::Kind;
	for (auto p : {"meshes\\sky\\clouds.nif", "meshes\\landscape\\lod\\60.00.00.32.nif", "meshes\\menus\\a.nif", "meshes\\a.kf", "a.nif", ""})
		Check(tidy::KindOf(p) == Kind::None, p);
	for (auto p : {"meshes\\armor\\iron\\helmet.nif", "Meshes/Characters/Hair/a.nif", "meshes\\moo\\armor\\a.nif"}) Check(tidy::KindOf(p) == Kind::Bodies, p);
	for (auto p : {"meshes\\armor\\iron\\helmet_gnd.nif", "Meshes\\Weapons\\Iron\\Dagger.NIF"}) Check(tidy::KindOf(p) == Kind::Full, p);
	Check(tidy::KindOf("Meshes\\X_FAR.nif") == Kind::Distant, "distant models");
}
}  // namespace

int main() {
	Meshes();
	Order();
	Boxes();
	Trees();
	Broken();
	SkinParts();
	Moving();
	Living();
	Names();
	return Failures();
}
