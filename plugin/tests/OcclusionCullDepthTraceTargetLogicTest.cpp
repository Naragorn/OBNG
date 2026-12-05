// The depth trace's target pass (plugin/src/OcclusionCullDepthTraceLogic.h):
// which calls covered a target's samples before the tests went out, and the
// probe's choice of targets (TargetEligible).

#include "Check.h"
#include "OcclusionCullDepthTraceLogic.h"

namespace dt = obng::plugin::occlusion_cull::depth_trace;

namespace {

dt::Target T(std::uint32_t geometry, float width, float height) {
	dt::Target t;
	t.geometry = geometry;
	t.right = width;
	t.bottom = height;
	t.depth = 0.9996f;
	return t;
}

void TestCovers() {
	std::printf("The calls that covered a target\n");
	// call:            0    1    2    3    4    5    6    7
	const std::uint32_t counts[] = {400, 400, 300, 300, 100, 100, 0, 0};
	const bool read[] = {true, true, true, true, true, true, true, true};
	const dt::TargetCovers all = dt::CoversOf(counts, read, 8, 99);
	Check(all.readFirst && all.first == 400 && all.readAtTests && all.atTests == 0, "free at the start, none left at the end");
	Check(all.covers == 3 && all.coveredBefore == 400, "three calls covered it, 400 samples in all");
	Check(all.namedCount == 3 && all.named[0].call == 4 && all.named[0].samples == 200 && all.named[1].call == 2 && all.named[1].samples == 100 &&
	          all.named[2].call == 6,
	      "named by their share, the largest first");
	const dt::TargetCovers beforeTests = dt::CoversOf(counts, read, 8, 3);
	Check(beforeTests.atTests == 300 && beforeTests.covers == 1 && beforeTests.named[0].call == 2, "the tests out after call 3: only call 2 counts");
	const bool gap[] = {true, true, false, true, true, true, true, true};
	const dt::TargetCovers unread = dt::CoversOf(counts, gap, 8, 99);
	Check(unread.covers == 2 && unread.named[0].call == 4, "a count not read: no fall across it");
	const std::uint32_t up[] = {100, 400, 350};
	const bool all3[] = {true, true, true};
	const dt::TargetCovers cleared = dt::CoversOf(up, all3, 3, 99);
	Check(cleared.covers == 1 && cleared.named[0].call == 2 && cleared.named[0].samples == 50, "a clear raises the count: no cover, the next fall counted");
	Check(dt::CoversOf(counts, read, 0, 0).namedCount == 0 && !dt::CoversOf(counts, read, 0, 0).readFirst, "no calls: nothing");
	std::uint32_t many[12];
	bool manyRead[12];
	for (std::uint32_t i = 0; i < 12; ++i) {
		many[i] = 1000 - i * (i + 1) / 2 * 10;  // falls of 10, 20, 30 ...
		manyRead[i] = true;
	}
	const dt::TargetCovers lots = dt::CoversOf(many, manyRead, 12, 99);
	Check(lots.covers == 11 && lots.namedCount == dt::kCoversNamed && lots.named[0].call == 11 && lots.named[5].call == 6, "eleven covers: the six largest named");
}

void TestEligible() {
	std::printf("Which objects are targets\n");
	const float port = 4036.0f * 3376.0f;
	dt::Target wall = T(1, 200, 100);
	wall.depth = 0.99962f;  // a castle wall 11,000 units off
	Check(dt::TargetEligible(wall, port), "a far wall, small on the screen: a target");
	dt::Target grass = T(2, 2669, 2777);
	grass.depth = 0.99962f;
	Check(!dt::TargetEligible(grass, port), "a grass patch's bound over half the view: not");
	dt::Target nearRock = T(3, 50, 50);
	nearRock.depth = 0.9990f;  // 4,000 units
	Check(!dt::TargetEligible(nearRock, port), "nearer than the depth from: not");
	dt::Target none = T(0, 50, 50);
	none.depth = 0.9996f;
	Check(!dt::TargetEligible(none, port) && !dt::TargetEligible(wall, 0.0f), "no geometry, or no port: not");
	dt::Target sky = T(4, 50, 50);
	sky.depth = 1.0f;
	Check(!dt::TargetEligible(sky, port), "at the far plane: not");
}

}  // namespace

int main() {
	TestCovers();
	TestEligible();
	return Failures();
}
