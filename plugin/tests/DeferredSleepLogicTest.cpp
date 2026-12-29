// [Route] DeferredSleep (plugin/src/DeferredSleepLogic.h): the rule from the INI, what the update step's call does
// under each rule with and without a sleep asked for, the alternation by window, the counts and the summary line.

#include "Check.h"
#include "DeferredSleepLogic.h"

#include <string>

namespace ds = obng::plugin::deferred_sleep;

int main() {
	Section("The rule from the INI");
	Check(ds::RuleFromIni(0) == ds::Rule::kOff && ds::RuleFromIni(1) == ds::Rule::kTimed && ds::RuleFromIni(2) == ds::Rule::kNone &&
	          ds::RuleFromIni(3) == ds::Rule::kAlternate,
	      "0 .. 3");
	Check(ds::RuleFromIni(7) == ds::Rule::kOff && ds::RuleFromIni(-1) == ds::Rule::kOff, "anything else is off");
	Check(std::string(ds::RuleName(ds::Rule::kNone)) == "no sleep" && std::string(ds::RuleName(ds::Rule::kTimed)) == "the game's sleep, timed" &&
	          std::string(ds::RuleName(ds::Rule::kAlternate)) == "alternating" && std::string(ds::RuleName(ds::Rule::kOff)) == "off",
	      "the names");

	Section("What the original would sleep: the counter, 20 ms at most");
	Check(ds::Asked(0) == 0 && ds::Asked(1) == 1 && ds::Asked(20) == 20 && ds::Asked(21) == 20 && ds::Asked(5000) == 20, "capped at 20");

	Section("Timed: the game's sleep runs when one is asked for");
	{
		ds::State s;
		s.Set(ds::Rule::kTimed);
		Check(!s.Sleeps(0), "nothing asked: nothing to do");
		Check(s.Sleeps(1), "1 ms asked: the game sleeps");
		Check(s.Sleeps(45), "more than the cap asked: it sleeps");
		s.Took(300);
		s.Took(100);
		const ds::Counts& c = s.Total();
		Check(c.steps == 3 && c.asked == 2 && c.askedMs == 21 && c.slept == 2, "three steps, two asked for 1 + 20 ms, two sleeps");
		Check(c.ticks == 400 && c.longest == 300, "the time and the longest");
	}

	Section("None: counted, never slept");
	{
		ds::State s;
		s.Set(ds::Rule::kNone);
		Check(!s.Sleeps(0) && !s.Sleeps(1) && !s.Sleeps(30), "no sleep with or without one asked for");
		Check(s.Total().steps == 3 && s.Total().asked == 2 && s.Total().askedMs == 21 && s.Total().slept == 0, "the asking still counted");
		s.NextWindow();
		Check(s.AlwaysClears() && s.Now() == ds::Rule::kNone, "no alternation without the rule");
	}

	Section("Alternating: the windows in turn, the timed one first");
	{
		ds::State s;
		s.Set(ds::Rule::kAlternate);
		Check(s.Now() == ds::Rule::kTimed && s.Sleeps(1), "the first window sleeps");
		s.NextWindow();
		Check(!s.AlwaysClears() && s.Now() == ds::Rule::kNone && !s.Sleeps(1), "the second does not");
		s.NextWindow();
		Check(s.Now() == ds::Rule::kTimed && s.Sleeps(1), "the third does again");
		s.Set(ds::Rule::kTimed);
		Check(s.Total().steps == 0, "Set starts the counts over");
		s.NextWindow();
		Check(s.Now() == ds::Rule::kTimed, "timed stays timed");
	}

	Section("A window's counts and its line");
	{
		ds::Counts last;
		last.steps = 100;
		last.asked = 10;
		last.askedMs = 10;
		last.slept = 10;
		last.ticks = 15000;
		ds::Counts now = last;
		now.steps = 550;
		now.asked = 28;
		now.askedMs = 30;
		now.slept = 28;
		now.ticks = 45000;
		now.longest = 2100;
		const ds::Counts w = ds::Window(now, last);
		Check(w.steps == 450 && w.asked == 18 && w.askedMs == 20 && w.slept == 18 && w.ticks == 30000 && w.longest == 2100, "the differences, the longest as it is");
		char line[400];
		ds::FormatSummary(w, ds::Rule::kTimed, 1000.0, line, sizeof(line));
		const std::string text(line);
		Check(text.find("450 update steps, a sleep asked for in 18 (4.0 %, 20 ms asked), 18 made") != std::string::npos, "the counts");
		Check(text.find("0.067 ms a step asleep (1.67 ms each, the longest since the start 2.10 ms)") != std::string::npos, "the times");
		ds::FormatSummary(ds::Counts{}, ds::Rule::kNone, 0.0, line, sizeof(line));
		Check(std::string(line).find("(no sleep) - 0 update steps") != std::string::npos && std::string(line).find("0.000 ms a step") != std::string::npos,
		      "an empty window without a clock: no division by zero");
	}
	return Failures();
}
