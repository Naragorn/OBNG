// [Route] WanderGiveUp (plugin/src/WanderGiveUpLogic.h): the rule from the INI, the runs of false path setups at the
// wander's furniture branch per actor and furniture, the limit, the gap that breaks a run, the table full of actors,
// what each rule does past the limit, the alternation, the counts and the log lines.

#include "Check.h"
#include "WanderGiveUpLogic.h"

#include <string>

namespace wg = obng::plugin::wander_give_up;

namespace {

constexpr std::uint32_t kActor = 0x2A000100;
constexpr std::uint32_t kChair = 0x0A00F00D;
constexpr std::uint32_t kBench = 0x0A00BEEF;

// One false return a frame from `from` to `to` (inclusive) every `step` ms; the last outcome.
wg::Outcome FalseEvery(wg::State& s, std::uint32_t process, std::uint32_t furniture, std::uint32_t from, std::uint32_t to, std::uint32_t step,
                       bool clearable = true) {
	wg::Outcome last;
	for (std::uint32_t t = from; t <= to; t += step) {
		last = s.Returned(process, furniture, false, clearable, t);
	}
	return last;
}

}  // namespace

int main() {
	Section("The rule from the INI");
	Check(wg::RuleFromIni(0) == wg::Rule::kOff && wg::RuleFromIni(1) == wg::Rule::kCounted && wg::RuleFromIni(2) == wg::Rule::kGiveUp &&
	          wg::RuleFromIni(3) == wg::Rule::kAlternate && wg::RuleFromIni(4) == wg::Rule::kOff && wg::RuleFromIni(-1) == wg::Rule::kOff,
	      "0 .. 3, anything else off");
	Check(std::string(wg::RuleName(wg::Rule::kOff)) == "off" && std::string(wg::RuleName(wg::Rule::kCounted)) == "counted" &&
	          std::string(wg::RuleName(wg::Rule::kGiveUp)) == "give up past the limit" && std::string(wg::RuleName(wg::Rule::kAlternate)) == "alternating",
	      "the names");
	Check(wg::kLimitMs == 3000 && wg::kGapMs == 1000 && wg::kSlots == 32, "the limit 3 s, the gap 1 s, 32 slots");

	Section("Off: nothing counted, nothing given up");
	{
		wg::State s;
		s.Set(wg::Rule::kOff);
		const wg::Outcome o = FalseEvery(s, kActor, kChair, 0, 5000, 16);
		Check(o.verdict == wg::Verdict::kNone && s.Total().calls == 0 && s.Total().falses == 0, "no verdict, no counts");
	}

	Section("A single false return");
	{
		wg::State s;
		s.Set(wg::Rule::kGiveUp);
		const wg::Outcome o = s.Returned(kActor, kChair, false, true, 100);
		Check(o.verdict == wg::Verdict::kNone && o.count == 1 && o.ms == 0, "no verdict; the run is one try, 0 ms long");
		Check(s.Total().calls == 1 && s.Total().falses == 1 && s.Total().passed == 0 && s.Total().gaveUp == 0, "one call, one false");
		Check(s.StuckNow(100) == 0 && s.LongestNowMs(100) == 0, "nobody stuck past the limit");
	}

	Section("A run under the limit: nothing happens");
	{
		wg::State s;
		s.Set(wg::Rule::kGiveUp);
		const wg::Outcome o = FalseEvery(s, kActor, kChair, 1000, 4000, 10);  // exactly 3000 ms: not longer than the limit
		Check(o.verdict == wg::Verdict::kNone && o.ms == 3000 && o.count == 301, "3.0 s, 301 tries: at the limit, not past it");
		Check(s.Total().falses == 301 && s.Total().gaveUp == 0 && s.Total().longestMs == 3000, "counted, the longest 3000 ms");
		Check(s.LongestNowMs(4000) == 3000 && s.StuckNow(4000) == 0, "the run now 3 s long, not past the limit");
	}

	Section("Counted: past the limit the run is logged once and kept");
	{
		wg::State s;
		s.Set(wg::Rule::kCounted);
		FalseEvery(s, kActor, kChair, 0, 3000, 10);
		const wg::Outcome first = s.Returned(kActor, kChair, false, true, 3010);
		Check(first.verdict == wg::Verdict::kPassed && first.ms == 3010 && first.count == 302, "the first false past the limit: logged");
		const wg::Outcome later = FalseEvery(s, kActor, kChair, 3020, 9000, 10);
		Check(later.verdict == wg::Verdict::kNone && later.ms == 9000, "the later ones: no second line, the run goes on");
		Check(s.Total().passed == 1 && s.Total().gaveUp == 0 && s.StuckNow(9000) == 1 && s.LongestNowMs(9000) == 9000, "one past the limit, stuck now");
		Check(s.StuckNow(9000 + wg::kGapMs + 1) == 0, "an actor not seen for longer than the gap is not stuck now");
	}

	Section("Give up: past the limit the choice is cleared, once");
	{
		wg::State s;
		s.Set(wg::Rule::kGiveUp);
		FalseEvery(s, kActor, kChair, 0, 3000, 10);
		const wg::Outcome o = s.Returned(kActor, kChair, false, true, 3010);
		Check(o.verdict == wg::Verdict::kGiveUp && o.ms == 3010 && o.count == 302, "the first false past the limit: give up");
		Check(s.Total().passed == 1 && s.Total().gaveUp == 1 && s.StuckNow(3010) == 0, "counted as past the limit and given up; nobody stuck");
		const wg::Outcome after = s.Returned(kActor, kChair, false, true, 3020);
		Check(after.verdict == wg::Verdict::kNone && after.count == 1, "a later false for the same pair starts a new run");
		Check(s.Total().longestMs == 3010, "the longest since the start kept");
	}

	Section("Give up, not clearable: kept and logged like counted");
	{
		wg::State s;
		s.Set(wg::Rule::kGiveUp);
		const wg::Outcome o = FalseEvery(s, kActor, kChair, 0, 3100, 100, false);
		Check(o.verdict == wg::Verdict::kPassed && s.Total().passed == 1 && s.Total().gaveUp == 0, "past the limit, not given up: logged as kept");
		const wg::Outcome next = s.Returned(kActor, kChair, false, true, 3200);
		Check(next.verdict == wg::Verdict::kGiveUp && next.ms == 3200 && s.Total().passed == 1 && s.Total().gaveUp == 1,
		      "clearable again: given up, not counted as past the limit twice");
	}

	Section("A true in between starts over");
	{
		wg::State s;
		s.Set(wg::Rule::kGiveUp);
		FalseEvery(s, kActor, kChair, 0, 2500, 10);
		const wg::Outcome ok = s.Returned(kActor, kChair, true, true, 2510);
		Check(ok.verdict == wg::Verdict::kNone && s.Total().calls == 252 && s.Total().falses == 251, "the true is a call, not a false");
		const wg::Outcome o = FalseEvery(s, kActor, kChair, 2520, 5500, 10);
		Check(o.verdict == wg::Verdict::kNone && o.ms == 2980 && s.Total().gaveUp == 0, "the run after it is 2.98 s: under the limit");
		Check(s.Returned(0x2A000999, kChair, true, true, 5510).verdict == wg::Verdict::kNone, "a true for an actor without a run");
	}

	Section("Another piece of furniture starts over");
	{
		wg::State s;
		s.Set(wg::Rule::kGiveUp);
		FalseEvery(s, kActor, kChair, 0, 2500, 10);
		const wg::Outcome o = s.Returned(kActor, kBench, false, true, 2510);
		Check(o.verdict == wg::Verdict::kNone && o.count == 1 && o.ms == 0, "the bench's first false is a new run");
		Check(FalseEvery(s, kActor, kBench, 2520, 5510, 10).verdict == wg::Verdict::kNone, "3.0 s on the bench: at the limit");
		Check(s.Returned(kActor, kBench, false, true, 5520).verdict == wg::Verdict::kGiveUp, "then past it");
	}

	Section("A gap longer than 1 s breaks the run (a menu, the actor away)");
	{
		wg::State s;
		s.Set(wg::Rule::kGiveUp);
		FalseEvery(s, kActor, kChair, 0, 2000, 10);
		const wg::Outcome atGap = s.Returned(kActor, kChair, false, true, 3000);  // exactly the gap: still one run
		Check(atGap.verdict == wg::Verdict::kNone && atGap.count == 202 && atGap.ms == 3000, "a gap of exactly 1 s: the run goes on");
		const wg::Outcome past = s.Returned(kActor, kChair, false, true, 10000);
		Check(past.verdict == wg::Verdict::kNone && past.count == 1 && past.ms == 0, "a gap of 7 s: a new run, not a give-up");
	}

	Section("The clock wrapping around");
	{
		wg::State s;
		s.Set(wg::Rule::kGiveUp);
		FalseEvery(s, kActor, kChair, 0xFFFFF800u, 0xFFFFFFE0u, 16);  // 2016 ms up to just before the wrap
		Check(s.Returned(kActor, kChair, false, true, 0x00000200u).verdict == wg::Verdict::kNone, "past the wrap, 2560 ms: under the limit");
		const wg::Outcome o = s.Returned(kActor, kChair, false, true, 0x00000500u);
		Check(o.verdict == wg::Verdict::kGiveUp && o.ms == 3328, "unsigned differences: 3328 ms across the wrap, past the limit");
	}

	Section("Many actors: 32 slots, the one seen longest ago reused");
	{
		wg::State s;
		s.Set(wg::Rule::kGiveUp);
		for (std::uint32_t i = 0; i < wg::kSlots; ++i) {
			s.Returned(0x10000 + i, kChair, false, true, 100 + i);  // actor i last seen at 100 + i
		}
		Check(s.Used() == wg::kSlots, "the table full");
		s.Returned(0x10000, kChair, false, true, 200);  // actor 0 seen again: actor 1 is now the oldest
		const wg::Outcome newcomer = s.Returned(0x20000, kChair, false, true, 210);
		Check(newcomer.verdict == wg::Verdict::kNone && newcomer.count == 1 && s.Used() == wg::kSlots, "a 33rd actor takes a slot");
		const wg::Outcome back = s.Returned(0x10001, kChair, false, true, 220);
		Check(back.count == 1, "actor 1's slot was the one reused: its run starts over");
		const wg::Outcome kept = s.Returned(0x10000, kChair, false, true, 230);
		Check(kept.count == 3, "actor 0's run kept (100, 200, 230)");
		s.Returned(0x10000, kChair, true, true, 240);
		Check(s.Used() == wg::kSlots - 1, "a true frees the slot");
	}

	Section("Two actors stuck at once, each on its own");
	{
		wg::State s;
		s.Set(wg::Rule::kCounted);
		for (std::uint32_t t = 0; t <= 3500; t += 50) {
			s.Returned(kActor, kChair, false, true, t);
			s.Returned(kActor + 1, kBench, false, true, t + 1000 <= 3500 ? t + 1000 : 3500);
		}
		Check(s.Total().passed == 1 && s.StuckNow(3500) == 1, "the first past the limit, the second (2.5 s) not");
	}

	Section("Alternating: the windows in turn, the counted one first");
	{
		wg::State s;
		s.Set(wg::Rule::kAlternate);
		Check(s.Now() == wg::Rule::kCounted, "the first window counts");
		const wg::Outcome counted = FalseEvery(s, kActor, kChair, 0, 3100, 100);
		Check(counted.verdict == wg::Verdict::kPassed && s.Total().gaveUp == 0, "past the limit in the counted window: kept");
		s.NextWindow();
		Check(s.Now() == wg::Rule::kGiveUp, "the second window gives up");
		Check(s.Returned(kActor, kChair, false, true, 3200).verdict == wg::Verdict::kGiveUp && s.Total().gaveUp == 1 && s.Total().passed == 1,
		      "the same run's next false: given up, past the limit counted once");
		s.NextWindow();
		Check(s.Now() == wg::Rule::kCounted, "the third counts again");
		s.Set(wg::Rule::kCounted);
		s.NextWindow();
		Check(s.Now() == wg::Rule::kCounted && s.Total().calls == 0 && s.Used() == 0, "no alternation without the rule; Set starts over");
	}

	Section("A window and its line");
	{
		wg::Counts last;
		last.calls = 100;
		last.falses = 90;
		last.passed = 1;
		wg::Counts now;
		now.calls = 1300;
		now.falses = 1290;
		now.passed = 3;
		now.gaveUp = 2;
		now.longestMs = 61234;
		const wg::Counts w = wg::Window(now, last);
		Check(w.calls == 1200 && w.falses == 1200 && w.passed == 2 && w.gaveUp == 2 && w.longestMs == 61234, "the differences, the longest since the start");
		char line[400];
		wg::FormatSummary(w, wg::Rule::kGiveUp, 1200, 1, 4500, line, sizeof(line));
		const std::string text(line);
		Check(text.find("Route: wander give-up (give up past the limit) - 1.00 path setups a frame at the furniture branch, 1.00 of them false") !=
		          std::string::npos,
		      "the setups a frame");
		Check(text.find("2 runs past the 3.0 s limit, 2 choices given up; 1 actors stuck now, the longest run now 4.5 s, since the start 61.2 s") !=
		          std::string::npos,
		      "the runs and the seconds");
		wg::FormatSummary(wg::Counts{}, wg::Rule::kCounted, 0, 0, 0, line, sizeof(line));
		Check(std::string(line).find("0.00 path setups a frame") != std::string::npos, "an empty window without frames: no division by zero");
	}

	Section("The actor's lines");
	{
		char line[300];
		wg::FormatActor(wg::Verdict::kPassed, 0x0001A2B3, 0x00023456, 0x0003C0DE, 3010, 302, line, sizeof(line));
		Check(std::string(line) ==
		          "Route: wander give-up - actor 0001A2B3 (base 00023456) has had no path to its furniture 0003C0DE for 3.0 s (302 tries); kept",
		      "past the limit, kept");
		wg::FormatActor(wg::Verdict::kGiveUp, 0x0001A2B3, 0x00023456, 0x0003C0DE, 3210, 312, line, sizeof(line));
		Check(std::string(line) ==
		          "Route: wander give-up - actor 0001A2B3 (base 00023456) gives up its furniture 0003C0DE after 3.2 s (312 tries) without a path",
		      "given up");
	}

	Section("The wander's path setups by the site they return to");
	{
		Check(wg::SiteOf(0x006388D2) == 0 && wg::SiteOf(0x00639599) == 4 && wg::SiteOf(0x0063968F) == 5, "the six sites in order");
		Check(wg::SiteOf(0x006388D0) == wg::kSiteCount && wg::SiteOf(0) == wg::kSiteCount, "anywhere else: no site");
		wg::SiteCounts last, now;
		now.calls[4] = 240;
		now.falses[4] = 240;
		now.calls[0] = 12;
		char line[400];
		wg::FormatSites(now, last, 30, line, sizeof(line));
		const std::string s = line;
		Check(s.find("006388D2 0.40, 0.00 false;") != std::string::npos && s.find("00639599 8.00, 8.00 false;") != std::string::npos,
		      "the sites called, a frame's share each");
		Check(s.find("00639254") == std::string::npos, "a site not called is left out");
		wg::FormatSites(now, now, 30, line, sizeof(line));
		Check(std::string(line).find("none") != std::string::npos, "a window without a call says none");
		wg::FormatSites(now, last, 0, line, sizeof(line));
		Check(std::string(line).find("00639599 240.00") != std::string::npos, "no frames counted: the totals");
	}

	Section("The outdoor point: the actor near it or not");
	{
		wg::PointCounts c;
		wg::NotePoint(c, 30.0f, 40.0f, 0.0f, 0x11, 0x22);
		Check(c.farCount == 1 && c.nearCount == 0, "50 units exactly: not near (the game's test is < 50)");
		wg::NotePoint(c, 3.0f, 4.0f, 0.0f, 0x33, 0x44);
		Check(c.nearCount == 1 && c.lastActor == 0x33 && c.lastBase == 0x44 && c.lastDistance > 4.99f && c.lastDistance < 5.01f, "near, the last actor");
		wg::NotePoint(c, 0.0f, 0.0f, 0.0f, 0x55, 0x66);
		Check(c.nearCount == 2 && c.lastDistance == 0.0f, "on the point");
		char line[300];
		wg::FormatPoint(c, wg::PointCounts{}, line, sizeof(line));
		Check(std::string(line).find("2 setups with the actor within 50 units of its point, 1 farther; the last: actor 00000055 (base 00000066) 0.0 units") !=
		          std::string::npos,
		      "the line");
	}
	return Failures();
}
