#include "engine/world/CombatLookup.h"
#include "engine/world/CombatLookupRoute.h"

#include <cassert>
#include <cstdint>

namespace lookup = obng::engine::lookup;
using lookup::Result;

template<class Id>
struct World {
	static constexpr Id base = sizeof(Id) == 8 ? static_cast<Id>(0x100000000ULL) : Id{0x1000};
	Id members[7]{0, base + 1, base + 2, base + 3, 0, base + 5, base + 6};
	Id unstable{};
	unsigned visits{};
	bool fighting{true};
	Id next{};
	Id Actor(Id node) { return members[node]; }
	Id Next(Id node) { return node == 6 ? next : node + 1; }
	bool Stable(Id actor) { ++visits; return actor != unstable; }
	bool Fighting(Id actor) { return actor == members[1] && fighting; }
};

template<class Id>
void Test() {
	World<Id> p;
	lookup::Search<Id, 16, 8> q;
	const auto a = p.members[1], b = p.members[2], c = p.members[3];
	assert(q.Check(p, 1, a) == Result::Original);
	q.Begin();
	assert(q.Check(p, 1, a) == Result::Hit);
	assert(q.Check(p, 1, c) == Result::Hit);
	assert(q.Check(p, 1, p.members[6]) == Result::Miss); // empty node terminates membership
	assert(q.Check(p, 1, Id{}) == Result::Original);
	assert(q.Check(p, 0, b) == Result::Original);
	assert(q.Check(p, 3, c) == Result::Original);
	p.unstable = c;
	q.Begin();
	assert(q.Check(p, 1, a) == Result::Original); // a hit must not stop validation
	p.unstable = 0;
	p.fighting = false;
	assert(q.Check(p, 1, b) == Result::Original);
	p.fighting = true;
	p.members[1] = p.members[2] = p.members[3] = a;
	p.visits = 0;
	q.Begin();
	assert(q.Check(p, 1, b) == Result::Miss);
	assert(q.Check(p, 1, a) == Result::Hit);
	assert(p.visits == 1);
	q.Invalidate();
	p.unstable = a;
	assert(q.Check(p, 1, a) == Result::Original);
	p.unstable = 0;
	p.members[4] = b;
	p.next = 1;
	assert(q.Check(p, 1, b) == Result::Original); // cycle / limit
	q.Stop();
	assert(q.Check(p, 1, b) == Result::Original);
}

void TestRoute() {
	using Id = std::uint32_t;
	World<Id> p;
	lookup::Route<Id> route;
	const Id target = p.members[2];
	unsigned originals = 0;
	auto original = [&] { ++originals; return true; };
	auto check = [&](bool type = true) {
		return route.Visit(p, 1, type, original, [&] { return p.members[2] == target; });
	};
	route.mode = 1;
	route.Begin(target);
	assert(check() == lookup::Decision::Hit && !originals);
	assert(check(false) == lookup::Decision::Active && originals == 1);
	p.unstable = target;
	assert(check() == lookup::Decision::Active && originals == 2);
	p.unstable = 0;
	route.Begin(target);
	assert(check() == lookup::Decision::Active);
	route.End();
	assert(check() == lookup::Decision::Active);
	route.End();
	route.mode = 2;
	route.Begin(target);
	assert(check() == lookup::Decision::Active && !route.frame.wrong);
	assert(route.Visit(p, 1, true, original, [] { return false; }) == lookup::Decision::Active);
	assert(route.frame.wrong == 1);
	assert(route.Visit(p, 1, true, [] { return false; }, [] { return true; }) == lookup::Decision::Inactive);
	assert(route.frame.wrong == 2);
	route.End();
	for (unsigned i = 0; i < 8; ++i) {
		route.serial = i;
		route.mode = 3;
		bool fast = i % 4 == 1 || i % 4 == 2;
		assert(route.Fast() == fast);
		route.mode = 4;
		assert(route.Fast() != fast);
	}
}

int main() {
	TestRoute();
	Test<std::uint32_t>();
	Test<std::uint64_t>();
}
