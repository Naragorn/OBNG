// The pop-in probe's occluder log (plugin/src/OcclusionCullOccluderLogLogic.h):
// which draws of the pass that hid an object stood over its rectangle and
// nearer than its bound, before the pass's tests went out.

#include "Check.h"
#include "OcclusionCullOccluderLogLogic.h"

namespace ol = obng::plugin::occlusion_cull::occluder_log;

namespace {

ol::Log g_log;  // about a megabyte: off the stack

ol::Draw D(std::uint32_t geometry, float left, float top, float right, float bottom, float depth, bool afterTests = false) {
	ol::Draw d;
	d.geometry = geometry;
	d.left = left;
	d.top = top;
	d.right = right;
	d.bottom = bottom;
	d.depth = depth;
	d.afterTests = afterTests;
	return d;
}

void TestOccluders() {
	std::printf("The candidates\n");
	g_log.Begin(100, true);
	Check(g_log.Logging(), "a logged pass");
	g_log.Add(D(0xA, 0, 0, 100, 100, 0.90f));           // the land in front, over all of it
	g_log.Add(D(0xB, 50, 50, 150, 150, 0.95f));         // a rock over a quarter
	g_log.Add(D(0xC, 0, 0, 100, 100, 0.9999f));         // behind it
	g_log.Add(D(0xD, 200, 200, 300, 300, 0.5f));        // elsewhere on the screen
	g_log.Add(D(0xE, 0, 0, 100, 100, 0.5f, true));      // over it, but after the tests
	g_log.Add(D(0x1, 0, 0, 100, 100, 0.999f));          // the object itself
	const ol::Found f = g_log.Occluders(100, 0x1);
	Check(f.passLogged && f.targetFound && f.target.depth == 0.999f, "the pass and the object found");
	Check(f.considered == 2 && f.namedCount == 2, "two in front of it and over it: the land and the rock");
	Check(f.named[0].geometry == 0xA && f.named[0].overlap == 1.0f && f.named[1].geometry == 0xB && f.named[1].overlap == 0.25f,
	      "the largest overlap first");
	Check(!g_log.Occluders(99, 0x1).passLogged, "a pass not logged: said so");
	Check(g_log.Occluders(100, 0x77).passLogged && !g_log.Occluders(100, 0x77).targetFound, "an object not drawn in it: said so");
}

void TestRoom() {
	std::printf("The log's room\n");
	g_log.Begin(200, true);
	for (std::uint32_t i = 0; i < ol::kDrawsPerPass + 3; ++i) {
		g_log.Add(D(0x1000 + i, 0, 0, 10, 10, 0.5f));
	}
	g_log.Add(D(0x9999, 0, 0, 10, 10, 0.9f));
	Check(!g_log.Occluders(200, 0x9999).targetFound, "past the room: not kept");
	g_log.Begin(201, true);
	g_log.Add(D(0x1, 0, 0, 10, 10, 0.9f));
	for (std::uint32_t i = 0; i < 9; ++i) {
		g_log.Add(D(0x100 + i, 0, 0, 1.0f + i, 10, 0.5f));
	}
	const ol::Found f = g_log.Occluders(201, 0x1);
	Check(f.considered == 9 && f.namedCount == ol::kNamed && f.named[0].geometry == 0x108 && f.named[4].geometry == 0x104,
	      "nine candidates: the five largest named, in order");
	g_log.Begin(202, false);
	Check(!g_log.Logging(), "a pass not to log: nothing kept");
	g_log.Add(D(0x5, 0, 0, 1, 1, 0.1f));
	Check(!g_log.Occluders(202, 0x5).passLogged, "and nothing found in it");
	g_log.Begin(205, true);  // 205 takes 201's slot
	Check(!g_log.Occluders(201, 0x1).passLogged, "a pass four on reuses the oldest slot");
	g_log.Add(D(0x6, 5, 5, 5, 9, 0.5f));
	Check(g_log.Occluders(205, 0x6).targetFound && g_log.Occluders(205, 0x6).namedCount == 0, "an object without an area: no candidates");
}

}  // namespace

int main() {
	TestOccluders();
	TestRoom();
	return Failures();
}
