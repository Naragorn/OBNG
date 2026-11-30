// [Probe] DrawKindCensus (plugin/src/DrawKindCensusLogic.h): the census frames, still against moved, the meshes and
// pairs of the still draws, the classes, the window's line.

#include "Check.h"
#include "DrawKindCensusLogic.h"

#include <memory>
#include <string>

namespace dk = obng::plugin::draw_kind_census;

namespace {
dk::Draw D(std::uint32_t geometry, std::uint32_t data, std::uint32_t shader, std::uint32_t texture, float x, bool skinned = false) {
	dk::Draw d;
	d.geometry = geometry, d.data = data, d.shaderClass = shader, d.texture = texture, d.hasTexturing = texture != 0, d.x = x, d.skinned = skinned;
	return d;
}
}  // namespace

int main() {
	auto c = std::make_unique<dk::Census>();
	Section("Census frames");
	Check(c->Due(0) && c->Due(30) && !c->Due(31), "one frame in 30");

	Section("A first frame: nothing still or moved, only first seen");
	c->Begin();
	c->Note(D(0x100, 0xA, 0x1, 0x50, 0.0f));
	c->Note(D(0x200, 0xA, 0x1, 0x50, 0.0f));
	c->Note(D(0x300, 0xB, 0x2, 0x60, 0.0f, true));
	c->End();
	Check(c->LastFrame().draws == 3 && c->LastFrame().firstSeen == 2 && c->LastFrame().skinned == 1 && c->LastFrame().still == 0, "first seen and skinned");

	Section("The next census frame: still, moved, meshes and pairs");
	c->Begin();
	c->Note(D(0x100, 0xA, 0x1, 0x50, 0.2f));   // still (under half a unit)
	c->Note(D(0x200, 0xA, 0x1, 0x50, 0.0f));   // still, the same mesh and pair
	c->Note(D(0x400, 0xC, 0x1, 0x70, 0.0f));   // first seen
	c->Note(D(0x300, 0xB, 0x2, 0x60, 50.0f, true));  // skinned: never still
	c->End();
	const dk::Frame f = c->LastFrame();
	Check(f.still == 2 && f.stillMeshes == 1 && f.stillPairs == 1 && f.firstSeen == 1 && f.skinned == 1 && f.moved == 0, "two still draws, one mesh, one pair");
	c->Begin();
	c->Note(D(0x100, 0xA, 0x1, 0x50, 10.0f));  // moved
	c->Note(D(0x200, 0xA, 0x1, 0x51, 0.0f));   // still, another texture: a pair of its own
	c->Note(D(0x400, 0xD, 0x1, 0x70, 0.0f));   // still, another mesh
	c->End();
	const dk::Frame g = c->LastFrame();
	Check(g.moved == 1 && g.still == 2 && g.stillMeshes == 2 && g.stillPairs == 2, "moved, and the still ones' meshes and pairs");
	Check(g.stillTextures == 2 && g.stillUntextured == 0, "two base textures, none untextured");
	c->Begin();
	c->Note(D(0x200, 0xA, 0x1, 0x0, 0.0f));  // still, no texturing property
	c->Note(D(0x400, 0xD, 0x1, 0x70, 0.0f));
	c->End();
	Check(c->LastFrame().stillUntextured == 1 && c->LastFrame().stillTextures == 1 && c->LastFrame().stillPairs == 2, "an untextured still draw: its own pair, no texture");

	Section("The window's line");
	char line[1000];
	c->Format(line, sizeof(line));
	const std::string s = line;
	Check(s.find("4 census frames; a frame 3 eye draws") != std::string::npos, "the frames and the draws a frame");
	Check(s.find(" 00000001 2; 00000002 0;") != std::string::npos, "the classes, the commonest first (10 and 2 draws over 4 frames: 2.5 and 0.5, printed to the even)");
	c->NextWindow();
	c->Format(line, sizeof(line));
	Check(std::string(line).find("0 census frames; a frame 0 eye draws") != std::string::npos, "a new window starts at nothing");

	Section("The key set");
	auto set = std::make_unique<dk::KeySet>();
	Check(set->Add(5) && !set->Add(5) && set->Add(6) && set->Size() == 2, "new once");
	Check(set->Add(0) && !set->Add(1), "0 and 1 are one key (the low bit is set)");
	return Failures();
}
