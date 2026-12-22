// [Route] LodMerge (plugin/src/LodMergeLogic.h): the transform into the cell node's space, strips to triangles, the
// grouping by key with the 16-bit limits, the merged arrays (missing normals, colours and uv sets filled), and when a
// cell node is merged.

#include "LodMergeLogic.h"
#include "Check.h"

#define CHECK(condition) Check((condition), #condition)

#include <cmath>
#include <vector>

namespace lm = obng::plugin::lod_merge;

namespace {

bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

lm::Transform TurnZ(float degrees, float tx, float ty, float tz, float s) {
	const float a = degrees * 3.14159265f / 180.0f;
	lm::Transform x;
	x.r[0] = std::cos(a); x.r[1] = -std::sin(a); x.r[2] = 0;
	x.r[3] = std::sin(a); x.r[4] = std::cos(a);  x.r[5] = 0;
	x.r[6] = 0;           x.r[7] = 0;            x.r[8] = 1;
	x.t[0] = tx; x.t[1] = ty; x.t[2] = tz;
	x.s = s;
	return x;
}

void TestTransforms() {
	Section("A point and a normal go into the node's space");
	const lm::Transform node = TurnZ(90, 100, 0, 0, 1);
	const lm::Transform geometry = TurnZ(90, 100, 10, 5, 2);
	const lm::Transform rel = lm::Relative(node, geometry);
	const float p[3] = {1, 0, 0};
	float world[3], viaRel[3], back[3];
	lm::ApplyPoint(geometry, p, world);
	lm::ApplyPoint(rel, p, viaRel);
	lm::ApplyPoint(node, viaRel, back);
	CHECK(Near(back[0], world[0]) && Near(back[1], world[1]) && Near(back[2], world[2]));
	CHECK(Near(rel.s, 2) && Near(rel.t[0], 10) && Near(rel.t[1], 0) && Near(rel.t[2], 5));
	const float n[3] = {0, 0, 3};
	float out[3];
	lm::ApplyNormal(rel, n, out);
	CHECK(Near(out[2], 1) && Near(out[0], 0));
	const float zero[3] = {0, 0, 0};
	lm::ApplyNormal(rel, zero, out);
	CHECK(out[0] == 0 && out[1] == 0 && out[2] == 0);
	lm::Transform flat;
	flat.s = 0;
	CHECK(lm::Relative(flat, geometry).s == 1);
}

void TestStrips() {
	Section("Strips become triangles, the winding alternates, stitches drop");
	const std::uint16_t lengths[2] = {4, 5};
	const std::uint16_t points[9] = {0, 1, 2, 3, 4, 4, 5, 6, 7};
	const auto t = lm::StripsToTriangles(lengths, 2, points);
	const std::vector<std::uint16_t> want = {0, 1, 2, 2, 1, 3, 5, 4, 6, 5, 6, 7};
	CHECK(t == want);
	CHECK(lm::TrianglesInRange(t, 8));
	CHECK(!lm::TrianglesInRange(t, 7));
}

lm::Source Square(const float* points, std::uint32_t key) {
	lm::Source s;
	s.vertices = 4;
	s.points = points;
	s.triangles = {0, 1, 2, 2, 1, 3};
	s.key = {key};
	return s;
}

void TestGrouping() {
	Section("Equal keys share a shape, the limits split it, empty sources stay out");
	static float pts[12] = {0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0};
	std::vector<lm::Source> s = {Square(pts, 1), Square(pts, 2), Square(pts, 1)};
	lm::Source empty;
	empty.key = {1};
	s.push_back(empty);
	auto g = lm::GroupSources(s);
	CHECK(g.size() == 2);
	CHECK(g[0].sources.size() == 2 && g[0].vertices == 8 && g[0].triangles == 4);
	CHECK(g[1].sources.size() == 1);
	std::vector<lm::Source> many(16384 + 1, Square(pts, 7));
	g = lm::GroupSources(many);
	CHECK(g.size() == 2 && g[0].vertices == 65532 && g[1].vertices == 8);
}

void TestMerge() {
	Section("Merged arrays: moved points, offset corners, filled normals, colours and uvs");
	static float pts[12] = {0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0};
	static float nrm[12] = {0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1};
	static float col[16] = {0.5f, 0.5f, 0.5f, 1, 0.5f, 0.5f, 0.5f, 1, 0.5f, 0.5f, 0.5f, 1, 0.5f, 0.5f, 0.5f, 1};
	static float uv[8] = {0, 0, 1, 0, 0, 1, 1, 1};
	lm::Source a = Square(pts, 1), b = Square(pts, 1);
	a.normals = nrm;
	a.colours = col;
	a.uvs = uv;
	a.uvSets = 1;
	b.place = TurnZ(0, 10, 0, 0, 2);
	std::vector<lm::Source> s = {a, b};
	const auto g = lm::GroupSources(s);
	const lm::Merged m = lm::MergeGroup(s, g[0]);
	CHECK(m.points.size() == 24 && Near(m.points[12 + 3], 12));
	CHECK(m.triangles.size() == 12 && m.triangles[6] == 4 && m.triangles[11] == 7);
	CHECK(m.normals.size() == 24 && Near(m.normals[12 + 2], 1));
	CHECK(m.colours.size() == 32 && Near(m.colours[16], 1) && Near(m.colours[0], 0.5f));
	CHECK(m.uvSets == 1 && m.uvs.size() == 16 && Near(m.uvs[2], 1) && Near(m.uvs[8 + 2], 0));
}

void TestWhen() {
	Section("A cell node merges once its count settled, again only when copies arrived");
	lm::NodeState st;
	lm::Observe(st, 0x1000, 5, 100);
	CHECK(!lm::ReadyToMerge(st, 1000, 2000, 5));
	CHECK(lm::ReadyToMerge(st, 2100, 2000, 5));
	CHECK(!lm::ReadyToMerge(st, 2100, 2000, 1));
	lm::Observe(st, 0x1000, 6, 2000);
	CHECK(!lm::ReadyToMerge(st, 3000, 2000, 6));
	st.countAfterMerge = 1;
	st.count = 1;
	CHECK(!lm::ReadyToMerge(st, 9000, 2000, 2));
	lm::Observe(st, 0x1000, 3, 9000);
	CHECK(lm::ReadyToMerge(st, 12000, 2000, 2));
	st.pending = true;
	CHECK(!lm::ReadyToMerge(st, 12000, 2000, 2));
	lm::Observe(st, 0x2000, 3, 12000);
	CHECK(st.countAfterMerge == 0 && !st.pending && st.node == 0x2000);
}

void TestLightingKinds() {
	Section("The lighting property's two classes are merged, each through its own setup");
	// The game's multi-pass property, and the one-pass property [Probe] Lighting30Kinds gives nearly every lit shape
	// (the players' INI has it on): with the first alone no distant cell was merged as played (2026-12-22).
	CHECK(lm::SetupForLighting(0x00A91384) == 0x007DA220);
	CHECK(lm::SetupForLighting(0x00A9576C) == 0x00864400);
	CHECK(lm::SetupForLighting(0x00A92524) == 0);  // BSShaderLightingProperty: no texture sets where the key reads them
	CHECK(lm::SetupForLighting(0) == 0);
}

}  // namespace

int main() {
	TestLightingKinds();
	TestTransforms();
	TestStrips();
	TestGrouping();
	TestMerge();
	TestWhen();
	return Failures();
}
