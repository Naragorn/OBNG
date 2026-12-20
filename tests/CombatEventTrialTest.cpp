#include "engine/diagnostics/CombatEventTrial.h"

#include <cassert>
#include <cstdint>

namespace ev = obng::engine::events;

template <class Id>
struct Fixture {
	struct Record {
		Id actor;
		int team, disposition;
		bool targets;
	};
	Record data[10]{};
	unsigned size{}, queries{}, visits{};
	Id base;
	explicit Fixture(Id high) : base(high) {}
	Id Item(Id i) { ++visits; return data[i - base].actor ? i : 0; }
	Id Next(Id i) const { return i == base + size ? 0 : i + 1; }
	Id Actor(Id m) const { return data[m - base].actor; }
	static bool Supported(Id) { return true; }
	int Team(Id m) const { return data[m - base].team; }
	bool Matches(Id entrant, Id member) {
		++queries;
		assert(entrant == base && member > base);
		const auto& r = data[member - base];
		return r.disposition >= 80 && !r.targets;
	}
};

// Independent forward oracle. A match updates the prospective team even if
// the record will ultimately be discarded because the entrant already exists.
template <class Id>
ev::Choice Expected(const Fixture<Id>& p) {
	int result = p.size ? 1 : 0;
	bool duplicate = false;
	for (unsigned i = 1; i <= p.size; ++i) {
		const auto& r = p.data[i];
		if (r.disposition >= 80 && !r.targets) result = r.team;
		duplicate |= r.actor == p.base;
	}
	return duplicate ? ev::Choice{ev::Action::Duplicate, 0} : ev::Choice{ev::Action::Insert, result};
}

template <class Id>
void Sequences(Id base) {
	ev::JoinTrial<Id, 8> trial;
	for (unsigned size = 0; size <= 8; ++size) {
		for (unsigned code = 0; code < (1u << (size * 2)); ++code) {
			Fixture<Id> p(base);
			p.size = size;
			for (unsigned i = 1; i <= size; ++i) {
				unsigned kind = (code >> ((i - 1) * 2)) & 3;
				p.data[i] = {kind == 3 ? base : base + i, int(i) - 4, kind == 0 ? 79 : 80, kind == 2};
			}
			auto choice = trial.Plan(p, base + 1, base, -1, false);
			const auto expected = Expected(p);
			assert(choice.action == expected.action && choice.team == expected.team);
			assert(p.queries <= size && (!p.queries || choice.action != ev::Action::Duplicate));
			if (choice.action == ev::Action::Insert && size && p.data[size].disposition == 80 && !p.data[size].targets)
				assert(p.queries == 1);
		}
	}
}

void Fallback() {
	Fixture<unsigned> p(32);
	p.size = 3;
	for (unsigned i = 1; i <= 3; ++i) p.data[i] = {i + 32, 7, 85, false};
	ev::JoinTrial<unsigned, 2> trial;
	assert(trial.Plan(p, 33, 32, -1, false).action == ev::Action::Original);
	assert(trial.Plan(p, 33, 0, -1, false).action == ev::Action::Original);
	assert(trial.Plan(p, 0, 32, -1, false).action == ev::Action::Original);
	p.size = 2;
	assert(trial.Plan(p, 33, 32, 4, false).action == ev::Action::Original);
	p.data[1].actor = 32;
	assert(trial.Plan(p, 33, 32, -1, true).action == ev::Action::Original);
	assert(!p.queries);
}

void ActivityThreshold() {
	Fixture<unsigned> p(32);
	p.size = 8;
	assert(!ev::AtLeastTwo(p, 0u));
	for (unsigned mask = 0; mask < 256; ++mask) {
		unsigned count = 0;
		for (unsigned i = 1; i <= p.size; ++i) {
			p.data[i].actor = (mask >> (i - 1)) & 1;
			count += p.data[i].actor;
		}
		p.visits = 0;
		assert(ev::AtLeastTwo(p, 33u) == (count >= 2));
		if ((mask & 3) == 3) assert(p.visits == 2);
	}
}

void CompareWithGame() {
	Fixture<unsigned> f(32);
	f.size = 3;
	f.data[1] = {32, 7, 85, false};
	f.data[2] = {33, 2, 88, false};
	f.data[3] = {34, 7, 80, false};
	ev::Study<unsigned> study;
	unsigned calls = 0;
	auto add = [&] { ++calls; return 33u; };
	study.Join(f, 33, 32, -1, false, add);
	study.Join(f, 34, 32, -1, false, add);
	study.Join(f, 34, 32, -1, true, add);
	study.Active(f, 33);
	auto& c = study.counts;
	assert(c.duplicates == 1 && c.insertions == 1 && c.skips == 1 && calls == 3);
	assert(c.forward == 5 && c.reverse == 1 && c.active == 1 && c.nodes == 3 && c.shortWalk == 2 && !c.wrong);
	study.Join(f, 34, 32, -1, false, [&] { return 34u; });  // missing insertion
	f.data[1].team = 44;
	study.Join(f, 34, 32, -1, false, add);
	study.Join(f, 33, 32, -1, false, [&] { return 34u; });  // duplicate changed head
	study.Active(f, 35);  // only one member
	assert(c.wrong == 4);
	study.Join(f, 33, 32, -1, false, [&] {
		study.Join(f, 33, 32, -1, false, add);
		return 33u;
	});
	assert(c.skips == 2 && calls == 5 && c.wrong == 4);
}

int main() {
	CompareWithGame();
	Sequences<std::uint32_t>(32);
	Sequences<std::uint64_t>(1ULL << 40);
	Fallback();
	ActivityThreshold();
}
