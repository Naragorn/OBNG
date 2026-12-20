#pragma once

// Observe a newly seeded pair and queries by combat target. No pointers
// retained between calls. A damaged or over-limit list invalidates the run.
namespace obng { namespace engine { namespace origins {
struct Stats {
	unsigned created{}, firstPlayer{}, secondPlayer{}, oldFirst{}, oldSecond{}, together{}, lost{};
	unsigned oldPlayer{}, maxPrior{}, noPlayer{};
	unsigned queries{}, empty{}, multi{}, results{}, maximum{}, playerQueries{}, playerResults{};

	template<class Port, class Id>
	void Seed(Port& p, Id events, Id current, Id first, Id second, Id player) {
		unsigned budget = 262144;
		unsigned priorFirst = 0, priorSecond = 0;
		bool priorPair = false, found = false;
		for (Id n = events; n && p.Item(n); n = p.Next(n)) {
			if (!--budget) { ++lost; return; }
			const Id event = p.Item(n);
			if (event == current) { found = true; continue; }
			if (!p.Combat(event)) continue;
			bool a = false, b = false;
			for (Id m = p.Members(event); m && p.Item(m); m = p.Next(m)) {
				if (!--budget) { ++lost; return; }
				const Id actor = p.Actor(p.Item(m));
				a |= actor == first;
				b |= actor == second;
			}
			priorFirst += a;
			priorSecond += b;
			priorPair |= a && b;
		}
		if (!found || !first || !second) { ++lost; return; }
		++created;
		firstPlayer += first == player;
		secondPlayer += second == player;
		oldFirst += priorFirst != 0;
		oldSecond += priorSecond != 0;
		noPlayer += first != player && second != player;
		const unsigned playerDepth = first == player ? priorFirst : second == player ? priorSecond : 0;
		oldPlayer += playerDepth != 0;
		if (maxPrior < playerDepth) maxPrior = playerDepth;
		together += priorPair;
	}

	template<class Port, class Id>
	void Target(Port& p, Id list, bool player) {
		unsigned size = 0;
		for (Id n = list; n && p.Item(n); n = p.Next(n)) {
			if (++size > 4096) { ++lost; return; }
		}
		++queries;
		empty += size == 0;
		multi += size > 1;
		results += size;
		if (maximum < size) maximum = size;
		if (player) {
			++playerQueries;
			playerResults += size;
		}
	}
};

template<class Write>
void Report(Write out, const char* name, unsigned long long tick, const Stats& s) {
	if (!s.created && !s.queries && !s.lost) return;
	out("CombatOrigin %llu %s new=%u pc1=%u pc2=%u old1=%u old2=%u pair=%u oldPC=%u maxPrior=%u noPC=%u queries=%u empty=%u "
	    "multi=%u hits=%u max=%u player=%u playerHits=%u lost=%u",
	    tick, name, s.created, s.firstPlayer, s.secondPlayer, s.oldFirst, s.oldSecond, s.together,
	    s.oldPlayer, s.maxPrior, s.noPlayer, s.queries, s.empty, s.multi, s.results, s.maximum,
	    s.playerQueries, s.playerResults, s.lost);
}
}}}  // namespace obng::engine::origins
