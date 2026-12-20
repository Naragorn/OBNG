#include "engine/world/PeriodicAllies.h"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <initializer_list>
#include <vector>

namespace pa = obng::engine::allies;
using Id = std::uint64_t;
constexpr Id base = Id{1} << 36;
struct World {
	struct Entry {
		Id item{}, next{};
		int team{}, side{};
	};
	Entry data[128]{};
	Id cursor = base + 1;
	Id eventList{}, commands[32]{};
	unsigned decisions{}, writes{};
	bool friendly[32]{};
	Id New(Id item, Id next = 0, int team = 0, int side = 0) {
		data[cursor - base] = {item, next, team, side};
		return cursor++;
	}
	Id Event(std::initializer_list<int> actors, int team) {
		Id members{};
		for (int who : actors) {
			Id actor = who < 0 ? -who : who;
			Id record = New(actor, 0, actor == 1 ? team : -1, who < 0);
			members = New(record, members);
		}
		eventList = New(New(members), eventList);
		return members;
	}
	Id Item(Id i) const { return data[i - base].item; }
	Id Next(Id i) const { return data[i - base].next; }
	Id Members(Id event) const { return Item(event); }
	int Side(Id i) const { return data[i - base].side; }
	int Team(Id i) const { return data[i - base].team; }
	void Write(Id i, int team) { ++writes; data[i - base].team = team; }
	Id Process(Id actor) const { return actor == 8 ? 0 : actor; }
	Id Command(Id p) const { assert(p); return commands[p]; }
	bool High(Id p) const { return p != 7; }
	Id Player() const { return 9; }
	bool Friendly(Id actor, Id other) {
		++decisions;
		assert(other == 1 || other == 6);
		return friendly[actor];
	}
};

template <class Pass>
std::vector<Id> Order(Pass& pass, World& w) {
	std::vector<Id> out;
	pass.Emit([&](Id member) { out.insert(out.begin(), w.Item(member)); });
	return out;
}

void OrderAndWrites() {
	World w;
	w.friendly[2] = w.friendly[3] = w.friendly[4] = true;
	// Accepted in visit order: 2,3 then 4,2. Consumer sees 2,4,3 (the last 2 wins).
	Id late = w.Event({1, 2, 4, -3, 5, 7, 8}, 77);
	Id early = w.Event({1, 3, 2, 5}, 42);
	pa::Collection<Id, 16, 16> p;
	assert(p.Build(w, w.eventList, 1));
	assert(w.writes == 0 && p.count == 4 && p.unique == 3 && w.decisions == 4);
	assert(Order(p, w) == std::vector<Id>({2, 4, 3}));
	auto member = [&](Id at, int offset) {
		while (offset--) at = w.Next(at);
		return w.Item(at);
	};
	Id list{};
	for (Id m : {member(early, 1), member(early, 2), member(late, 4), member(late, 5)}) list = w.New(m, list);
	assert(!p.Matches(w, list));
	p.Apply(w);
	assert(w.writes == 4 && p.Matches(w, list));
	assert(!p.Matches(w, w.Next(list)) && !p.Matches(w, w.New(w.Item(list), list)));
	w.friendly[2] = false;
	assert(p.Build(w, w.eventList, 1));
	assert(Order(p, w) == std::vector<Id>({4, 3}));
	assert(!p.Build(w, 0, 1) && !p.Build(w, w.eventList, 0));
}

void Commands() {
	World w;
	w.commands[1] = 9;
	w.commands[3] = 1;
	w.commands[4] = 6;
	w.friendly[9] = true;
	w.Event({4, 3, 8, 9}, 6);
	w.Event({1, 4, 3, -9}, 7);
	pa::Collection<Id, 16, 16> p;
	assert(p.Build(w, w.eventList, 1));
	// Player commands owner, so the 4 -> 6 comparison becomes player against 6.
	assert(w.decisions == 1 && p.count == 4 && p.unique == 3);
	assert(Order(p, w) == std::vector<Id>({3, 9, 4}));
	p.Apply(w);
	assert(w.writes == 2);
}

void Fallback() {
	World w;
	w.friendly[2] = w.friendly[3] = true;
	w.Event({1, 2, 3}, 34);
	pa::Collection<Id, 2, 12> small;
	assert(!small.Build(w, w.eventList, 1));  // Only one event.
	w.Event({1, 2, 3, 4}, 77);
	assert(!small.Build(w, w.eventList, 1));
	pa::Collection<Id, 16, 1> shortList;
	assert(!shortList.Build(w, w.eventList, 1));
	assert(w.writes == 0);
	World empty;
	empty.Event({1, 2}, 12);
	empty.Event({1, 2}, 13);
	assert(small.Build(empty, empty.eventList, 1) && !small.count && small.Matches(empty, 0));
}

// All possible six-event sequences with one to six candidate identities.
// The oracle consumes the complete reversed list and keeps the first successful
// check of each actor. Compare the exact surviving member, not only its actor.
void Sequences() {
	pa::Collection<Id, 16, 16> p;
	for (unsigned code = 0; code < 46656; ++code) {
		World w;
		Id members[6];
		unsigned value = code;
		for (unsigned i = 0; i < 6; ++i) {
			const auto actor = static_cast<int>(2 + value % 6);
			value /= 6;
			w.friendly[actor] = true;
			Id first = w.Event({1, actor}, 100 + i);
			members[i] = w.Item(first);
		}
		std::vector<Id> expected, got;
		bool accepted[8]{};
		for (Id m : members) {
			const auto actor = w.Item(m);
			if (actor != 7 && !accepted[actor]) expected.push_back(m);
			accepted[actor] = true;
		}
		assert(p.Build(w, w.eventList, 1));
		p.Emit([&](Id m) { got.push_back(m); });
		std::reverse(got.begin(), got.end());
		assert(got == expected && got.size() == p.unique);
		p.Apply(w);
		for (int i = 0; i < 6; ++i) {
			assert(w.Team(members[i]) == (w.Item(members[i]) == 7 ? -1 : 100 + i));
		}
	}
}

int main() {
	Sequences();
	OrderAndWrites();
	Commands();
	Fallback();
}
