// The modes and the rules of [Route] CellEvictSplit (plugin/src/CellEvictSplitLogic.h).
#include "../plugin/src/CellEvictSplitLogic.h"

#include <cstdint>
#include <cstdio>

using namespace obng::plugin::cell_evict_split;

namespace {

int g_failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

void Modes() {
	Check(ModeOf(0) == Mode::kOff && ModeOf(1) == Mode::kObserve && ModeOf(2) == Mode::kSplit && ModeOf(3) == Mode::kSplitAll, "0 off, 1 observe, 2 split, 3 split all");
	Check(ModeOf(4) == Mode::kOff && ModeOf(-1) == Mode::kOff, "anything else is off");
}

void WhoGoesAhead() {
	constexpr std::uint32_t kPlaced = 0x31;
	Check(Eligible(kCharacter, false, true) && Eligible(kCreature, false, true) && !Eligible(kPlaced, false, true), "mode 2: the actors alone");
	Check(Eligible(kCharacter, false, true, true) && Eligible(kPlaced, false, true, true), "mode 3: placed objects too");
	Check(!Eligible(kPlaced, false, false, true) && !Eligible(kCharacter, true, true, true), "never one without 3D, never the player");
}

void WhenHeld() {
	Arrival a{true, true, 5, 2, 0};
	Check(TakeOver(a), "two to let go of, in play: held");
	a.eligibleActors = 1;
	Check(!TakeOver(a), "one: the game's own");
	a = {true, true, kStepGapMs, 50, 0};
	Check(!TakeOver(a), "no step for a while (a load): the game's own");
	a = {true, true, 5, 50, kMaxHeld};
	Check(!TakeOver(a), "no place left: the game's own");
	a = {false, true, 5, 50, 0};
	Check(!TakeOver(a), "another thread: the game's own");
	Check(FinishNow(0, 1) && !FinishNow(1, 1) && FinishNow(1, kMaxSteps - 1), "finished when none is left or after its frames");
	Check(FinishBeforeSave(true, 1) && !FinishBeforeSave(true, 0) && !FinishBeforeSave(false, 1), "a save finishes what is held");
}

void ThePlan() {
	std::uint32_t costs[40];
	for (std::uint32_t& c : costs) {
		c = 500;
	}
	const Plan plan = PlanSplit(costs, 40, 2000);
	Check(plan.split && plan.steps == 8 && plan.longestStepUs == 3000 && plan.finalUs == 2000, "40 at half a millisecond: seven frames of 3 ms and the rest");
	Check(!PlanSplit(costs, 1, 2000).split && PlanSplit(costs, 1, 2000).longestStepUs == 2500, "one: in one piece");
}

}  // namespace

int main() {
	Modes();
	WhoGoesAhead();
	WhenHeld();
	ThePlan();
	std::printf("%d failures\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
