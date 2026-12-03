// The occlusion culler's decisions (plugin/src/OcclusionCullLogic.h): the
// settings' bounds and what blocks the culler, the second eye's view, both
// eyes' rectangles and their triangles, the camera gate, the verdict table,
// the decision per draw, the batches in flight and the reading of their
// results, and the summary line.

#include "Check.h"
#include "OcclusionCullLogic.h"

#include <cmath>
#include <cstring>
#include <string>

namespace cull = obng::plugin::occlusion_cull;
namespace oc = obng::plugin::occlusion;
using cull::Batch;
using cull::Camera;
using cull::Cameras;
using cull::Decided;
using cull::Decision;
using cull::DrawKind;
using cull::EyeRects;
using cull::Read;
using cull::Ring;
using cull::Settings;
using cull::Stats;
using cull::Table;
using cull::TestKind;
using cull::Verdict;
using oc::Bound;
using oc::RectKind;
using oc::Viewport;

namespace {

// The view of 0x00762640 for a camera looking along +y with x to the right
// and z up (the probe test's), the translation row zero.
void LookAlongY(float view[16]) {
	std::memset(view, 0, 16 * sizeof(float));
	view[0] = 1.0f;
	view[9] = 1.0f;
	view[6] = 1.0f;
	view[15] = 1.0f;
}

// A symmetric frustum with tangents 1, near 10, far 1000.
void Perspective(float proj[16]) {
	std::memset(proj, 0, 16 * sizeof(float));
	const float n = 10.0f;
	const float f = 1000.0f;
	proj[0] = 1.0f;
	proj[5] = 1.0f;
	proj[10] = f / (f - n);
	proj[11] = 1.0f;
	proj[14] = -(f * n) / (f - n);
}

const Viewport kPort0{0, 0, 800, 600, 0.0f, 1.0f};
const Viewport kPort1{800, 0, 800, 600, 0.0f, 1.0f};
const float kOrigin[3] = {1000.0f, 2000.0f, 3000.0f};

Bound At(float x, float y, float z, float radius) {
	return Bound{{kOrigin[0] + x, kOrigin[1] + y, kOrigin[2] + z}, radius};
}

bool Near(float a, float b, float tolerance = 0.01f) {
	return std::fabs(a - b) <= tolerance;
}

struct Scene {
	float view0[16];
	float view1[16];
	float proj[16];
	Viewport ports[2];
	Scene() {
		LookAlongY(view0);
		const float offset[3] = {4.5f, 0.0f, 0.0f};  // eye 1 to the right
		cull::SecondEyeView(view0, offset, view1);
		Perspective(proj);
		ports[0] = kPort0;
		ports[1] = kPort1;
	}
	TestKind Rects(const Bound& b, float margin, EyeRects* out, RectKind kinds[2], std::uint32_t eyes = 2) const {
		return cull::RectsFor(b, kOrigin, view0, view1, proj, ports, margin, out, kinds, eyes);
	}
};

void TestSettings() {
	Section("The INI values are bounded");
	Check(cull::MaxAgeFromIni(0) == 1 && cull::MaxAgeFromIni(-3) == 1, "max age below one reads as one");
	Check(cull::MaxAgeFromIni(2) == 2 && cull::MaxAgeFromIni(8) == 8, "one to eight as given");
	Check(cull::MaxAgeFromIni(9) == 8 && cull::MaxAgeFromIni(1000) == 8, "above eight capped");
	Check(cull::MarginFromIni(-1) == 0 && cull::MarginFromIni(0) == 0, "a negative margin reads as none");
	Check(cull::MarginFromIni(2) == 2 && cull::MarginFromIni(64) == 64 && cull::MarginFromIni(65) == 64, "margins to 64 pixels");

	Section("What blocks the culler, in order");
	Check(std::string(cull::BlockedBy(false, false, false, false)).find("StereoDraw") != std::string::npos, "without the route: no eye data");
	Check(std::string(cull::BlockedBy(false, true, true, true)).find("StereoDraw") != std::string::npos, "the route's absence comes first");
	Check(std::string(cull::BlockedBy(true, true, false, false)) == "[Probe] PassSteps", "the pass steps hold the finish and Do_RenderShape");
	Check(std::string(cull::BlockedBy(true, false, true, false)) == "[Probe] ConstantUploads", "the uploads probe holds the finish");
	Check(std::string(cull::BlockedBy(true, false, false, true)) == "[Probe] Occlusion", "the probe holds both entries");
	Check(cull::BlockedBy(true, false, false, false) == nullptr, "the route on, no probe: the culler may run");
}

void TestSecondEyeView() {
	Section("Eye 1's view is eye 0's with the translation row moved along the axes");
	float view0[16];
	LookAlongY(view0);
	view0[12] = 1.0f;
	view0[13] = 2.0f;
	view0[14] = 3.0f;
	float view1[16];
	const float offset[3] = {4.5f, 0.0f, 0.0f};
	cull::SecondEyeView(view0, offset, view1);
	Check(Near(view1[12], 1.0f - 4.5f) && Near(view1[13], 2.0f) && Near(view1[14], 3.0f), "the right axis is x: _41 moves by the offset");
	bool rest = true;
	for (int i = 0; i < 12; ++i) {
		rest = rest && view1[i] == view0[i];
	}
	Check(rest && view1[15] == view0[15], "the axes and _44 unchanged");
	const float up[3] = {0.0f, 0.0f, 2.0f};
	cull::SecondEyeView(view0, up, view1);
	Check(Near(view1[12], 1.0f) && Near(view1[13], 2.0f - 2.0f) && Near(view1[14], 3.0f), "an offset along the up axis moves _42");
}

void TestRects() {
	Section("A rectangle grows by the margin and stays inside the port");
	oc::ScreenRect r{100.0f, 100.0f, 200.0f, 200.0f, 0.5f};
	cull::Inflate(&r, 4.0f, kPort0);
	Check(r.left == 96.0f && r.top == 96.0f && r.right == 204.0f && r.bottom == 204.0f && r.depth == 0.5f, "four pixels on every side, depth kept");
	oc::ScreenRect edge{1.0f, 598.0f, 799.0f, 600.0f, 0.5f};
	cull::Inflate(&edge, 4.0f, kPort0);
	Check(edge.left == 0.0f && edge.top == 594.0f && edge.right == 800.0f && edge.bottom == 600.0f, "clamped to the port");

	Section("Both eyes' rectangles of a bound");
	const Scene scene;
	EyeRects rects;
	RectKind kinds[2];
	Check(scene.Rects(At(0.0f, 100.0f, 0.0f, 10.0f), 0.0f, &rects, kinds) == TestKind::kTest && rects.has[0] && rects.has[1],
	      "a bound ahead of both eyes: two rectangles");
	Check(kinds[0] == RectKind::kTestable && kinds[1] == RectKind::kTestable, "both testable");
	Check(rects.rect[0].left >= 0.0f && rects.rect[0].right <= 800.0f && rects.rect[1].left >= 800.0f && rects.rect[1].right <= 1600.0f,
	      "each rectangle lies in its eye's port");
	Check(rects.rect[1].left < rects.rect[0].left + 800.0f, "eye 1, to the right of eye 0, sees the bound further left in its port");
	EyeRects plain;
	RectKind plainKinds[2];
	scene.Rects(At(0.0f, 100.0f, 0.0f, 10.0f), 0.0f, &plain, plainKinds);
	EyeRects wide;
	RectKind wideKinds[2];
	scene.Rects(At(0.0f, 100.0f, 0.0f, 10.0f), 3.0f, &wide, wideKinds);
	Check(wide.rect[0].left == plain.rect[0].left - 3.0f && wide.rect[0].right == plain.rect[0].right + 3.0f &&
	          wide.rect[1].top == plain.rect[1].top - 3.0f && wide.rect[1].bottom == plain.rect[1].bottom + 3.0f,
	      "the margin widens both");
	// A bound at the left edge: eye 0 (x -100..-98 over y 99..101) reaches into its port, eye 1, 4.5 units to the
	// right (x -104.5..-102.5), does not: every corner's x/y is below -1.
	Check(scene.Rects(At(-99.0f, 100.0f, 0.0f, 1.0f), 0.0f, &rects, kinds) == TestKind::kAtEdge && rects.has[0] && !rects.has[1] &&
	          kinds[1] == RectKind::kOutsideFrustum,
	      "a bound at the left edge: eye 0's rectangle only, eye 1 outside - at the edge, no test");

	Section("A rectangle that reaches a port's edge proves nothing about the part beyond it");
	// The tower flicker (2026-12-01): a test sees only the part of a bound inside the port; a hidden result for it
	// says nothing of the part beyond the edge, which the next frame's turn brings in.
	Check(scene.Rects(At(-60.0f, 100.0f, 0.0f, 20.0f), 0.0f, &rects, kinds) == TestKind::kAtEdge && rects.has[0] && rects.has[1] &&
	          rects.rect[0].left == 0.0f,
	      "a bound across eye 0's left edge: at the edge, both rectangles kept (the see-through list reads them)");
	Check(scene.Rects(At(0.0f, 100.0f, 70.0f, 40.0f), 0.0f, &rects, kinds) == TestKind::kAtEdge && rects.rect[0].top == 0.0f,
	      "across the top edge: at the edge");
	Check(scene.Rects(At(0.0f, 100.0f, -70.0f, 40.0f), 0.0f, &rects, kinds) == TestKind::kAtEdge && rects.rect[0].bottom == 600.0f,
	      "across the bottom edge: at the edge");
	Check(scene.Rects(At(70.0f, 100.0f, 0.0f, 20.0f), 0.0f, &rects, kinds) == TestKind::kAtEdge && rects.rect[1].right == 1600.0f,
	      "across both eyes' right edges (eye 1's port ends at 1600): at the edge");
	// Wholly inside without a margin; the margin then takes it to the nearest edge of either port.
	EyeRects inside;
	RectKind insideKinds[2];
	Check(scene.Rects(At(-38.0f, 100.0f, 0.0f, 1.0f), 0.0f, &inside, insideKinds) == TestKind::kTest, "a small bound well inside both: tested");
	float toEdge = 1e9f;
	for (int eye = 0; eye < 2; ++eye) {
		const Viewport& p = scene.ports[eye];
		const oc::ScreenRect& r = inside.rect[eye];
		const float gaps[4] = {r.left - static_cast<float>(p.x), r.top - static_cast<float>(p.y), static_cast<float>(p.x + p.width) - r.right,
		                       static_cast<float>(p.y + p.height) - r.bottom};
		for (float g : gaps) {
			toEdge = g < toEdge ? g : toEdge;
		}
	}
	Check(toEdge > 1.0f, "the small bound keeps a gap to every edge");
	Check(scene.Rects(At(-38.0f, 100.0f, 0.0f, 1.0f), toEdge, &rects, kinds) == TestKind::kAtEdge,
	      "the same bound with a margin that grows it to the edge: at the edge");
	Check(scene.Rects(At(-38.0f, 100.0f, 0.0f, 1.0f), toEdge - 1.0f, &rects, kinds) == TestKind::kTest, "a pixel less: tested");
	Check(scene.Rects(At(-99.0f, 100.0f, 0.0f, 1.0f), 0.0f, &rects, kinds, 1) == TestKind::kAtEdge,
	      "the flat game: eye 0 at its edge is at the edge");
	Check(scene.Rects(At(0.0f, 100.0f, 0.0f, 10.0f), 0.0f, &rects, kinds, 1) == TestKind::kTest && rects.has[0] && !rects.has[1],
	      "the flat game: a bound inside eye 0 is tested, eye 1 counts as never there");
	Check(scene.Rects(At(-500.0f, 100.0f, 0.0f, 1.0f), 0.0f, &rects, kinds) == TestKind::kBothOutside && !rects.has[0] && !rects.has[1],
	      "a bound beside both frustums: nothing to draw");
	Check(scene.Rects(At(0.0f, 5.0f, 0.0f, 10.0f), 0.0f, &rects, kinds) == TestKind::kNone && kinds[0] == RectKind::kCrossesNear,
	      "a bound around the camera: no rectangle encloses it");
	Check(scene.Rects(At(0.0f, 100.0f, 0.0f, 0.0f), 0.0f, &rects, kinds) == TestKind::kNone && kinds[0] == RectKind::kNoBound, "no bound: none");
	Scene badPort;
	badPort.ports[1] = Viewport{800, 0, 0, 600, 0.0f, 1.0f};
	Check(badPort.Rects(At(0.0f, 100.0f, 0.0f, 10.0f), 0.0f, &rects, kinds) == TestKind::kNone && kinds[1] == RectKind::kViewport,
	      "an eye port without area: none, whatever the other eye");

	Section("The rectangles as triangles");
	scene.Rects(At(0.0f, 100.0f, 0.0f, 10.0f), 0.0f, &rects, kinds);
	float vertices[cull::kMaxRectVertices * 4];
	Check(cull::RectTriangles(rects, vertices) == 12, "two rectangles: twelve vertices");
	float quad[16];
	oc::QuadVertices(rects.rect[0], quad);
	Check(std::memcmp(vertices, quad, 4 * sizeof(float)) == 0 && std::memcmp(vertices + 4, quad + 4, 4 * sizeof(float)) == 0 &&
	          std::memcmp(vertices + 8, quad + 8, 4 * sizeof(float)) == 0,
	      "the first triangle is the quad's corners 0, 1, 2");
	Check(std::memcmp(vertices + 12, quad + 8, 4 * sizeof(float)) == 0 && std::memcmp(vertices + 16, quad + 4, 4 * sizeof(float)) == 0 &&
	          std::memcmp(vertices + 20, quad + 12, 4 * sizeof(float)) == 0,
	      "the second is 2, 1, 3");
	oc::QuadVertices(rects.rect[1], quad);
	Check(std::memcmp(vertices + 24, quad, 4 * sizeof(float)) == 0, "then eye 1's rectangle");
	rects.has[0] = false;
	Check(cull::RectTriangles(rects, vertices) == 6 && std::memcmp(vertices, quad, 4 * sizeof(float)) == 0, "one rectangle: six vertices, eye 1's");
}

void TestCameraGate() {
	Section("The camera of a pass and the gate");
	float view[16];
	LookAlongY(view);
	const float inverseRow[3] = {10.0f, 20.0f, 30.0f};
	const float noOrigin[3] = {0.0f, 0.0f, 0.0f};
	const Camera c = cull::CameraOf(view, inverseRow, noOrigin);
	Check(c.position[0] == 10.0f && c.position[1] == 20.0f && c.position[2] == 30.0f, "the position is the inverse view's row 4");
	// The render is camera-relative: the inverse view's row 4 is 0 0 0 in every pass (the trace of 2026-12-01, 80
	// passes), and the camera's place in the world is the engine's origin 0x00B3F92C. Without it the gate's move
	// never refused anything - a teleport kept every hidden verdict.
	const float zero[3] = {0.0f, 0.0f, 0.0f};
	const float here[3] = {-191766.0f, -34301.0f, 309.0f};
	const float there[3] = {-191766.0f, -34151.0f, 309.0f};
	const Camera before = cull::CameraOf(view, zero, here);
	const Camera after = cull::CameraOf(view, zero, there);
	Check(before.position[0] == -191766.0f && before.position[2] == 309.0f, "the position is the origin plus row 4");
	Check(!cull::MotionAllows(after, before, 100.0f, cull::CosOfDegrees(10.0f)), "150 units in the world, row 4 zero both times: refused");
	Check(c.direction[0] == 0.0f && c.direction[1] == 1.0f && c.direction[2] == 0.0f, "the direction is the view's column 2");
	Camera moved = c;
	moved.position[0] += 60.0f;
	moved.position[2] += 80.0f;
	Check(cull::MotionAllows(moved, c, 100.0f, cull::CosOfDegrees(10.0f)), "moved 100 units: allowed at a 100-unit gate");
	moved.position[0] += 1.0f;
	Check(!cull::MotionAllows(moved, c, 100.0f, cull::CosOfDegrees(10.0f)), "a hair further: refused");
	Camera turned = c;
	turned.direction[0] = std::sin(9.0f * 3.14159265f / 180.0f);
	turned.direction[1] = std::cos(9.0f * 3.14159265f / 180.0f);
	Check(cull::MotionAllows(turned, c, 100.0f, cull::CosOfDegrees(10.0f)), "turned 9 degrees: allowed at a 10-degree gate");
	turned.direction[0] = std::sin(11.0f * 3.14159265f / 180.0f);
	turned.direction[1] = std::cos(11.0f * 3.14159265f / 180.0f);
	Check(!cull::MotionAllows(turned, c, 100.0f, cull::CosOfDegrees(10.0f)), "turned 11 degrees: refused");
	Settings gate;
	Check(gate.minTurnCosine == cull::CosOfDegrees(10.0f) && gate.maxTurnDegrees == 10.0f, "the settings hold the default gate's cosine");
	Check(!cull::MotionAllows(turned, c, gate.maxMoveUnits, gate.minTurnCosine), "the kept cosine refuses the 11 degrees as the computed one");
	gate.SetMaxTurn(12.0f);
	Check(gate.maxTurnDegrees == 12.0f && gate.minTurnCosine == cull::CosOfDegrees(12.0f) && cull::MotionAllows(turned, c, gate.maxMoveUnits, gate.minTurnCosine),
	      "SetMaxTurn takes the cosine again: 11 degrees pass a 12-degree gate");

	Section("The camera ring keeps the last frames' cameras by frame number");
	Cameras cameras;
	Camera a;
	a.position[0] = 1.0f;
	Camera b;
	b.position[0] = 2.0f;
	cameras.Set(5, a);
	cameras.Set(5 + cull::kCameraRing, b);
	Check(cameras.At(5).position[0] == 2.0f, "a frame a ring later takes the slot");
	cameras.Set(6, a);
	Check(cameras.At(6).position[0] == 1.0f && cameras.At(5).position[0] == 2.0f, "neighbours keep their own");
}

void TestTable() {
	Section("The verdict table claims, finds and records");
	Table table;
	Verdict* v = table.Claim(0x1000, 1);
	Check(v != nullptr && v->geometry == 0x1000 && v->seenFrame == 0 && v->hiddenFrame == 0, "a new geometry gets an empty slot");
	v->seenFrame = 1;
	Check(table.Claim(0x1000, 2) == v, "the same geometry finds its slot");
	Check(table.Find(0x1000) == v && table.Find(0x2000) == nullptr, "find without claiming");
	table.Record(0x2000, 1, true);
	Check(table.Find(0x2000) == nullptr, "a result for an unknown geometry claims nothing");
	table.Record(0x1000, 3, true);
	Check(v->hiddenFrame == 3, "a hidden result sets the verdict's frame");
	table.Record(0x1000, 2, false);
	Check(v->hiddenFrame == 3, "an older visible result does not clear a newer hidden one");
	table.Record(0x1000, 3, false);
	Check(v->hiddenFrame == 0, "a visible result of the same frame clears it");
	table.Record(0x1000, 4, true);
	table.Record(0x1000, 2, true);
	Check(v->hiddenFrame == 4, "an older hidden result does not move the frame back");

	Section("Collisions: the probe length, then a stale slot");
	Table crowded;
	const std::uint32_t home = Table::Home(0x3000);
	// Fill the whole probe run with geometries that never leave.
	for (std::uint32_t i = 0; i < cull::kProbeLength; ++i) {
		Verdict& slot = crowded.slots[(home + i) & (cull::kTableSlots - 1)];
		slot.geometry = 0x80000000u + i;
		slot.seenFrame = 100;
	}
	Check(crowded.Claim(0x3000, 100) == nullptr, "no free slot within the probe length: null");
	crowded.slots[(home + 7) & (cull::kTableSlots - 1)].seenFrame = 100 - cull::kStaleFrames - 1;
	Verdict* taken = crowded.Claim(0x3000, 100);
	Check(taken == &crowded.slots[(home + 7) & (cull::kTableSlots - 1)] && taken->geometry == 0x3000 && taken->hiddenFrame == 0,
	      "a slot not asked about for long is taken and cleared");
	Check(crowded.Find(0x80000007u) == nullptr, "the evicted geometry is gone");
}

void TestDecide() {
	Section("The decision for one draw");
	Settings settings;
	settings.maxAge = 2;
	Cameras cameras;
	Camera still;
	still.direction[1] = 1.0f;
	for (std::uint32_t f = 0; f < cull::kCameraRing; ++f) {
		cameras.Set(f, still);
	}
	Stats stats;
	Table table;
	Decided d = cull::Decide(table, 0x1000, 1, TestKind::kTest, settings, cameras, &stats);
	Check(d.decision == Decision::kDraw && d.newThisFrame && d.verdict != nullptr && d.verdict->seenFrame == 1, "no verdict yet: drawn, new this frame");
	Decided again = cull::Decide(table, 0x1000, 1, TestKind::kTest, settings, cameras, &stats);
	Check(again.decision == Decision::kDraw && !again.newThisFrame && again.verdict == d.verdict, "the same frame again: the kept decision, not new");
	table.Record(0x1000, 1, true);
	Check(cull::Decide(table, 0x1000, 2, TestKind::kTest, settings, cameras, &stats).decision == Decision::kSkip, "hidden one frame ago: skipped");
	Check(cull::Decide(table, 0x1000, 3, TestKind::kTest, settings, cameras, &stats).decision == Decision::kSkip, "two frames: still within max age");
	Check(cull::Decide(table, 0x1000, 4, TestKind::kTest, settings, cameras, &stats).decision == Decision::kDraw, "three frames: too old, drawn");
	Check(cull::Decide(table, 0x1000, 4, TestKind::kTest, settings, cameras, &stats).decision == Decision::kDraw && d.verdict->decision == Decision::kDraw,
	      "the frame's decision is kept");
	table.Record(0x1000, 4, true);
	Check(cull::Decide(table, 0x1000, 5, TestKind::kNone, settings, cameras, &stats).decision == Decision::kDraw,
	      "a hidden verdict but no rectangle this frame: drawn");
	cull::Decide(table, 0x2000, 5, TestKind::kTest, settings, cameras, &stats);
	table.Record(0x2000, 5, true);
	Check(cull::Decide(table, 0x2000, 6, TestKind::kAtEdge, settings, cameras, &stats).decision == Decision::kDraw,
	      "a hidden verdict one frame old, the rectangle now at a port's edge: drawn (the part beyond the edge was never tested)");
	Check(cull::Decide(table, 0x1000, 6, TestKind::kBothOutside, settings, cameras, &stats).decision == Decision::kSkipFrustum,
	      "outside both frustums: skipped without a verdict");
	Check(cull::Decide(table, 0x5000, 6, TestKind::kBothOutside, settings, cameras, &stats).decision == Decision::kSkipFrustum,
	      "also for a geometry never seen");
	Camera moved = still;
	moved.position[0] = 500.0f;
	cameras.Set(7, moved);
	table.Record(0x1000, 6, true);
	Check(cull::Decide(table, 0x1000, 7, TestKind::kTest, settings, cameras, &stats).decision == Decision::kDraw && stats.motionBlocked == 1,
	      "hidden, but the camera moved too far since: drawn and counted");
	{
		// The decision reads the settings' kept cosine: a turn of 11 degrees is refused at 10 and passes at 12.
		Table turnTable;
		Cameras turnCameras;
		Camera before{};
		before.direction[1] = 1.0f;
		Camera after = before;
		after.direction[0] = std::sin(11.0f * 3.14159265f / 180.0f);
		after.direction[1] = std::cos(11.0f * 3.14159265f / 180.0f);
		turnCameras.Set(20, before);
		turnCameras.Set(21, after);
		turnCameras.Set(22, after);  // a frame's decision is kept within the frame: the second gate is asked a frame later
		Settings turnSettings = settings;
		cull::Stats turnStats;
		cull::Decide(turnTable, 0x9000, 20, TestKind::kTest, turnSettings, turnCameras, &turnStats);
		turnTable.Record(0x9000, 20, true);
		Check(cull::Decide(turnTable, 0x9000, 21, TestKind::kTest, turnSettings, turnCameras, &turnStats).decision == Decision::kDraw && turnStats.motionBlocked == 1,
		      "hidden, the camera turned 11 degrees at a 10-degree gate: drawn and counted");
		turnSettings.SetMaxTurn(12.0f);
		Check(cull::Decide(turnTable, 0x9000, 22, TestKind::kTest, turnSettings, turnCameras, &turnStats).decision == Decision::kSkip &&
		          turnStats.motionBlocked == 1,
		      "the same turn at a 12-degree gate, the verdict still young enough: skipped");
	}
	Table full;
	const std::uint32_t home = Table::Home(0x7000);
	for (std::uint32_t i = 0; i < cull::kProbeLength; ++i) {
		full.slots[(home + i) & (cull::kTableSlots - 1)].geometry = 0x90000000u + i;
		full.slots[(home + i) & (cull::kTableSlots - 1)].seenFrame = 1;
	}
	Decided none = cull::Decide(full, 0x7000, 1, TestKind::kTest, settings, cameras, &stats);
	Check(none.decision == Decision::kDraw && !none.newThisFrame && none.verdict == nullptr && stats.tableFull == 1, "no slot: drawn, counted");

	Section("The counts by kind");
	Stats counts;
	const RectKind testable[2] = {RectKind::kTestable, RectKind::kTestable};
	const RectKind near[2] = {RectKind::kTestable, RectKind::kCrossesNear};
	const RectKind noBound[2] = {RectKind::kNoBound, RectKind::kNoBound};
	const RectKind port[2] = {RectKind::kViewport, RectKind::kViewport};
	cull::Count(&counts, DrawKind::kShape, Decision::kDraw, TestKind::kTest, true, testable);
	cull::Count(&counts, DrawKind::kShape, Decision::kDraw, TestKind::kTest, false, testable);
	cull::Count(&counts, DrawKind::kSkinned, Decision::kSkip, TestKind::kTest, true, testable);
	cull::Count(&counts, DrawKind::kDirectShape, Decision::kSkipFrustum, TestKind::kBothOutside, true, testable);
	cull::Count(&counts, DrawKind::kDirectStrips, Decision::kDraw, TestKind::kNone, true, near);
	cull::Count(&counts, DrawKind::kDirectStrips, Decision::kDraw, TestKind::kNone, true, noBound);
	cull::Count(&counts, DrawKind::kDirectStrips, Decision::kDraw, TestKind::kNone, true, port);
	cull::Count(&counts, DrawKind::kDirectStrips, Decision::kDraw, TestKind::kNone, false, port);
	Stats edges;
	cull::Count(&edges, DrawKind::kShape, Decision::kDraw, TestKind::kAtEdge, true, testable);
	cull::Count(&edges, DrawKind::kShape, Decision::kDraw, TestKind::kAtEdge, false, testable);
	Check(edges.atEdge == 1 && edges.kinds[static_cast<int>(DrawKind::kShape)].untestable == 0 && edges.Draws() == 2,
	      "a rectangle at a port's edge: counted once per new geometry, apart from the untestable");
	const cull::KindCounts& shapes = counts.kinds[static_cast<int>(DrawKind::kShape)];
	Check(shapes.draws == 2 && shapes.repeats == 1 && shapes.skipped == 0, "shapes: two draws, one a repeat");
	Check(counts.kinds[static_cast<int>(DrawKind::kSkinned)].skipped == 1, "a skinned skip");
	Check(counts.kinds[static_cast<int>(DrawKind::kDirectShape)].skippedFrustum == 1, "a frustum skip");
	const cull::KindCounts& strips = counts.kinds[static_cast<int>(DrawKind::kDirectStrips)];
	Check(strips.untestable == 3 && counts.untestableNear == 1 && counts.untestableNoBound == 1 && counts.untestableViewport == 1,
	      "untestable once per new geometry, by its first reason");
	Check(counts.Draws() == 8 && counts.Skipped() == 2, "the totals");
}

void TestRingAndCollect() {
	Section("The batches in flight");
	Ring ring;
	bool lost = false;
	Batch& b1 = ring.Begin(1, &lost);
	Check(!lost && b1.frame == 1 && b1.count == 0 && !b1.pending, "a fresh batch");
	b1.count = 2;
	b1.pending = true;
	Batch& b2 = ring.Begin(2, &lost);
	Check(!lost && &b2 != &b1, "the next frame takes another batch");
	b2.count = 1;
	b2.pending = true;
	Check(ring.OldestPending() == &b1, "the oldest pending batch first");
	Batch& wrapped = ring.Begin(1 + cull::kBatches, &lost);
	Check(lost && &wrapped == &b1 && wrapped.count == 0 && !wrapped.pending, "a ring later the same slot: the pending batch is lost");
	Check(ring.DropAll() == 1 && !b2.pending && ring.OldestPending() == nullptr, "a device reset drops every pending batch and says how many");
	Check(ring.DropAll() == 0, "nothing pending: nothing dropped");

	Section("Reading the results, oldest first, stopping at the first not ready");
	Ring r;
	Table table;
	Stats stats;
	Batch& a = r.Begin(1, &lost);
	a.tests[0].geometry = 0x1000;
	a.tests[1].geometry = 0x2000;
	a.tests[1].skipped = true;
	a.tests[0].skipped = true;
	a.count = 2;
	a.pending = true;
	Batch& b = r.Begin(2, &lost);
	b.tests[0].geometry = 0x3000;
	b.count = 1;
	b.pending = true;
	table.Claim(0x1000, 1);
	table.Claim(0x2000, 1);
	table.Claim(0x3000, 2);
	int reads = 0;
	cull::Collect(&r, &table, &stats, [&](const Batch& batch, std::uint32_t test, std::uint32_t* pixels) {
		++reads;
		if (batch.frame == 1 && test == 0) {
			*pixels = 0;
			return Read::kDone;
		}
		if (batch.frame == 1 && test == 1) {
			*pixels = 40;
			return Read::kDone;
		}
		return Read::kNotYet;
	});
	Check(reads == 3 && a.cursor == 2 && !a.pending && b.pending && b.cursor == 0, "batch 1 read whole, batch 2 not ready yet");
	Check(table.Find(0x1000)->hiddenFrame == 1 && table.Find(0x2000)->hiddenFrame == 0, "the results went to the table");
	Check(stats.resultsHidden == 1 && stats.resultsVisible == 1 && stats.skipsConfirmed == 1 && stats.skipsUnconfirmed == 1,
	      "the counts: one skip confirmed hidden, one unconfirmed");
	cull::Collect(&r, &table, &stats, [&](const Batch&, std::uint32_t, std::uint32_t*) { return Read::kFailed; });
	Check(!b.pending && stats.batchesLost == 1 && table.Find(0x3000)->hiddenFrame == 0, "a failed read drops the batch");
	cull::Collect(&r, &table, &stats, [&](const Batch&, std::uint32_t, std::uint32_t*) { return Read::kDone; });
	Check(stats.resultsHidden == 1 && stats.resultsVisible == 1, "nothing pending: nothing read");
}

void TestSummary() {
	Section("The summary line");
	Stats s;
	s.eyePasses = 10;
	s.passesWithoutEyes = 1;
	s.kinds[static_cast<int>(DrawKind::kShape)].draws = 1000;
	s.kinds[static_cast<int>(DrawKind::kShape)].skipped = 300;
	s.kinds[static_cast<int>(DrawKind::kShape)].skippedFrustum = 100;
	s.kinds[static_cast<int>(DrawKind::kShape)].repeats = 50;
	s.kinds[static_cast<int>(DrawKind::kSkinned)].draws = 200;
	s.kinds[static_cast<int>(DrawKind::kSkinned)].untestable = 20;
	s.untestableNear = 20;
	s.testsIssued = 600;
	s.resultsHidden = 400;
	s.resultsVisible = 150;
	s.batchesLost = 2;
	s.motionBlocked = 5;
	s.skipsConfirmed = 380;
	s.skipsUnconfirmed = 20;
	s.skippedAtRecord = 300;
	s.firstOfListKept = 20;
	s.deviceResets = 1;
	s.decideTicks = 20000;
	s.endTestsTicks = 30000;
	s.collectTicks = 10000;
	s.passTicks = 400000;
	Settings settings;
	char line[1200];
	Check(cull::FormatSummary(s, settings, 1000.0, 777, line, sizeof(line)) > 0, "written");
	std::string text(line);
	Check(text.find("Route: occlusion cull - 10 eye passes (1 without eye data, 0 flat, 0 into other targets)") == 0, "the head");
	Check(text.find("per pass 120 draws, 40 skipped (33 %), 10 outside both frustums, 2 untestable (near 2, no bound 0, viewport 0), 0 at a port's edge (drawn untested), 5 repeats") !=
	          std::string::npos,
	      "per pass, the shares");
	Check(text.find("shapes 100 drawn 40 skipped skinned 20 drawn 0 skipped;") != std::string::npos, "by kind, kinds without draws left out");
	Check(text.find("; 30 skips a pass decided at the pass record, 2 hidden list leaders drawn; tests 60 a pass (0 beyond capacity, 0 table full), results 400 hidden / 150 visible, "
	                "2 batches lost, 5 verdicts refused by the camera gate, 1 device resets") != std::string::npos,
	      "the tests, the record skips, the list leaders and the resets");
	Check(text.find("; skips tested in their own pass: 380 confirmed hidden, 20 unconfirmed (5 %, the popping's upper bound)") != std::string::npos,
	      "the skips confirmed by their own pass's test");
	Check(text.find("per pass: decide 2.000 ms, end tests 3.000 ms, collect 1.000 ms, eye pass 40.000 ms") != std::string::npos, "the cost per pass");
	Check(text.find("; totals qpc 777 passes 10 draws 1200 skipped 400 tests 600 hidden 400 visible 150 skipsConfirmed 380 skipsUnconfirmed 20 passMs 400.000 cullMs 60.000") !=
	          std::string::npos,
	      "the totals for the summary tool");
	cull::FormatSummary(s, settings, 0.0, 778, line, sizeof(line));
	text = line;
	Check(text.find("ticks: decide 20000, end tests 30000, collect 10000, eye pass 400000") != std::string::npos, "ticks without a calibration");
	Check(text.find("skipsConfirmed 380 skipsUnconfirmed 20 passMs 0.000 cullMs 0.000") != std::string::npos, "the totals without a calibration: no milliseconds");
	Stats empty;
	cull::FormatSummary(empty, Settings{}, 1000.0, 0, line, sizeof(line));
	Check(std::string(line).find("0 eye passes") != std::string::npos && std::string(line).find("(0 %)") != std::string::npos, "nothing divides by zero");
}

void TestFlat() {
	Section("The flat game: one camera, the render target as the port");
	Viewport ports[2];
	cull::FlatPorts(1920, 1080, ports);
	Check(ports[0].x == 0 && ports[0].y == 0 && ports[0].width == 1920 && ports[0].height == 1080 && ports[0].minZ == 0.0f && ports[0].maxZ == 1.0f,
	      "the first port is the target");
	Check(ports[1].width == 0 && ports[1].height == 0, "the second port has no area");
	Scene scene;
	scene.ports[1] = ports[1];  // the single pass's second port gone, as in the flat game
	EyeRects rects;
	RectKind kinds[2];
	Check(scene.Rects(At(0.0f, 100.0f, 0.0f, 10.0f), 0.0f, &rects, kinds, 1) == TestKind::kTest && rects.has[0] && !rects.has[1] &&
	          kinds[0] == RectKind::kTestable && kinds[1] == RectKind::kOutsideFrustum,
	      "one eye: the bound's rectangle in eye 0 alone, eye 1 never projected");
	Check(scene.Rects(At(0.0f, 100.0f, 0.0f, 10.0f), 0.0f, &rects, kinds, 2) == TestKind::kNone && kinds[1] == RectKind::kViewport,
	      "two eyes against a second port without area: untestable, as before");
	Check(scene.Rects(At(-500.0f, 100.0f, 0.0f, 1.0f), 0.0f, &rects, kinds, 1) == TestKind::kBothOutside, "one eye, the bound beside the view: outside");
	Check(scene.Rects(At(0.0f, 5.0f, 0.0f, 10.0f), 0.0f, &rects, kinds, 1) == TestKind::kNone && kinds[0] == RectKind::kCrossesNear,
	      "one eye, the bound at the camera: none");
	float vertices[cull::kMaxRectVertices * 4];
	scene.Rects(At(0.0f, 100.0f, 0.0f, 10.0f), 0.0f, &rects, kinds, 1);
	Check(cull::RectTriangles(rects, vertices) == 6, "one rectangle, six vertices");
	Viewport both{};
	cull::UnionViewport(ports, &both);
	Check(both.width == 1920 && both.height == 1080, "the tests' viewport is the target");
	Stats s;
	s.eyePasses = 3;
	s.flatPasses = 3;
	char line[1200];
	cull::FormatSummary(s, Settings{}, 1000.0, 0, line, sizeof(line));
	s.otherTargetPasses = 7;
	cull::FormatSummary(s, Settings{}, 1000.0, 0, line, sizeof(line));
	Check(std::string(line).find("3 eye passes (0 without eye data, 3 flat, 7 into other targets)") != std::string::npos, "the summary counts the flat passes and the other targets'");
	Check(cull::FlatTargetIsFrame(2568, 1444, 2568, 1444), "the frame's target: the back buffer's size");
	Check(!cull::FlatTargetIsFrame(1024, 1024, 2568, 1444), "a reflection map is not the frame");
	Check(!cull::FlatTargetIsFrame(2568, 1444, 0, 0), "no back buffer read: no frame");
	const oc::Viewport eyes[2] = {oc::Viewport{0, 0, 4036, 3376, 0.0f, 1.0f}, oc::Viewport{4036, 0, 4036, 3376, 0.0f, 1.0f}};
	Check(cull::EyeTargetIsFrame(8072, 3376, eyes), "with eye data: a target that holds both eyes' ports is the frame's");
	Check(cull::EyeTargetIsFrame(8100, 3400, eyes), "a larger target holds them too");
	Check(!cull::EyeTargetIsFrame(1024, 1024, eyes), "the reflection's map holds neither: not the frame");
	Check(!cull::EyeTargetIsFrame(4036, 3376, eyes), "a target that holds only the left eye's port is not the frame");
	Check(!cull::EyeTargetIsFrame(8072, 3375, eyes), "one row short is not the frame");
	const oc::Viewport noRight[2] = {eyes[0], oc::Viewport{0, 0, 0, 0, 0.0f, 1.0f}};
	const oc::Viewport noLeft[2] = {oc::Viewport{0, 0, 4036, 0, 0.0f, 1.0f}, eyes[1]};
	Check(!cull::EyeTargetIsFrame(8072, 3376, noRight) && !cull::EyeTargetIsFrame(8072, 3376, noLeft), "an eye without a port: no frame");
}

void TestListLeaders() {
	Section("The first record of every pass list is drawn whatever its verdict");
	cull::ListTracker lists;
	Check(lists.First(132) && !lists.First(132) && !lists.First(132) && lists.First(185) && !lists.First(185) && lists.First(132),
	      "a record whose pass id differs from the last one's leads its list");
	lists.Reset();
	Check(lists.First(132), "after the reset the next record leads");

	Section("The tests' viewport holds both eyes");
	Viewport ports[2] = {{0, 0, 2568, 2568, 0.0f, 1.0f}, {2568, 0, 2568, 2568, 0.0f, 1.0f}};
	Viewport both{};
	cull::UnionViewport(ports, &both);
	Check(both.x == 0 && both.y == 0 && both.width == 5136 && both.height == 2568 && both.minZ == 0.0f && both.maxZ == 1.0f, "side by side: the whole frame");
	Viewport one[2] = {{100, 50, 200, 300, 0.0f, 1.0f}, {0, 0, 0, 0, 0.0f, 1.0f}};
	cull::UnionViewport(one, &both);
	Check(both.x == 100 && both.y == 50 && both.width == 200 && both.height == 300, "a second port without area adds nothing");
}

void TestTrace() {
	Section("The trace: which passes, the control rectangles, the planes, the lines");
	cull::TraceSettings off;
	Check(!cull::TraceDue(75, off, 0), "off: no pass is traced");
	cull::TraceSettings t;
	t.passes = 2;
	t.every = 75;
	Check(!cull::TraceDue(74, t, 0) && cull::TraceDue(75, t, 0) && cull::TraceDue(150, t, 1) && !cull::TraceDue(225, t, 2),
	      "every 75th pass, as many times as asked");
	Viewport ports[2] = {{0, 0, 100, 50, 0.0f, 1.0f}, {100, 0, 100, 50, 0.0f, 1.0f}};
	EyeRects c = cull::ControlRects(ports, 1.0f);
	Check(c.has[0] && c.has[1] && c.rect[0].left == 0.0f && c.rect[0].top == 0.0f && c.rect[0].right == 100.0f && c.rect[0].bottom == 50.0f &&
	          c.rect[1].left == 100.0f && c.rect[1].right == 200.0f && c.rect[1].depth == 1.0f && c.rect[0].depth == 1.0f,
	      "the control: both ports whole at the depth");
	Viewport none[2] = {{0, 0, 100, 50, 0.0f, 1.0f}, {0, 0, 0, 0, 0.0f, 1.0f}};
	Check(cull::ControlRects(none, 0.0f).has[0] && !cull::ControlRects(none, 0.0f).has[1], "a port without area gets no control rectangle");

	float proj[16] = {};
	const float n = 10.0f;
	const float f = 10000.0f;
	proj[0] = 1.0f;
	proj[5] = 1.0f;
	proj[10] = f / (f - n);
	proj[11] = 1.0f;
	proj[14] = -n * f / (f - n);
	float nearPlane = 0.0f;
	float farPlane = 0.0f;
	Check(cull::NearFar(proj, &nearPlane, &farPlane) && std::fabs(nearPlane - n) < 0.01f && std::fabs(farPlane - f) / f < 0.001f,
	      "the planes back out of a perspective projection");
	float ortho[16] = {};
	ortho[15] = 1.0f;
	ortho[10] = 0.5f;
	Check(!cull::NearFar(ortho, &nearPlane, &farPlane), "an orthographic projection has no planes to give");

	char line[700];
	Camera camera;
	camera.position[0] = 1.5f;
	camera.position[1] = -2.5f;
	camera.position[2] = 100.0f;
	camera.direction[1] = 1.0f;
	Check(cull::FormatTraceCamera(75, camera, proj, ports, line, sizeof(line)) > 0, "the head line written");
	std::string head(line);
	Check(head.find("Route: occlusion cull trace pass 75 - camera 1.5 -2.5 100.0 looking 0.000 1.000 0.000; near 10.00 far 10000") == 0, "the camera and the planes");
	Check(head.find("; port 0 0,0 100x50 z 0.00..1.00; port 1 100,0 100x50 z 0.00..1.00") != std::string::npos, "the ports");
	cull::FormatTraceCamera(76, camera, ortho, ports, line, sizeof(line));
	Check(std::string(line).find("not a perspective projection (_34 0.000 _33 0.500 _43 0.000)") != std::string::npos, "another projection is named as such");

	cull::Test control;
	control.control = true;
	control.rects = c;
	Check(cull::FormatTraceTest(5, 30, control, "", "", Bound{}, 1234, line, sizeof(line)) > 0 &&
	          std::string(line) == "Route: occlusion cull trace pass 5 control at z 1.000: 1234 pixels",
	      "the control's line");
	cull::Test g;
	g.geometry = 0x12345678;
	g.kind = static_cast<std::uint8_t>(DrawKind::kDirectShape);
	g.skipped = true;
	g.rects.has[0] = true;
	g.rects.rect[0] = oc::ScreenRect{10.0f, 20.0f, 30.0f, 40.0f, 0.5f};
	Bound b{{1.0f, 2.0f, 3.0f}, 4.0f};
	cull::FormatTraceTest(5, 3, g, "Rock01", "Rocks", b, 0, line, sizeof(line));
	Check(std::string(line) == "Route: occlusion cull trace pass 5 test 3: direct shapes 12345678 \"Rock01\" in \"Rocks\" bound 1.0 2.0 3.0 r 4.0; eye 0 10,20-30,40 z 0.500000 eye 1 none; skipped, 0 pixels -> hidden",
	      "a test's line");
	g.skipped = false;
	g.rects.has[1] = true;
	g.rects.rect[1] = oc::ScreenRect{110.0f, 20.0f, 130.0f, 40.0f, 0.25f};
	cull::FormatTraceTest(5, 4, g, "Rock01", "Rocks", b, 77, line, sizeof(line));
	Check(std::string(line).find("eye 0 10,20-30,40 z 0.500000 eye 1 110,20-130,40 z 0.250000; drawn, 77 pixels -> visible") != std::string::npos,
	      "both eyes, drawn, visible");
	g.rects.rect[0].farDepth = 0.75f;
	cull::FormatTraceTest(5, 4, g, "Rock01", "Rocks", b, 0, line, sizeof(line), 500);
	Check(std::string(line).find("; drawn, 0 pixels -> hidden; at depth 0.750000 500 pixels -> something at or behind it") != std::string::npos,
	      "the second query's result beside the final one");
	cull::FormatTraceTest(5, 4, g, "Rock01", "Rocks", b, 0, line, sizeof(line), 0);
	Check(std::string(line).find("at depth 0.750000 0 pixels -> everything nearer") != std::string::npos, "nothing at the second depth either");
	Check(sizeof(cull::kControlDepths) / sizeof(float) == 8 && cull::kControlDepths[0] == 0.0f && cull::kControlDepths[7] == 1.0f, "the control depths");
	g.rects.rect[1].farDepth = 0.9f;
	float farVertices[cull::kMaxRectVertices * 4];
	Check(cull::RectTriangles(g.rects, farVertices, true) == 12 && farVertices[2] == 0.75f && farVertices[6 * 4 + 2] == 0.9f &&
	          cull::RectTriangles(g.rects, farVertices) == 12 && farVertices[2] == 0.5f,
	      "the far triangles take each rectangle's far depth, the plain ones the near");

	Section("The pass ids of a traced pass");
	cull::PassIds ids;
	ids.Note(7, 0, 0, 1, "Wall", 15);
	ids.Note(7, 0, 0, 1, "Wall2", 0);
	ids.Note(9, 1, 1, 1, "Leaf", 15);
	ids.Note(7, 0, 0, 1, "Wall3", 15);
	Check(ids.draws == 4 && ids.count == 3 && ids.seen[0].draws == 2 && ids.seen[1].id == 9 && ids.seen[1].blend == 1 && ids.seen[2].draws == 1 &&
	          std::string(ids.seen[0].name) == "Wall" && ids.seen[0].colour == 15,
	      "runs of one id are one entry each, the first draw's states and name kept");
	for (std::uint32_t i = 0; i < cull::kPassIdsKept + 3; ++i) {
		ids.Note(100 + i, 0, 0, 1, "x");
	}
	Check(ids.count == cull::kPassIdsKept && ids.dropped == 6 && ids.draws == 4 + cull::kPassIdsKept + 3, "beyond the kept runs the changes are counted");
	cull::PassIds few;
	few.Note(7, 0, 0, 1, "Wall", 15);
	few.Note(9, 1, 1, 1, "Leaf", 0);
	Batch tested;
	tested.count = 12;
	char idsLine[1400];
	cull::FormatPassIds(75, few, tested, idsLine, sizeof(idsLine));
	Check(std::string(idsLine) == "Route: occlusion cull trace pass 75 - 2 renderer draws, 12 tests; pass ids: 7 x1 (0/0/1/15) \"Wall\" 9 x1 (1/1/1/0) \"Leaf\"",
	      "the pass ids line");
	ids.Reset();
	Check(ids.count == 0 && ids.draws == 0 && ids.dropped == 0, "reset for the next traced pass");

	Section("A control test is read, recorded nowhere, counted nowhere");
	Ring r;
	bool lost = false;
	Batch& a = r.Begin(1, &lost);
	a.tests[0] = control;
	a.tests[1].geometry = 0x1000;
	a.count = 2;
	a.pending = true;
	Table table;
	table.Claim(0x1000, 1);
	Stats stats;
	cull::Collect(&r, &table, &stats, [&](const Batch&, std::uint32_t, std::uint32_t* pixels) {
		*pixels = 0;
		return Read::kDone;
	});
	Check(a.cursor == 2 && !a.pending && stats.resultsHidden == 1 && stats.resultsVisible == 0, "the control read past, the geometry's result counted once");
	Check(table.Find(0x1000)->hiddenFrame == 1, "the geometry's verdict recorded");
	bool emptyTouched = false;
	for (const Verdict& v : table.slots) {
		if (v.geometry == 0 && v.hiddenFrame != 0) {
			emptyTouched = true;
		}
	}
	Check(!emptyTouched, "no empty slot took the control's result");
}

}  // namespace

void TestVisibleEvery() {
	Section("[Route] OcclusionCullVisibleEvery: a visible draw is tested on its turn only");
	cull::Verdict v;
	v.geometry = 0x1000;  // phase of 4: (0x1000 >> 4) % 4 = 0
	Check(cull::VisiblePhase(0x1000, 4) == 0 && cull::VisiblePhase(0x1010, 4) == 1 && cull::VisiblePhase(0x1000, 1) == 0, "the phase from the handle");
	Check(cull::TestDue(v, cull::Decision::kDraw, 7, 1) && cull::TestDue(v, cull::Decision::kDraw, 7, 0), "every 1 or 0: always (the culler as before)");
	Check(cull::TestDue(v, cull::Decision::kDraw, 7, 4), "never tested: tested now");
	v.testedFrame = 8;
	Check(!cull::TestDue(v, cull::Decision::kDraw, 9, 4) && !cull::TestDue(v, cull::Decision::kDraw, 10, 4) && !cull::TestDue(v, cull::Decision::kDraw, 11, 4),
	      "tested visible in frame 8: not in 9, 10, 11");
	Check(cull::TestDue(v, cull::Decision::kDraw, 12, 4), "frame 12: its turn (and four frames since the test)");
	Check(cull::TestDue(v, cull::Decision::kSkip, 9, 4), "a draw skipped on a hidden verdict is tested in its own pass, whatever the turn");
	v.hiddenFrame = 6;
	Check(cull::TestDue(v, cull::Decision::kDraw, 9, 4), "a hidden verdict on record (the camera gate refused it, or it is old): tested");
	v.hiddenFrame = 0;
	cull::Verdict w = v;
	w.geometry = 0x1010;  // phase 1: its turn when (frame + 1) % 4 == 0
	w.testedFrame = 7;
	Check(!cull::TestDue(w, cull::Decision::kDraw, 8, 4) && !cull::TestDue(w, cull::Decision::kDraw, 10, 4) && cull::TestDue(w, cull::Decision::kDraw, 11, 4),
	      "another handle has another turn");
	w.testedFrame = 3;  // drawn only now and then: its turns passed without a draw
	Check(cull::TestDue(w, cull::Decision::kDraw, 8, 4), "four frames or more since its last test: tested, turn or not");
	w.testedFrame = 9;
	Check(cull::TestDue(w, cull::Decision::kDraw, 11, 4), "its turn comes before four frames have passed: tested on the turn");
}

int main() {
	TestVisibleEvery();
	TestSettings();
	TestSecondEyeView();
	TestRects();
	TestCameraGate();
	TestTable();
	TestDecide();
	TestRingAndCollect();
	TestSummary();
	TestListLeaders();
	TestFlat();
	TestTrace();
	return Failures();
}
