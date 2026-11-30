// [Route] WanderSearch (plugin/src/WanderSearchLogic.h): the rule from the INI, which searches run under each rule
// before and after the frame's decision, the alternation, the counts and the summary line.

#include "Check.h"
#include "WanderSearchLogic.h"

#include <string>

namespace ws = obng::plugin::wander_search;

int main() {
	Section("The rule from the INI");
	Check(ws::RuleFromIni(0) == ws::Rule::kOff && ws::RuleFromIni(1) == ws::Rule::kCounted && ws::RuleFromIni(2) == ws::Rule::kOnce &&
	          ws::RuleFromIni(3) == ws::Rule::kAlternate && ws::RuleFromIni(9) == ws::Rule::kOff,
	      "0 .. 3, anything else off");
	Check(std::string(ws::RuleName(ws::Rule::kOnce)) == "none after the frame's decision" && std::string(ws::RuleName(ws::Rule::kCounted)) == "every search, counted" &&
	          std::string(ws::RuleName(ws::Rule::kAlternate)) == "alternating" && std::string(ws::RuleName(ws::Rule::kOff)) == "off",
	      "the names");

	Section("Counted: every search runs");
	{
		ws::State s;
		s.Set(ws::Rule::kCounted);
		Check(s.Runs(false) && s.Runs(true) && s.Runs(true), "before and after the decision");
		Check(s.Total().asked == 3 && s.Total().decided == 2 && s.Total().leftOut == 0, "three asked, two after the decision, none left out");
		s.NextWindow();
		Check(s.Now() == ws::Rule::kCounted, "no alternation without the rule");
	}

	Section("Once: none after the frame's decision");
	{
		ws::State s;
		s.Set(ws::Rule::kOnce);
		Check(s.Runs(false), "the frame's first: it runs and may decide");
		Check(!s.Runs(true) && !s.Runs(true), "the waiting ones are left out");
		Check(s.Runs(false), "the next frame's first runs again");
		s.Took(500);
		s.Took(200);
		Check(s.Total().asked == 4 && s.Total().decided == 2 && s.Total().leftOut == 2 && s.Total().ticks == 700 && s.Total().longest == 500, "the counts and the time");
	}

	Section("Alternating: the windows in turn, the counted one first");
	{
		ws::State s;
		s.Set(ws::Rule::kAlternate);
		Check(s.Now() == ws::Rule::kCounted && s.Runs(true), "the first window runs every search");
		s.NextWindow();
		Check(s.Now() == ws::Rule::kOnce && !s.Runs(true) && s.Runs(false), "the second leaves the waiting ones out");
		s.NextWindow();
		Check(s.Now() == ws::Rule::kCounted && s.Runs(true), "the third runs them again");
		s.Set(ws::Rule::kOnce);
		Check(s.Total().asked == 0, "Set starts the counts over");
	}

	Section("A window and its line");
	{
		ws::Counts last;
		last.asked = 100;
		last.decided = 80;
		ws::Counts now;
		now.asked = 3500;
		now.decided = 3080;
		now.leftOut = 3000;
		now.ticks = 20000;
		now.longest = 1600;
		const ws::Counts w = ws::Window(now, last);
		Check(w.asked == 3400 && w.decided == 3000 && w.leftOut == 3000 && w.ticks == 20000 && w.longest == 1600, "the differences");
		char line[400];
		ws::FormatSummary(w, ws::Rule::kOnce, 400, 1000.0, line, sizeof(line));
		const std::string text(line);
		Check(text.find("8.50 searches a frame asked for, 7.50 of them after the frame's decision, 7.50 left out") != std::string::npos, "the searches a frame");
		Check(text.find("0.050 ms a frame in the searches run (50.0 us each, the longest since the start 1.60 ms)") != std::string::npos, "the time");
		ws::FormatSummary(ws::Counts{}, ws::Rule::kCounted, 0, 0.0, line, sizeof(line));
		Check(std::string(line).find("0.00 searches a frame") != std::string::npos && std::string(line).find("0.0 us each") != std::string::npos,
		      "an empty window without frames or a clock: no division by zero");
	}
	return Failures();
}
