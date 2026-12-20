#include "engine/diagnostics/CombatOrigins.h"

#include <cassert>
#include <cstdint>

namespace o = obng::engine::origins;
using Id = std::uint64_t;
struct Data {
	Id a[20]{0, 11, 12, 13, 14, 0, 111, 121, 131, 141, 0, 0, 0, 0, 0, 0};
	Id next[20]{0, 2, 3, 4};
	Id actors[4]{0, 99, 99, 100};
	Id Item(Id n) { return a[n]; }
	Id Next(Id n) { return next[n]; }
	Id Members(Id event) { return event - 5; }
	bool Combat(Id e) { return e != 11; }
	Id Actor(Id item) { return actors[(item - 111) / 10]; }
};

int main() {
	Data p;
	o::Stats s{};
	const Id first = 99, second = 100;
	s.Seed(p, Id(1), Id(12), first, second, first);
	assert(s.created == 1 && s.oldFirst == 1 && s.oldSecond == 1 && !s.together && !s.lost);
	assert(s.firstPlayer == 1 && !s.secondPlayer);
	assert(s.oldPlayer == 1 && s.maxPrior == 1 && !s.noPlayer);
	p.next[8] = 9;
	s.Seed(p, Id(1), Id(12), first, second, second);
	assert(s.created == 2 && s.together == 1 && s.secondPlayer == 1);
	assert(s.oldPlayer == 2 && s.maxPrior == 2);
	o::Stats other;
	other.Seed(p, Id(1), Id(12), first, second, Id(1234));
	assert(!other.oldPlayer && other.noPlayer == 1);
	s.Target(p, Id(1), true);
	s.Target(p, Id(0), false);
	assert(s.queries == 2 && s.empty == 1 && s.multi == 1 && s.results == 4 && s.maximum == 4);
	assert(s.playerQueries == 1 && s.playerResults == 4);
	p.next[4] = 1;
	s.Target(p, Id(1), false);
	s.Seed(p, Id(1), Id(12), first, second, first);
	assert(s.lost == 2 && s.created == 2);
}
