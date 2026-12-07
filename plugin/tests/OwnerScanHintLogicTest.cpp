// [Route] OwnerScanHint (plugin/src/OwnerScanHintLogic.h): which of the game's walk and the hint answers in each mode
// and situation, over a model of the topic list with the game's per-topic test.

#include "Check.h"
#include "OwnerScanHintLogic.h"

#include <string>
#include <vector>

namespace osh = obng::plugin::owner_scan_hint;
using osh::Handle;
using obng::plugin::startup_mode::Mode;

namespace {

// Topics 1..n in list order; each holds the info handles of its first quest's array (an info is its own id here).
struct World {
	std::vector<std::vector<Handle>> topics;
	int walks = 0;
	int tests = 0;
	bool Holds(Handle topic, Handle info) {
		++tests;
		for (const Handle e : topics[topic - 1]) {
			if (e == info) {
				return true;
			}
		}
		return false;
	}
	Handle Walk(Handle info) {
		++walks;
		for (std::size_t t = 0; t < topics.size(); ++t) {
			for (const Handle e : topics[t]) {
				if (e == info) {
					return static_cast<Handle>(t + 1);
				}
			}
		}
		return 0;
	}
};

Handle Ask(World& w, osh::State& s, Mode mode, bool loading, Handle info) {
	return osh::Answer(
	    s, mode, loading, info, [&](Handle topic, Handle i) { return w.Holds(topic, i); }, [&](Handle i) { return w.Walk(i); });
}

World ThreeTopics() {
	World w;
	w.topics = {{10, 11, 12}, {20, 21}, {30, 31, 32}};
	return w;
}

}  // namespace

int main() {
	Section("On, in the load: the first call walks, the next in the same topic are answered by the hint");
	{
		World w = ThreeTopics();
		osh::State s;
		Check(Ask(w, s, Mode::On, true, 10) == 1 && w.walks == 1, "no hint yet: the game's walk");
		Check(s.hint == 1, "its answer is the hint");
		Check(Ask(w, s, Mode::On, true, 11) == 1 && Ask(w, s, Mode::On, true, 12) == 1 && w.walks == 1, "the next two in topic 1: the hint, no walk");
		Check(s.counts.calls == 3 && s.counts.hits == 2 && s.counts.walks == 1, "counted");
		Check(Ask(w, s, Mode::On, true, 20) == 2 && w.walks == 2 && s.hint == 2, "an info of the next topic: the hint fails its test, the walk answers, the hint moves");
		Check(Ask(w, s, Mode::On, true, 21) == 2 && w.walks == 2, "and the hint serves it again");
	}

	Section("On: the hint is tested with the game's test, not trusted");
	{
		World w = ThreeTopics();
		osh::State s;
		Ask(w, s, Mode::On, true, 10);
		w.topics[0].erase(w.topics[0].begin() + 1);  // info 11 left topic 1 ...
		w.topics[2].push_back(11);                   // ... and sits in topic 3
		Check(Ask(w, s, Mode::On, true, 11) == 3 && s.counts.hits == 0, "the hint no longer holds it: the walk finds topic 3");
	}

	Section("On: an info no topic holds - the walk answers 0 and the hint is dropped");
	{
		World w = ThreeTopics();
		osh::State s;
		Ask(w, s, Mode::On, true, 10);
		Check(Ask(w, s, Mode::On, true, 99) == 0 && s.hint == 0, "0 is answered, and kept as no hint");
		const int before = w.walks;
		Check(Ask(w, s, Mode::On, true, 10) == 1 && w.walks == before + 1, "so the next call walks");
	}

	Section("On, outside the load: always the game's walk, the hint dropped");
	{
		World w = ThreeTopics();
		osh::State s;
		Ask(w, s, Mode::On, true, 10);
		Check(Ask(w, s, Mode::On, false, 11) == 1 && w.walks == 2 && s.hint == 0, "walk, no hint left");
		Check(w.tests == 0, "the per-topic test was not even asked");
		Check(s.counts.outside == 1 && s.counts.calls == 1, "counted as outside, not as a call of the load");
		Check(Ask(w, s, Mode::On, true, 12) == 1 && w.walks == 3, "back in a load the hint starts again with a walk");
	}

	Section("Observe and off: the game's walk always, no hint");
	{
		World w = ThreeTopics();
		osh::State s;
		Ask(w, s, Mode::Observe, true, 10);
		Ask(w, s, Mode::Observe, true, 11);
		Check(w.walks == 2 && s.hint == 0 && w.tests == 0 && s.counts.hits == 0, "observe: two walks, nothing else");
		Check(s.counts.calls == 2 && s.counts.walks == 2, "counted");
		Ask(w, s, Mode::Off, true, 12);
		Check(w.walks == 3 && w.tests == 0, "off: the walk");
	}

	Section("Check: the walk always answers; the hint is compared when it holds the info");
	{
		World w = ThreeTopics();
		osh::State s;
		Check(Ask(w, s, Mode::Check, true, 10) == 1 && s.counts.compared == 0, "no hint: nothing to compare");
		Check(Ask(w, s, Mode::Check, true, 11) == 1 && w.walks == 2 && s.counts.compared == 1 && s.counts.mismatches == 0, "the hint holds it and agrees");
		Check(Ask(w, s, Mode::Check, true, 20) == 2 && s.counts.compared == 1, "the hint does not hold it: not a comparison, the walk answers");
		Check(s.hint == 2, "the walk's answer is the next hint");
		Check(s.counts.hits == 0 && s.counts.walks == 3 && s.counts.calls == 3, "no call is answered by the hint in check");
	}

	Section("Check finds an info held by two topics: the hint would answer the later one");
	{
		World w = ThreeTopics();
		w.topics[2].push_back(11);  // info 11 in topic 1 and in topic 3
		osh::State s;
		s.hint = 3;
		Check(Ask(w, s, Mode::Check, true, 11) == 1, "the game's walk: the earlier topic, kept");
		Check(s.counts.compared == 1 && s.counts.mismatches == 1, "the hint (3) holds it but differs: counted");
		s.hint = 3;
		w.topics[0].erase(w.topics[0].begin() + 1);
		Check(Ask(w, s, Mode::Check, true, 11) == 3 && s.counts.mismatches == 1, "when only topic 3 holds it, the hint agrees");
		World w2 = ThreeTopics();
		w2.topics[2].push_back(11);
		osh::State s2;
		s2.hint = 3;
		Check(Ask(w2, s2, Mode::On, true, 11) == 3, "on would answer 3: the case the check exists for");
	}

	Section("Check outside the load: the walk, no comparison");
	{
		World w = ThreeTopics();
		osh::State s;
		s.hint = 1;
		Check(Ask(w, s, Mode::Check, false, 10) == 1 && s.counts.compared == 0 && s.hint == 0 && s.counts.outside == 1, "walk, hint dropped");
	}

	Section("The summary line");
	{
		osh::Counts c;
		c.calls = 200;
		c.hits = 190;
		c.walks = 10;
		c.outside = 4;
		c.compared = 50;
		c.mismatches = 1;
		c.ticks = 6000;
		c.longest = 100;
		char line[400];
		osh::FormatSummary(c, "check", 1000.0, line, sizeof(line));
		const std::string t(line);
		Check(t.find("Route: owner scan hint (check) - 200 calls in the load") == 0, "mode and calls");
		Check(t.find("190 answered by the hint (95.0 %), 10 by the game's walk, 4 outside the load") != std::string::npos, "hits, walks, outside");
		Check(t.find("compared 50, other answers 1") != std::string::npos, "compared");
		Check(t.find("6.00 ms in all (the longest 0.10 ms)") != std::string::npos, "the times");
		osh::FormatSummary(osh::Counts{}, "on", 0.0, line, sizeof(line));
		Check(std::string(line).find("0 calls in the load") != std::string::npos && std::string(line).find("(0.0 %)") != std::string::npos, "empty, no division by zero");
	}
	return Failures();
}
