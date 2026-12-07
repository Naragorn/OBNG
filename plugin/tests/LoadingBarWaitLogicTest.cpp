// [Route] LoadingBarWait (plugin/src/LoadingBarWaitLogic.h): the mode from the INI, which caller of LoadingMenu::WaitForBar a
// return address belongs to, when the bar is moved to the real percentage before the loop's first step (and when not), which
// steps count as drawn, and the tallies and the summary line.

#include "Check.h"
#include "LoadingBarWaitLogic.h"

#include <string>

namespace lbw = obng::plugin::loading_bar_wait;

int main() {
	Section("The mode from the INI");
	Check(lbw::ModeFromIni(0) == lbw::Mode::kOff && lbw::ModeFromIni(1) == lbw::Mode::kObserve && lbw::ModeFromIni(2) == lbw::Mode::kOn, "0, 1, 2");
	Check(lbw::ModeFromIni(3) == lbw::Mode::kOff && lbw::ModeFromIni(-1) == lbw::Mode::kOff && lbw::ModeFromIni(99) == lbw::Mode::kOff,
	      "anything else is off (there is no check mode: the bar jumping is what is seen)");

	Section("The caller by the return address");
	Check(lbw::CallerOf(0x005ADBC0) == lbw::Caller::kDestructor && lbw::CallerOf(0x005ADCE7) == lbw::Caller::kDestructor, "inside ~LoadingMenu");
	Check(lbw::CallerOf(0x005ADCE8) == lbw::Caller::kOther && lbw::CallerOf(0x005ADBBF) == lbw::Caller::kOther, "one byte outside it");
	Check(lbw::CallerOf(0x004455E0) == lbw::Caller::kLoadInterior && lbw::CallerOf(0x00445A07) == lbw::Caller::kLoadInterior, "inside LoadInterior");
	Check(lbw::CallerOf(0x00445A08) == lbw::Caller::kOther && lbw::CallerOf(0x004455DF) == lbw::Caller::kOther, "one byte outside it");
	Check(lbw::CallerOf(0x00572F60) == lbw::Caller::kFaders && lbw::CallerOf(0x005730A0) == lbw::Caller::kFaders, "inside UpdateFaders");
	Check(lbw::CallerOf(0x005730A1) == lbw::Caller::kOther && lbw::CallerOf(0) == lbw::Caller::kOther, "outside it, and no address");
	Check(std::string(lbw::CallerName(lbw::Caller::kDestructor)) == "~LoadingMenu" && std::string(lbw::CallerName(lbw::Caller::kLoadInterior)) == "LoadInterior" &&
	          std::string(lbw::CallerName(lbw::Caller::kFaders)) == "UpdateFaders" && std::string(lbw::CallerName(lbw::Caller::kOther)) == "other",
	      "the names");

	Section("The bar moved to the real percentage before a step: on, waiting, behind");
	Check(lbw::ChaseToSet(lbw::Mode::kOn, true, 100, 37) == 100, "waiting for the bar, chase behind real: chase = real");
	Check(lbw::ChaseToSet(lbw::Mode::kOn, true, 100, 99) == 100, "one behind: the same");
	Section("... and when not");
	Check(lbw::ChaseToSet(lbw::Mode::kOn, true, 100, 100) == lbw::kNoChange, "chase already at real: nothing");
	Check(lbw::ChaseToSet(lbw::Mode::kOn, true, 100, 101) == lbw::kNoChange, "chase past real (the game's max-wait branch): nothing");
	Check(lbw::ChaseToSet(lbw::Mode::kOn, false, 100, 37) == lbw::kNoChange, "not waiting (an ordinary loading-screen update): the game's own chase");
	Check(lbw::ChaseToSet(lbw::Mode::kObserve, true, 100, 37) == lbw::kNoChange, "observe never moves it");
	Check(lbw::ChaseToSet(lbw::Mode::kOff, true, 100, 37) == lbw::kNoChange, "off never moves it");
	Check(lbw::ChaseToSet(lbw::Mode::kOn, true, 60, 37) == 60, "real below 100 (the loop is only for 100, but the rule is real, not a constant)");
	Check(lbw::ChaseToSet(lbw::Mode::kOn, true, -5, -9) == -5 && lbw::ChaseToSet(lbw::Mode::kOn, true, 0, 0) == lbw::kNoChange, "no clamping surprises");

	Section("A step that drew a frame");
	Check(lbw::StepDrew(37, 38), "the bar moved on below 100");
	Check(!lbw::StepDrew(37, 37), "the bar stayed: only the wait");
	Check(!lbw::StepDrew(99, 100), "the last step shows 100 and draws no frame of its own (the percentage is under 99.9999 only before)");
	Check(!lbw::StepDrew(100, 100) && !lbw::StepDrew(101, 101), "already full");
	Check(lbw::StepDrew(0, 1) && lbw::StepDrew(98, 99), "the ends of the range");

	Section("The tallies");
	{
		lbw::Tally t;
		t.BeginLoad(lbw::Caller::kLoadInterior, 20);
		t.Step(100, true);
		t.Step(300, true);
		t.Step(50, false);
		t.EndLoad(1000, 100);
		t.BeginLoad(lbw::Caller::kDestructor, 100);  // the bar was already full: no steps
		t.EndLoad(10, 100);
		const lbw::Counts& li = t.For(lbw::Caller::kLoadInterior);
		Check(li.loads == 1 && li.steps == 3 && li.drawn == 2 && li.stepTicks == 450 && li.ticks == 1000 && li.longest == 1000 && li.startPercent == 20,
		      "LoadInterior: one load, 3 steps, 2 drawn, 450 ticks in steps of 1000 in all, from 20 percent");
		const lbw::Counts& d = t.For(lbw::Caller::kDestructor);
		Check(d.loads == 1 && d.steps == 0 && d.ticks == 10 && d.startPercent == 100, "~LoadingMenu: an already full bar costs no step");
		Check(t.For(lbw::Caller::kFaders).loads == 0, "a caller that did not come by");
		const lbw::Counts all = t.Total();
		Check(all.loads == 2 && all.steps == 3 && all.ticks == 1010 && all.longest == 1000, "the total over the callers");
	}
	{
		lbw::Tally t;
		t.Step(5, true);  // a step outside any load (a stray call): ignored, not counted into a caller
		Check(t.Total().steps == 0, "a step with no load open is not counted");
		t.EndLoad(5, 100);  // an end with no begin
		Check(t.Total().loads == 0 && t.Total().ticks == 0, "an end with no load open is not counted");
		t.BeginLoad(lbw::Caller::kOther, 10);
		t.BeginLoad(lbw::Caller::kFaders, 30);  // a nested begin (WaitForBar does not recurse; if it did the inner one wins and the outer end is lost)
		t.EndLoad(7, 100);
		Check(t.For(lbw::Caller::kFaders).loads == 1 && t.For(lbw::Caller::kOther).loads == 0, "a nested begin replaces the open one");
	}

	Section("Windows and the summary line");
	{
		lbw::Tally t;
		t.BeginLoad(lbw::Caller::kLoadInterior, 0);
		for (int i = 0; i < 100; ++i) {
			t.Step(200, true);
		}
		t.EndLoad(25000, 100);
		const lbw::Counts first = t.Total();
		char line[600];
		lbw::FormatSummary(lbw::Window(first, lbw::Counts{}), lbw::Mode::kObserve, 1000.0, line, sizeof(line));
		const std::string s = line;
		Check(s.find("(observe)") != std::string::npos && s.find("1 waits") != std::string::npos && s.find("100 steps") != std::string::npos, "the counts");
		Check(s.find("25.0 ms") != std::string::npos, "25000 ticks at 1000 per ms is 25.0 ms");
		t.BeginLoad(lbw::Caller::kFaders, 50);
		t.Step(100, true);
		t.EndLoad(500, 100);
		const lbw::Counts second = lbw::Window(t.Total(), first);
		Check(second.loads == 1 && second.steps == 1 && second.ticks == 500, "a window is what came after the last one");
		lbw::FormatSummary(lbw::Counts{}, lbw::Mode::kOn, 0.0, line, sizeof(line));
		Check(std::string(line).find("(on)") != std::string::npos && std::string(line).find("0 waits") != std::string::npos, "an empty window without a clock: no division by zero");
	}
	return Failures();
}
