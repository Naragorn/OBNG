#include "Check.h"
#include "NifFixture.h"
#include "engine/io/NifJoin.h"

namespace {
using join::Join;

// A body part: shapes of one square each on their own bones, as an exporter writes them.
struct Look {
	std::string texture = "flesh.dds";
	std::vector<std::string> bones{"Spine"};
	float bind = 0;       // moves the bones' bind matrices
	float at = 0;         // where the square lies
	unsigned copies = 1;  // of the four corners
};
struct File {
	std::vector<Look> shapes;
	bool blended = false, moved = false, named = false;
};

struct Body : Fixture {
	std::vector<unsigned> types;
	unsigned next = 0;
	void f32(float f) { std::uint32_t n; std::memcpy(&n, &f, 4); u32(n); }
	void still(float x = 0) { f32(x); for (int i = 1; i < 13; ++i) f32(i == 3 || i == 7 || i == 11 || i == 12); }
	void node(const std::string& name, float x, const std::vector<unsigned>& children) {
		text(name); u32(0); u32(None); u16(14); still(x); u32(0); u32(None);
		u32(static_cast<unsigned>(children.size()));
		for (auto c : children) u32(c);
		u32(0);
	}
	void points(const Look& l) {
		const unsigned n = 4 * l.copies;
		u32(0); u16(n); u16(0); u8(1);
		for (unsigned i = 0; i < n; ++i) { f32(l.at + float(i % 2)); f32(float(i % 4 / 2)); f32(float(i / 4)); }
		u16(1); u8(1);
		for (unsigned i = 0; i < n; ++i) { f32(0); f32(0); f32(1); }
		f32(l.at + .5f); f32(.5f); f32(0); f32(1); u8(0);
		for (unsigned i = 0; i < n; ++i) { f32(l.at); f32(float(i)); }
		u16(0x4000); u32(None); u16(2); u32(6); u8(1);
		for (unsigned i : {0u, 1u, 2u, 2u, 1u, 3u}) u16(i);
		u16(0);
	}
	void skin(const Look& l) {
		const auto n = static_cast<unsigned>(l.bones.size());
		still(); u32(n); u8(1);
		for (unsigned b = 0; b < n; ++b) {
			still(l.bind + float(l.bones[b].size()));
			for (float f : {0.f, 0.f, 0.f, 2.f}) f32(f);
			u16(1); u16(b % 4); f32(1);
		}
	}
	// Corner i hangs on bone i; the draw is one strip.
	void cut(const Look& l) {
		const auto n = static_cast<unsigned>(l.bones.size());
		u32(1); u16(4); u16(2); u16(n); u16(1); u16(1);
		for (unsigned b = 0; b < n; ++b) u16(b);
		u8(1); for (unsigned i = 0; i < 4; ++i) u16(i);
		u8(1); for (unsigned i = 0; i < 4; ++i) f32(1);
		u16(4); u8(1); for (unsigned i = 0; i < 4; ++i) u16(i);
		u8(1); for (unsigned i = 0; i < 4; ++i) u8(i % n);
	}
};

Bytes Write(const File& file) {
	Body f;
	const char* names[] = {"NiNode", "NiTriShape", "NiTriShapeData", "NiSkinInstance", "NiSkinData", "NiSkinPartition",
	                       "NiMaterialProperty", "NiTexturingProperty", "NiSourceTexture", "NiAlphaProperty"};
	std::vector<unsigned> order{0}, top;
	unsigned bones = 0;
	for (const auto& s : file.shapes) bones += static_cast<unsigned>(s.bones.size());
	for (unsigned i = 0; i < bones; ++i) { order.push_back(0); top.push_back(1 + i); }
	for (unsigned i = 0; i < file.shapes.size(); ++i) {
		top.push_back(static_cast<unsigned>(order.size()));
		for (unsigned t : {1, 2, 3, 4, 5, 6, 7, 8}) order.push_back(t);
		if (file.blended) order.push_back(9);
	}
	const std::string signature = "Gamebryo File Format, Version 20.0.0.5\n";
	f.bytes.assign(signature.begin(), signature.end());
	f.u32(0x14000005); f.u8(1); f.u32(11); f.u32(static_cast<unsigned>(order.size())); f.u32(11);
	for (int i = 0; i < 3; ++i) { f.u8(1); f.u8(0); }
	f.u16(10);
	for (auto t : names) f.text(t);
	for (auto t : order) f.u16(t);
	f.u32(0);
	f.node("Scene Root", file.moved ? 1.f : 0.f, top);
	for (const auto& s : file.shapes) for (const auto& b : s.bones) f.node(b, 5, {});
	unsigned bone = 1, id = 1 + bones;
	for (const auto& s : file.shapes) {
		f.text("Body"); f.u32(0); f.u32(None); f.u16(14); f.still();
		f.u32(file.blended ? 3 : 2); f.u32(id + 5); f.u32(id + 6); if (file.blended) f.u32(id + 8);
		f.u32(None); f.u32(id + 1); f.u32(id + 2); f.u8(0);
		f.points(s);
		f.u32(id + 3); f.u32(id + 4); f.u32(0); f.u32(static_cast<unsigned>(s.bones.size()));
		for (std::size_t i = 0; i < s.bones.size(); ++i) f.u32(bone++);
		f.skin(s);
		f.cut(s);
		f.net("skin"); for (int i = 0; i < 14; ++i) f.f32(1);
		f.net(""); f.u32(2); f.u32(7); f.u8(1); f.u32(id + 7); for (int i = 0; i < 3; ++i) f.u32(0); f.u8(0);
		for (int i = 0; i < 6; ++i) f.u8(0);
		f.u32(0);
		f.net(""); f.u8(1); f.text(s.texture); f.u32(None); for (int i = 0; i < 14; ++i) f.u8(1);
		if (file.blended) { f.net(""); f.u16(237); f.u8(0); }
		id += file.blended ? 9 : 8;
	}
	f.u32(1); f.u32(0);
	return f.bytes;
}

// Every triangle as the shader gets it: per corner the vertex' bytes, and each weight with its
// bone's name and bind matrix. Turned to start with its smallest corner.
std::multiset<std::string> Drawn(View bytes) {
	join::Part p(bytes);
	join::ReadPart(p, 0);
	std::multiset<std::string> out;
	for (const auto& s : p.shapes)
		for (const auto& d : s.draws)
			for (std::size_t t = 0; t < d.tris.size(); t += 3) {
				std::string c[3];
				for (int k = 0; k < 3; ++k) {
					const auto v = d.tris[t + k];
					for (std::size_t j = 0; j < s.geo.streams.size(); ++j)
						c[k] += join::Raw(s.geo.streams[j].subspan(d.vertices[v] * s.geo.widths[j], s.geo.widths[j]));
					for (unsigned e = 0; e < d.each; ++e) {
						const auto& bone = s.bones[d.bones[d.indices[v * d.each + e]]].bone;
						c[k] += join::Raw(View(d.weights).subspan(4 * (v * d.each + e), 4)) + bone.name + bone.bind;
					}
				}
				const auto first = std::min_element(c, c + 3) - c;
				out.insert(s.look + c[first] + c[(first + 1) % 3] + c[(first + 2) % 3]);
			}
	return out;
}

// What the engine does with the root's children, in their order: a shape's bones are looked up by the
// name of the node they point at, every node is freed. A shape after one of its nodes reads a freed one.
bool Bindable(View bytes) {
	const SceneData s(bytes, nullptr, true);
	std::set<unsigned> freed;
	for (auto id : s.blocks[s.root].children) {
		if (id == None) continue;
		if (s.blocks[id].skin == None) { freed.insert(id); continue; }
		for (auto bone : s.blocks[s.blocks[id].skin].children) if (freed.contains(bone)) return false;
	}
	return !freed.empty();
}

struct Run {
	std::vector<Bytes> files;
	join::Joined out;
	explicit Run(const std::vector<File>& parts, unsigned palette = join::Palette) {
		for (const auto& p : parts) files.push_back(Write(p));
		Go(palette);
	}
	void Go(unsigned palette = join::Palette) {
		out = Join(std::vector<View>(files.begin(), files.end()), palette);
	}
	bool Same() const {
		std::multiset<std::string> before;
		for (std::size_t i = 0; i < files.size(); ++i) if (out.covered[i]) before.merge(Drawn(files[i]));
		return !out.bytes.empty() && before == Drawn(out.bytes) && Bindable(out.bytes);
	}
	bool Is(const char* reason) const { return out.bytes.empty() && !std::strcmp(out.reason, reason); }
};

const std::vector<bool> Both{true, true};

void Joining() {
	Section("Parts of one look");
	Run two({{{{}}}, {{{.bones = {"Spine", "Arm"}, .at = 3}}}});
	Check(two.Same() && two.out.covered == Both, "both in one model, every corner as it was");
	Check(two.out.shapesBefore == 2 && two.out.shapesAfter == 1 && two.out.drawsBefore == 2 && two.out.drawsAfter == 1, "one shape, one draw");
	const SceneData s(two.out.bytes, nullptr, true);
	unsigned nodes = 0, shapes = 0;
	for (const auto& b : s.blocks) { nodes += b.type == "NiNode"; shapes += b.mesh; }
	Check(nodes == 3 && shapes == 1, "the root and a node a bone, the shared one once");
	join::Part p(two.out.bytes);
	join::ReadPart(p, 0);
	const auto& bound = p.shapes[0].bound;
	Check(std::abs(bound.x - 2) < .01f && bound.r >= 2.5f && bound.r < 2.51f, "the bound holds both");
	Check(p.shapes[0].bones[0].weights.size() == 2 && p.shapes[0].bones[0].weights[1].vertex == 4, "the second part's weights moved along");
	Run again({{{{}}}, {{{}, {.texture = "bone.dds"}}}});
	Check(again.Same() && again.out.shapesAfter == 2, "a part comes with all its shapes");
}

void Palettes() {
	Section("Palettes");
	std::vector<std::string> many[3];
	for (int k = 0; k < 3; ++k) for (int i = 0; i < 10; ++i) many[k].push_back("Bone" + std::to_string(k == 2 ? i : 10 * k + i));
	Run apart({{{{.bones = many[0]}}}, {{{.bones = many[1]}}}, {{{.bones = many[2], .at = 2}}}});
	Check(apart.Same() && apart.out.shapesAfter == 1 && apart.out.drawsAfter == 2, "twenty bones: two draws, equal palettes together");
	Run roomy({{{{.bones = many[0]}}}, {{{.bones = many[1]}}}}, 20);
	Check(roomy.Same() && roomy.out.drawsAfter == 1, "exactly full is allowed");
	Run bent({{{{}}}, {{{.bind = 1, .at = 2}}}});
	Check(bent.Same() && bent.out.drawsAfter == 1, "one bone bound in two ways");
	join::Part p(bent.out.bytes);
	join::ReadPart(p, 0);
	Check(p.shapes[0].bones.size() == 2 && p.shapes[0].bones[0].bone.name == p.shapes[0].bones[1].bone.name, "stays two entries");
}

void Refusals() {
	Section("What stays as it is");
	Check(Run({{{{}}}, {{{.texture = "bone.dds"}}}}).Is("no-shared-look"), "two textures");
	Check(Run({{{{}}}}).Is("no-shared-look") && Run({}).Is("no-shared-look"), "one part, no part");
	Check(Run({{{{}}, true}, {{{}}, true}}).Is("property"), "blended shapes");
	Check(Run({{{{}}, false, true}, {{{}}, false, true}}).Is("root"), "a root that moves its part");
	Run rigid({{{{}}}, {{{}}}});
	rigid.files.assign(2, Scene());
	rigid.Go();
	Check(rigid.Is("not-a-body-part"), "shapes without a skin");
	Run mixed({{{{}}}, {{{}}, true}, {{{.at = 4}}}});
	Check(mixed.Same() && mixed.out.covered == std::vector<bool>{true, false, true}, "one part unfit, the others join");
	Run lone({{{{}}}, {{{.texture = "head.dds"}}}, {{{.at = 4}}}});
	Check(lone.Same() && lone.out.covered == std::vector<bool>{true, false, true}, "a part that shares nothing stays a part");
	Run big({{{{.copies = 9000}}}, {{{.copies = 9000}}}});
	Check(big.Is("too-many-vertices") && big.out.covered == std::vector<bool>(2), "more points than an index reaches");
}

void Broken() {
	Section("Broken files");
	Run run({{{{}}}, {{{.at = 2}}}});
	const auto whole = run.files[1];
	bool fine = true;
	for (std::size_t size = 0; size < whole.size(); ++size) {
		run.files[1].assign(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(size));
		run.Go();
		fine &= run.out.bytes.empty() && !run.out.covered[0];
	}
	Check(fine, "cut anywhere: nothing is joined");
	for (std::size_t at = 0; at < whole.size(); ++at)
		for (unsigned value : {0u, 1u, 255u}) {
			run.files[1] = whole;
			run.files[1][at] = static_cast<std::uint8_t>(value);
			run.Go();
			if (!run.out.bytes.empty()) fine &= run.Same();
		}
	Check(fine, "any byte changed: refused, or joined as it reads");
}
}  // namespace

int main() {
	Joining();
	Palettes();
	Refusals();
	Broken();
	return Failures();
}
