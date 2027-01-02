// The decisions of [Route] GridLoadSpread (src/engine/world/GridLoadSpreadLogic.h).
#include "engine/world/GridLoadSpreadLogic.h"

#include <cstdint>
#include <cstdio>

namespace gs = obng::engine::world::grid_load_spread;

namespace {

int g_failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

gs::Plan PlanOf(std::uint32_t attached, std::uint32_t ready, std::uint32_t notReady) {
	gs::Plan plan;
	for (std::uint32_t i = 0; i < attached; ++i) {
		plan.See({true, false});
	}
	for (std::uint32_t i = 0; i < ready; ++i) {
		plan.See({false, true});
	}
	for (std::uint32_t i = 0; i < notReady; ++i) {
		plan.See({false, false});
	}
	return plan;
}

void Plans() {
	Check(gs::Shipped() == 0 && gs::FirstOf(0) == 0 && gs::FirstOf(-1) == 0 && gs::FirstOf(3) == 3 && gs::FirstOf(99) == gs::kMostFirst, "the key's values");
	Check(PlanOf(16, 9, 0).Left(3) == 6, "a corner: three now, six later");
	Check(PlanOf(20, 5, 0).Left(3) == 2, "a side: three now, two later");
	Check(PlanOf(22, 3, 0).Left(3) == 0, "three missing: all now");
	Check(PlanOf(25, 0, 0).Left(3) == 0, "nothing missing: nothing");
	Check(PlanOf(16, 8, 1).Left(3) == 0, "one cell not loaded yet: the game's own way");
	Check(PlanOf(0, 25, 0).Left(3) == 0, "a whole new grid: the game's own way");
	Check(PlanOf(36, 13, 0).Left(3) == 10, "seven by seven, a corner");
	Check(PlanOf(16, 9, 0).Left(0) == 0, "off");
}

void Steps() {
	const gs::Where kept{19, -11, 0x3C, false};
	Check(gs::Decide(false, kept, kept, false, 0) == gs::Next::Nothing, "nothing kept");
	Check(gs::Decide(true, kept, kept, false, 0) == gs::Next::Load, "the loader stands: now");
	Check(gs::Decide(true, kept, kept, true, 0) == gs::Next::Wait, "the loader in a task: wait");
	Check(gs::Decide(true, kept, kept, true, gs::kMostWaits - 1) == gs::Next::Wait, "still waiting");
	Check(gs::Decide(true, kept, kept, true, gs::kMostWaits) == gs::Next::Load, "long enough: now, whatever the loader does");
	Check(gs::Decide(true, kept, {20, -11, 0x3C, false}, false, 0) == gs::Next::Drop, "the grid moved on");
	Check(gs::Decide(true, kept, {19, -11, 0x3D, false}, false, 0) == gs::Next::Drop, "another world");
	Check(gs::Decide(true, kept, {19, -11, 0x3C, true}, true, 0) == gs::Next::Drop, "inside a house");
	Check(gs::Decide(true, {19, -11, 0, false}, {19, -11, 0, false}, false, 0) == gs::Next::Drop, "no world");
}

void Areas() {
	// 5 x 5 cells round (0, 0): cells -2 .. 2, y upwards.
	const gs::Area before{-8192, 12288, 12288, -8192};
	Check(gs::Common(before, before) == before, "no move: the area itself");
	Check(gs::Common(before, {-4096, 12288, 16384, -8192}) == gs::Area{-4096, 12288, 12288, -8192}, "one cell to the east: four columns");
	Check(gs::Common(before, {-12288, 16384, 8192, -4096}) == gs::Area{-8192, 12288, 8192, -4096}, "over the north-west corner: four by four");
	const gs::Area far{40960, 12288, 61440, -8192};
	Check(gs::Common(before, far) == far, "nothing in common, a jump: the area now");
	Check(gs::Common({}, before) == before, "no area known from before: the area now");
}

}  // namespace

int main() {
	Plans();
	Steps();
	Areas();
	std::printf("%d failures\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
