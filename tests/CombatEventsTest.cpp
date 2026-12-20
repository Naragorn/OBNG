#include "engine/world/CombatEvents.h"
#include "engine/diagnostics/CombatJoinTiming.h"

#include <cassert>
#include <cstdint>
#include <initializer_list>

namespace ev = obng::engine::events;
using Id = std::uint32_t;
struct Game {
	Id actors[5]{0, 9, 3, 5, 6};
	int teams[5]{0, 5, 17, 1, 84};
	Id unknown{};
	int queries{};
	Id Next(Id n) { return n < 4 ? n + 1 : 0; }
	Id Item(Id n) { return n; }
	Id Actor(Id n) { return actors[n]; }
	int Team(Id n) { return teams[n]; }
	bool Supported(Id actor) { return actor != unknown; }
	bool Matches(Id, Id member) { ++queries; return member == 3 || member == 9; }
};

void TestDuplicateOnly() {
	ev::TeamSearch<Id, 4> search;
	Game g;
	for (Id entrant = 1; entrant <= 10; ++entrant) {
		const bool duplicate = entrant == 9 || entrant == 3 || entrant == 5 || entrant == 6;
		for (int requested : {-1, 0, 1}) {
			const auto answer = search.Plan<true>(g, 1u, entrant, requested, false);
			const bool shortcut = duplicate && requested == -1;
			assert(answer.action == (shortcut ? ev::Action::Duplicate : ev::Action::Original));
			assert(ev::TeamArgument(answer, unsigned(requested)) == (shortcut ? 0u : unsigned(requested)));
		}
	}
	g.unknown = 6;
	assert(search.Plan<true>(g, 1u, 9u, -1, false).action == ev::Action::Original);
	g.unknown = 0;
	g.actors[3] = 0;
	assert(search.Plan<true>(g, 1u, 9u, -1, false).action == ev::Action::Original);
	g.actors[3] = 5;
	ev::TeamSearch<Id, 3> shortSearch;
	assert(shortSearch.Plan<true>(g, 1u, 9u, -1, false).action == ev::Action::Original);
	assert(g.queries == 0);
}

int main() {
	TestDuplicateOnly();
	for (unsigned order : {1u, 2u}) {
		ev::JoinTiming t;
		t.order = order;
		t.Start(40);
		assert(t.start == 40);
		for (unsigned i = 0; i < 12; ++i) {
			assert(t.Fast() == ((i % 4 == 1 || i % 4 == 2) != (order == 2)));
			t.Add(25);
			t.Add(75);
			assert(t.calls == 2 && t.ticks == 100);
			t.Start(40 + (i + 1) * 200);
			assert(!t.calls && !t.ticks && t.serial == i + 1);
		}
	}
	using ev::Mode;
	assert(ev::ModeFor(0) == Mode::Original && ev::ModeFor(3) == Mode::Original);
	assert(ev::ModeFor(1) == Mode::Live && ev::ModeFor(2) == Mode::Compare);
	ev::TeamSearch<Id, 4> search;
	Game g;
	auto choose = [&](Id entrant, unsigned word = 0xFFFFFFFFu, bool skip = false) {
		auto plan = search.Plan(g, 1u, entrant, static_cast<signed char>(word), skip);
		return ev::TeamArgument(plan, word);
	};
	assert(choose(7) == 17 && g.queries == 3);
	assert(choose(9) == 0 && g.queries == 3);
	assert(choose(7, 0xABCD0001) == 0xABCD0001 && g.queries == 3);
	assert(choose(7, 0xFFFFFFFFu, true) == 0xFFFFFFFFu);
	g.unknown = 6;
	assert(choose(7) == 0xFFFFFFFFu && choose(9) == 0xFFFFFFFFu && g.queries == 3);
	g.unknown = 0;
	for (int team : {-129, -128, -2, -1, 0, 1, 127, 128, 256}) {
		g.teams[2] = team;
		unsigned expected = team < -128 || team > 127 || team == -1 ? 0xFFFFFFFFu : unsigned(team);
		assert(choose(7) == expected);
	}
	g.actors[2] = 0;
	assert(choose(9) == 0xFFFFFFFFu);
	assert(search.Plan(g, 0u, 3u, -1, false).action == ev::Action::Original);
	assert(ev::AtLeastTwo(g, 3u) && !ev::AtLeastTwo(g, 4u));
}
