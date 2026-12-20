#include "engine/diagnostics/AllyCensus.h"

#include <cassert>
#include <cstdint>

namespace a = obng::engine::allies;
int main() {
	a::Seen<2> set;
	assert(set.Visit(0) == a::Visit::Unknown);
	assert(set.Visit(10) == a::Visit::First);
	assert(set.Visit(20) == a::Visit::First);
	assert(set.Visit(10) == a::Visit::Repeat);
	assert(set.Visit(30) == a::Visit::Unknown);
	set.Clear();
	assert(set.Visit(30) == a::Visit::First);

	// Two events with the same actor. Count unique candidates per collection, not per step.
	a::Census counts;
	counts.Start();
	counts.Check(31, true);
	counts.Check(41, true);
	counts.Check(31, false);
	counts.Start();
	counts.Check(31, true);
	assert(counts.step.passes == 2 && counts.step.checks == 4 && counts.step.repeated == 1);
	assert(counts.step.accepted == 3 && counts.step.repeatAccepted == 0 && counts.step.maxList == 3);
	counts.Check(31, true);
	assert(counts.step.repeatAccepted == 1);
	counts.Next();
	assert(counts.step.passes == 0 && counts.step.maxList == 0 && counts.step.checks == 0);
	counts.Check(0, false);
	assert(counts.step.lost == 1);

	// The same actor in two events differs from a duplicate inside one event.
	a::Memberships snapshot;
	snapshot.Begin();
	snapshot.Event(12);
	snapshot.Member(33);
	snapshot.Member(34);
	snapshot.Event(12);
	snapshot.Member(33);
	snapshot.Member(33);
	snapshot.Event(9);
	snapshot.Member(35);
	auto s = snapshot.summary;
	assert(s.events == 3 && s.combat == 2 && s.members == 5 && s.distinct == 3);
	assert(s.within == 1 && s.maxEvents == 2 && !s.lost);
	snapshot.Begin();
	snapshot.Event(12);
	snapshot.Member(33);
	assert(snapshot.summary.distinct == 1 && snapshot.summary.maxEvents == 1);
}
