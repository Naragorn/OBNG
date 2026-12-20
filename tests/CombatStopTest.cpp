#include "engine/world/CombatStop.h"
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <vector>

namespace stop = obng::engine::stop;
using Mode = obng::engine::allies::Mode;

template<class Id> struct Port {
	struct Row { Id item{}, next{}; int team{}, side{}; };
	Row rows[128]{};
	static constexpr Id base = Id(sizeof(Id) == 8 ? 0x100000000ULL : 0);
	Id cursor = base + 1, events{}, unknown{}, missing{};
	Id commands[16]{};
	unsigned queries{}, writes{}, removed{}, clock{};
	std::vector<Id> order;
	std::vector<int> teams;
	Id Node(Id item, Id next = 0, int team = 0, int side = 0) {
		rows[cursor - base] = {item, next, team, side};
		return cursor++;
	}
	Id Item(Id n) { return rows[n - base].item; }
	Id Next(Id n) { return rows[n - base].next; }
	Id Members(Id n) { return Item(n); }
	int Side(Id n) { return rows[n - base].side; }
	int Team(Id n) { return rows[n - base].team; }
	void Write(Id n, int t) { ++writes; rows[n - base].team = t; teams.push_back(t); }
	Id Player() { return base + 9; }
	Id Command(Id p) { return commands[p - base]; }
	Id Process(Id actor) { return actor == missing ? 0 : actor; }
	bool Supported(Id a) { return a != unknown; }
	bool Friendly(Id a, Id) { ++queries; return a != base + 5; }
	Id Controller(Id actor) { return actor == Player() ? 0 : actor; }
	Id allies[16]{};
	unsigned counts[16]{};
	Id Allies(Id c) { return allies[c - base]; }
	void Remove(Id c, Id owner) {
		order.push_back(c);
		if (c == owner) return;
		for (Id n = Allies(c); n; n = Next(n)) {
			if (Item(n) == owner) {
				rows[n - base].item = 0;
				++removed;
				break;
			}
		}
		counts[c - base] = 0;
		for (Id n = Allies(c); n; n = Next(n)) counts[c - base] += Item(n) != 0;
	}
	Id Event(std::initializer_list<int> actors, int team) {
		Id head{};
		for (int a : actors) head = Node(Node(base + std::abs(a), 0, team, a < 0), head);
		events = Node(Node(head), events);
		return head;
	}
	unsigned long long Now() { return ++clock; }
};

template<class Id> void Exercise() {
	Port<Id> p;
	const Id a = p.base + 1, b = p.base + 2, c = p.base + 3;
	p.allies[2] = p.Node(a, p.Node(0, p.Node(a)));
	p.allies[3] = p.Node(b);
	p.Event({1, 2, 3, 5, -6, 9}, 11);
	p.Event({1, 2, 3}, 12);
	p.Event({1, 2, 3}, 13);
	stop::Route<Id, 16, 32> route;
	route.mode = Mode::Compact;
	auto stock = []() -> Id { return 7; };
	assert(route.Begin(p, p.events, a, stock) == 0);
	route.End(p);
	assert(p.order == std::vector<Id>({b, c, b}) && p.removed == 2 && !p.counts[2] && p.counts[3] == 1);
	assert(p.queries == 4 && p.teams == std::vector<int>({13, 13, 12, 12, 11, 11, 11}));
	assert(!p.clock);
	p.allies[3] = p.Node(a);
	assert(route.Begin(p, p.events, a, stock) == 0);
	route.End(p);
	assert(p.removed == 3 && p.order.size() == 5);
	p.unknown = c;
	auto fallback = [&] {
		const auto before = p.writes;
		assert(route.Begin(p, p.events, a, stock) == 7);
		route.End(p);
		assert(p.writes == before);
	};
	fallback();
	p.unknown = 0;
	p.missing = c;
	fallback();
	p.missing = 0;
	p.events = p.Next(p.Next(p.events));
	fallback();
}

template<class Id> void Compare() {
	Port<Id> p;
	const Id a = p.base + 1, b = p.base + 2;
	const auto first = p.Event({1, 2}, 11);
	const auto next = p.Event({1, 2}, 12);
	auto list = p.Node(p.Item(first), p.Node(p.Item(next)));
	stop::Route<Id, 8, 8> route;
	route.mode = Mode::Check;
	auto original = [&] { return list; };
	assert(route.Begin(p, p.events, a, original) == list);
	route.Observe(p, b, a);
	route.Observe(p, b, a);
	route.End(p);
	assert(route.frame[1].built == 1 && route.frame[1].skipped == 1);
	assert(!route.frame[1].wrong && !p.writes && p.order.size() == 2);
	p.rows[p.Item(first) - p.base].team = 33;
	assert(route.Begin(p, p.events, a, original) == list);
	route.End(p);
	assert(route.frame[1].wrong == 1);
	p.rows[p.Item(first) - p.base].team = 11;
	assert(route.Begin(p, p.events, a, original) == list);
	for (int j = 0; j < 2; ++j) route.Observe(p, b, a);
	p.allies[2] = p.Node(a);
	route.Observe(p, b, a);
	route.End(p);
	assert(route.frame[1].wrong == 2 && p.removed == 1);
}

template<class Id> void CompareLists() {
	// All lists of five entries containing owner, unrelated actor and holes.
	for (int mask = 0; mask < 243; ++mask) {
		Port<Id> p;
		const Id owner = p.base + 1, actor = p.base + 2;
		for (int i = 0, m = mask; i < 5; ++i, m /= 3) {
			const Id value = m % 3 == 0 ? 0 : (m % 3 == 1 ? owner : actor);
			p.allies[2] = p.Node(value, p.allies[2]);
		}
		p.counts[2] = 999;
		for (int e = 0; e < 4; ++e) p.Event({1, 2}, 10 + e);
		Port<Id> expected = p;
		for (int i = 0; i < 4; ++i) expected.Remove(actor, owner);
		stop::Route<Id, 8, 8> r;
		r.mode = Mode::Compact;
		assert(r.Begin(p, p.events, owner, [] { return Id{7}; }) == 0);
		r.End(p);
		assert(expected.counts[2] == p.counts[2] && expected.removed == p.removed);
		for (Id n = p.allies[2]; n; n = p.Next(n)) assert(expected.Item(n) == p.Item(n));
	}
}

void CommandsAndCapacity() {
	using Id = std::uint32_t;
	Port<Id> p;
	p.Event({1, 2, -3}, 41);
	p.Event({2, 4, 5}, 42);
	p.commands[2] = 1;
	p.commands[1] = 4;
	stop::Route<Id, 8, 2> shortList;
	shortList.mode = Mode::Compact;
	auto stock = []() -> Id { return 7; };
	assert(shortList.Begin(p, p.events, 1, stock) == 7 && !p.writes && p.order.empty());
	shortList.End(p);
	stop::Route<Id, 8, 8> r;
	r.mode = Mode::Compact;
	assert(r.Begin(p, p.events, 1, stock) == 0);
	r.End(p);
	assert(p.teams == std::vector<int>({41}));
	assert(p.order == std::vector<Id>({2, 4}));
	stop::Removed<Id, 1> cache;
	cache.Reset();
	assert(!cache.Redundant(p, 2, 1) && cache.Redundant(p, 2, 1));
	assert(!cache.Redundant(p, 3, 1) && !cache.Redundant(p, 2, 1));
}

void TimingAndReentry() {
	using Id = std::uint32_t;
	Port<Id> p;
	p.Event({1, 2}, 1);
	p.Event({1, 2}, 2);
	stop::Route<Id, 8, 8> r;
	auto stock = []() -> Id { return 7; };
	assert(r.Begin(p, p.events, 1, stock) == 7 && !p.clock);
	r.mode = Mode::Alternate;
	for (int i = 0; i < 4; ++i) {
		const bool fast = i == 1 || i == 2;
		assert(r.Begin(p, p.events, 1, stock) == (fast ? 0u : 7u));
		r.End(p);
	}
	assert(r.frame[0].calls == 2 && !r.frame[0].built && r.frame[1].built == 2);
	assert(r.frame[1].team == 2 && r.frame[1].whole == 4 && r.frame[1].longest == 2);
	assert(r.frame[1].checks == 4 && r.frame[1].skipped == 2);
	r.mode = Mode::Check;
	const auto order = p.order.size();
	r.Begin(p, p.events, 1, [&] {
		assert(r.Begin(p, p.events, 1, stock) == 7);
		r.Observe(p, 2, 1);
		r.End(p);
		return Id{};
	});
	r.End(p);
	assert(p.order.size() == order + 1 && r.frame[1].wrong == 1);
}

int main() {
	CommandsAndCapacity();
	CompareLists<std::uint32_t>();
	CompareLists<std::uint64_t>();
	TimingAndReentry();
	Exercise<std::uint32_t>();
	Exercise<std::uint64_t>();
	Compare<std::uint32_t>();
	Compare<std::uint64_t>();
}
