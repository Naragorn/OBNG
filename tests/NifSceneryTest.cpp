#include "Check.h"
#include "NifFixture.h"
#include "engine/io/NifScenery.h"

namespace {
std::size_t At(View whole, View part) { return static_cast<std::size_t>(part.data() - whole.data()); }

void Put(Bytes& b, std::size_t at, float f) { std::memcpy(b.data() + at, &f, 4); }

float Get(View b, std::size_t at) {
	float f;
	std::memcpy(&f, b.data() + at, 4);
	return f;
}

// The second shape turned a quarter about z, moved and doubled in size.
Bytes Turned(bool strip, unsigned tangent = 0) {
	auto src = Scene(false, false, false, tangent, strip);
	SceneData s(src);
	const auto at = At(src, s.blocks[3].transform);
	const float t[] = {10, 20, 30, 0, -1, 0, 1, 0, 0, 0, 0, 1, 2};
	for (int i = 0; i < 13; ++i) Put(src, at + 4 * i, t[i]);
	return src;
}

void BakesPlacement(bool strip) {
	const auto src = Turned(strip);
	const auto original = src;
	Check(Merge(src).bytes.empty(), "the strict merge keeps differing transforms apart");
	const auto out = scenery::Merge(src);
	Check(src == original, "input never mutated");
	Check(out.removed == 1 && !out.bytes.empty(), "a turned sibling joins");
	if (out.bytes.empty()) return;
	SceneData s(out.bytes);
	const auto& geo = s.blocks[2].geo;
	// Vertex 1 of the second shape is (1,0,0): turned to (0,1,0), doubled, moved.
	const auto v = geo.streams[0].subspan(5 * 12, 12);
	Check(Get(v, 0) == 10 && Get(v, 4) == 22 && Get(v, 8) == 30, "vertex lands where the transform put it");
	Check(Get(geo.streams[0], 12) == 1, "the first shape's vertices stay bit for bit");
	Check(scenery::Merge(out.bytes).bytes.empty(), "reaches a fixed point");
}

void Tangents() {
	auto src = Turned(false, 4);
	SceneData s(src);
	const auto at = At(src, s.blocks[7].extra);
	Put(src, at, 1); Put(src, at + 4, 0); Put(src, at + 8, 0);
	const auto out = scenery::Merge(src);
	Check(out.removed == 1, "tangent shapes join");
	if (out.bytes.empty()) return;
	SceneData d(out.bytes);
	for (const auto& b : d.blocks)
		if (b.type == "NiBinaryExtraData")
			Check(Get(b.extra, 48) == 0 && Get(b.extra, 52) == 1, "tangents turn without moving or growing");
}

void Refusals() {
	const auto base = Turned(false);
	SceneData s(base);
	auto refused = [&](std::size_t at, float f) {
		auto v = base;
		Put(v, at, f);
		return scenery::Merge(v).bytes.empty();
	};
	const auto t = At(base, s.blocks[3].transform);
	Check(refused(t + 4 * 11, -1), "mirrored placement");
	Check(refused(t + 4 * 11, 2), "sheared placement");
	Check(refused(t + 4 * 12, 0), "zero scale");
	Check(refused(t, std::numeric_limits<float>::quiet_NaN()), "non-finite placement");
	Check(refused(t, 5000), "distant parts stay separate");
	Check(scenery::Merge(base, {1e9, 1}).removed == 1 && scenery::Merge(base, {1, 1}).removed == 0, "radius limit");
	auto hidden = base;
	hidden[t - 2] |= 1;
	Check(scenery::Merge(hidden).bytes.empty(), "hidden shape");
	bool all = true;
	for (unsigned i = 0; i < base.size(); ++i) all &= scenery::Merge(View(base).first(i)).bytes.empty();
	Check(all, "refuse all truncated copies");
}

void Paths() {
	Check(scenery::PathAllowed("Meshes\\Architecture\\Bruma\\BrumaMagesGuild01.NIF"), "building");
	Check(scenery::PathAllowed("data/meshes/rocks/a.nif"), "slashes and a leading folder");
	for (auto p : {"meshes\\armor\\iron\\a.nif", "meshes\\Creatures\\Rat\\rat.nif", "meshes\\characters\\_male\\skeleton.nif",
	               "meshes\\architecture\\a_far.nif", "meshes\\markerxheading.nif", "meshes\\a.kf", "textures\\a.nif", ""})
		Check(!scenery::PathAllowed(p), p);
	Check(scenery::PathAllowed("meshes\\mymod\\skyline\\a.nif"), "a folder that only starts like a special one");
}
}  // namespace

int main() {
	BakesPlacement(false);
	BakesPlacement(true);
	Tangents();
	Refusals();
	Paths();
	Check(scenery::Merge(Scene(false, false, true)).bytes.empty(), "skin refused");
	Check(scenery::Merge(Scene(false, false, false, 3)).bytes.empty(), "shared extra data refused");
	return Failures();
}
