// The pop-in probe (plugin/src/OcclusionCullPopProbeLogic.h) and the "made"
// mark of OcclusionCullLogic.h's Decide it rests on: the window after a cell
// change, the blips of the objects made in it (drawn, left out, drawn again)
// with why they were left out, the far LOD's gap, and the window's line.

#include "Check.h"
#include "OcclusionCullPopProbeLogic.h"

#include <cstring>

namespace cull = obng::plugin::occlusion_cull;
namespace pop = obng::plugin::occlusion_cull::pop_probe;

namespace {

const float kHere[3] = {0.0f, 0.0f, 0.0f};
const float kFar[3] = {9000.0f, 0.0f, 0.0f};

// A probe of its own for each test; they are large, so kept off the stack.
pop::Probe g_probes[6];
std::uint32_t g_probesUsed = 0;
pop::Probe& Fresh() { return g_probes[g_probesUsed++]; }

// Pass `frame` begins in `cell`; the summary when a window closes.
bool Pass(pop::Probe& p, std::uint32_t cell, std::uint32_t frame, pop::Summary* s) { return p.Pass(cell, frame, s); }

// Runs the passes up to the window's close in `cell`, nothing asked.
pop::Summary RunOut(pop::Probe& p, std::uint32_t cell, std::uint32_t from, std::uint32_t opened) {
	pop::Summary s;
	for (std::uint32_t f = from; f <= opened + pop::kWindowPasses; ++f) {
		if (Pass(p, cell, f, &s)) {
			return s;
		}
	}
	Check(false, "the window closes");
	return s;
}

void TestDecideMade() {
	std::printf("Decide marks a verdict whose identity is new\n");
	static cull::Table table;
	cull::Settings settings;
	cull::Cameras cameras;
	cull::Stats stats;
	const cull::Decided first = cull::Decide(table, 0x1000, 1, cull::TestKind::kTest, settings, cameras, &stats, 11);
	Check(first.made, "a slot claimed for it: made");
	const cull::Decided again = cull::Decide(table, 0x1000, 2, cull::TestKind::kTest, settings, cameras, &stats, 11);
	Check(!again.made && again.newThisFrame, "the next pass, the same object: not made");
	const cull::Decided other = cull::Decide(table, 0x1000, 3, cull::TestKind::kTest, settings, cameras, &stats, 12);
	Check(other.made, "another object at the address: made");
	const cull::Decided unnamed = cull::Decide(table, 0x2000, 3, cull::TestKind::kTest, settings, cameras, &stats, 0);
	Check(!unnamed.made, "no identity said: not marked");
}

void TestWindow() {
	std::printf("The window after a cell change\n");
	pop::Probe& p = Fresh();
	pop::Summary s;
	Check(!Pass(p, 0, 1, &s) && !p.Open(), "a load (no cell): nothing opens");
	Check(!Pass(p, 100, 2, &s) && !p.Open(), "the first cell seen: nothing opens");
	Check(!Pass(p, 100, 3, &s) && !p.Open(), "the same cell: nothing");
	Check(!Pass(p, 101, 4, &s) && p.Open(), "another cell: a window opens");
	Check(!Pass(p, 102, 5, &s) && p.Open(), "a change inside it: the window runs on");
	Check(p.Asked(0x10, 1, 5, true, false, 0, kHere, 10.0f) == nullptr, "an object made");
	s = RunOut(p, 102, 6, 4);
	Check(s.frame == 4 && s.changes == 2 && s.made == 1 && !p.Open(), "closed after its passes: the change's pass, two changes, one made");
	Check(p.Asked(0x20, 1, 80, true, false, 0, kHere, 10.0f) == nullptr && p.TrackedCount() == 1, "outside a window: nothing taken");
	Check(!Pass(p, 0, 90, &s) && !p.Open() && !Pass(p, 102, 91, &s) && !p.Open(), "a load between: the cell after it is the same, no window");
}

void TestBlips() {
	std::printf("Blips: drawn, left out, drawn again\n");
	pop::Probe& p = Fresh();
	pop::Summary s;
	Pass(p, 1, 1, &s);
	Pass(p, 2, 2, &s);  // opens at 2
	// A: made and drawn at 2, hidden at 3 (its pass's test saw it), drawn at 4.
	p.Asked(0xA0, 7, 2, true, false, 0, kFar, 9000.0f);
	Pass(p, 2, 3, &s);
	p.Asked(0xA0, 7, 3, false, false, pop::kOutHidden, kFar, 0.0f);
	p.Tested(0xA0, 7, true, 25);
	Pass(p, 2, 4, &s);
	const pop::Blip* b = p.Asked(0xA0, 7, 4, false, false, 0, kFar, 0.0f);
	Check(b != nullptr && b->geometry == 0xA0 && b->born == 2 && b->outFrom == 3 && b->outPasses == 1 && b->back == 4,
	      "A: a blip from pass 3, one pass, back at 4");
	Check(b != nullptr && b->reasons == pop::kOutHidden && b->seenWhileOut && b->distance == 9000.0f, "by a hidden verdict its test saw through, far");
	// B: made at 4 and drawn, not asked at 5 and 6, drawn at 7.
	p.Asked(0xB0, 8, 4, true, false, 0, kHere, 100.0f);
	Pass(p, 2, 5, &s);
	Pass(p, 2, 6, &s);
	Pass(p, 2, 7, &s);
	b = p.Asked(0xB0, 8, 7, false, false, 0, kHere, 0.0f);
	Check(b != nullptr && b->outFrom == 5 && b->outPasses == 2 && b->reasons == pop::kOutNotAsked && !b->seenWhileOut,
	      "B: not asked in two passes - a blip of two, its reason \"not asked\"");
	// C: made left out (too small), drawn later: no blip, it was never there.
	p.Asked(0xC0, 9, 7, true, false, pop::kOutSmall, kHere, 100.0f);
	Pass(p, 2, 8, &s);
	Check(p.Asked(0xC0, 9, 8, false, false, 0, kHere, 0.0f) == nullptr, "C: left out at its making, then drawn: not a blip");
	// D: drawn, then outside the frustums, then hidden, then back: both reasons.
	p.Asked(0xD0, 10, 8, true, false, 0, kHere, 100.0f);
	Pass(p, 2, 9, &s);
	p.Asked(0xD0, 10, 9, false, false, pop::kOutFrustum, kHere, 0.0f);
	p.Tested(0xD0, 10, false, 30);  // a test of a pass it was drawn in: says nothing
	Pass(p, 2, 10, &s);
	p.Asked(0xD0, 10, 10, false, false, pop::kOutHidden, kHere, 0.0f);
	Pass(p, 2, 11, &s);
	b = p.Asked(0xD0, 10, 11, false, false, 0, kHere, 0.0f);
	Check(b != nullptr && b->reasons == (pop::kOutFrustum | pop::kOutHidden) && b->outPasses == 2 && !b->seenWhileOut,
	      "D: two reasons, two passes, no test saw it while out");
	Check(std::strcmp(pop::ReasonWords(b->reasons), "several") == 0 && std::strcmp(pop::ReasonWords(pop::kOutNotAsked), "not asked") == 0,
	      "the reasons as words");
	// E: another object comes to A's address with A's slot: a new track.
	p.Asked(0xA0, 70, 11, true, false, 0, kHere, 50.0f);
	Pass(p, 2, 12, &s);
	Check(p.Asked(0xA0, 7, 12, false, false, pop::kOutHidden, kHere, 0.0f) == nullptr, "the old identity at the address: not counted");
	// F: made before the window: not watched.
	Check(p.Asked(0xF0, 11, 12, false, false, pop::kOutHidden, kHere, 0.0f) == nullptr, "an object from before the window: not watched");
	s = RunOut(p, 2, 13, 2);
	Check(s.made == 5 && s.madeHidden == 1 && s.blips == 3, "five made, one left out at its making, three blips");
	Check(s.blipsBy[0] == 2 && s.blipsBy[1] == 0 && s.blipsBy[2] == 1 && s.blipsBy[3] == 1, "by reason: hidden 2, small 0, frustum 1, not asked 1");
	Check(s.blipsHiddenSeen == 1 && s.blipsFar == 1 && s.longestBlip == 2 && s.keptCount == 3, "one seen through, one far, the longest two passes, three kept");
}

void TestLodGap() {
	std::printf("The far LOD's gap\n");
	pop::Probe& p = Fresh();
	pop::Summary s;
	Pass(p, 1, 9, &s);
	Pass(p, 2, 10, &s);  // opens at 10
	const float a[3] = {0.0f, 0.0f, 0.0f};
	const float b[3] = {10000.0f, 0.0f, 0.0f};
	const float c[3] = {20000.0f, 0.0f, 0.0f};
	const float d[3] = {30000.0f, 0.0f, 0.0f};
	Check(p.AddLod(0x100, a, 2000.0f, 9) && p.AddLod(0x200, b, 2000.0f, 9) && p.AddLod(0x300, c, 2000.0f, 9) && p.AddLod(0x400, d, 2000.0f, 9),
	      "four LOD pieces drawn at the change");
	// a: the full model made at 10, the LOD gone at 11 - no gap.
	p.Asked(0x1000, 1, 10, true, false, 0, a, 10.0f);
	p.Asked(0x200, 0, 10, false, true, 0, b, 0.0f);
	p.Asked(0x300, 0, 10, false, true, 0, c, 0.0f);
	p.Asked(0x400, 0, 10, false, true, 0, d, 0.0f);
	Pass(p, 2, 11, &s);  // a's LOD not asked at 10: gone at 10
	// b: gone at 11, its model made at 14 - a gap of three passes.
	p.Asked(0x300, 0, 11, false, true, 0, c, 0.0f);
	p.Asked(0x400, 0, 11, false, true, 0, d, 0.0f);
	Pass(p, 2, 12, &s);
	p.Asked(0x400, 0, 12, false, true, 0, d, 0.0f);
	Pass(p, 2, 13, &s);
	p.Asked(0x400, 0, 13, false, true, 0, d, 0.0f);
	Pass(p, 2, 14, &s);
	p.Asked(0x2000, 2, 14, true, false, 0, b, 10.0f);
	p.Asked(0x400, 0, 14, false, true, 0, d, 0.0f);
	// c: gone at 12, nothing made in it. d: drawn to the end.
	pop::Summary closed;
	for (std::uint32_t f = 15; f <= 10 + pop::kWindowPasses; ++f) {
		if (Pass(p, 2, f, &closed)) {
			break;
		}
		p.Asked(0x400, 0, f, false, true, 0, d, 0.0f);
	}
	Check(closed.lods == 4 && closed.lodsGone == 3, "four watched, three gone");
	Check(closed.lodsNoGap == 1 && closed.lodsGap == 1 && closed.longestGap == 3 && closed.lodsNotRefilled == 1,
	      "one refilled before it went, one after a gap of 3 passes, one not refilled");
	const float outside[3] = {50000.0f, 0.0f, 0.0f};
	pop::Probe& q = Fresh();
	Pass(q, 1, 1, &s);
	Check(!q.AddLod(0x100, a, 1.0f, 0), "no window: no LOD piece taken");
	Pass(q, 2, 2, &s);
	for (std::uint32_t i = 0; i < pop::kLods; ++i) {
		q.AddLod(0x1000 + i * 8, outside, 1.0f, 1);
	}
	Check(!q.AddLod(0x9000, outside, 1.0f, 1), "the list full: refused");
}

void TestRoom() {
	std::printf("The probe's room\n");
	pop::Probe& p = Fresh();
	pop::Summary s;
	Pass(p, 1, 1, &s);
	Pass(p, 2, 2, &s);
	for (std::uint32_t i = 0; i < pop::kTrackedMost + 5; ++i) {
		p.Asked(0x10000 + i * 8, 1, 2, true, false, 0, kHere, 1.0f);
	}
	Check(p.TrackedCount() == pop::kTrackedMost, "taken up to its room");
	Check(p.Asked(0, 1, 2, true, false, 0, kHere, 1.0f) == nullptr, "no geometry: nothing");
	s = RunOut(p, 2, 3, 2);
	Check(s.made == pop::kTrackedMost && s.notTracked == 5, "the rest counted as past the room");
}

void TestFormat() {
	std::printf("The window's line\n");
	pop::Summary s;
	s.frame = 1234;
	s.changes = 1;
	s.made = 900;
	s.blips = 7;
	s.blipsBy[0] = 5;
	s.blipsHiddenSeen = 4;
	s.lods = 40;
	s.lodsGone = 6;
	s.lodsGap = 2;
	s.longestGap = 9;
	char line[700];
	const int n = pop::FormatSummary(s, line, sizeof(line));
	Check(n > 0 && static_cast<std::size_t>(n) < sizeof(line), "fits its buffer");
	Check(std::strstr(line, "pass 1234, 1 change(s)") != nullptr && std::strstr(line, "7 blip(s)") != nullptr &&
	          std::strstr(line, "5 by a hidden verdict (4 of them seen") != nullptr,
	      "the change, the blips, the hidden ones seen through");
	Check(std::strstr(line, "6 gone in the window") != nullptr && std::strstr(line, "2 after a gap (the longest 9 pass(es))") != nullptr,
	      "the LOD's gaps");
}

}  // namespace

int main() {
	TestDecideMade();
	TestWindow();
	TestBlips();
	TestLodGap();
	TestRoom();
	TestFormat();
	return Failures();
}
