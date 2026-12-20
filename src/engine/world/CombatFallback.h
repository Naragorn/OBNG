#pragma once

#include "CombatLookupRoute.h"

namespace obng::engine::lookup {
// Mode 5 observes the first failed guard on the actual walk. Capture the
// form before a fallback can remove the member. Never retain a pointer.
enum class Reason : unsigned {
	Clear, Bypass, Structure, CombatMethod, NotFighting, LifeMethod,
	Flagged, Dead, PackageMethod, Flee, Count
};

struct Fallbacks {
	struct Row { unsigned count{}, first{}, form{}, same{}; };
	Row rows[unsigned(Reason::Count)]{};
	unsigned later{}, pending{};
	Row& operator[](Reason why) { return rows[unsigned(why)]; }
	void Add(Reason why, bool first, unsigned form) {
		auto& r = (*this)[why];
		if (!r.count) r.form = form;
		r.same += r.form == form;
		r.first += first;
		++r.count;
	}
	unsigned Total() const {
		unsigned total = 0;
		for (auto& row : rows) total += row.count;
		return total;
	}
	template<class Emit> void Report(Emit emit) const {
		constexpr const char* names[] = {"clear", "bypass", "structure", "combatMethod", "notFighting",
			"lifeMethod", "flagged", "dead", "packageMethod", "flee"};
		static_assert(sizeof(names) / sizeof(*names) == unsigned(Reason::Count));
		for (unsigned i = 1; i < unsigned(Reason::Count); ++i)
			if (rows[i].count) emit(names[i], rows[i]);
	}
};

template<class Port, class Id, bool Expanded> struct Observed : Port {
	Id head{};
	Reason why{Reason::Structure};
	unsigned form{};
	bool first{}, later{}, pending{};
	bool Record(Reason state, Id actor) {
		if (state == Reason::Clear) return true;
		why = state;
		first = actor == head;
		form = Port::Form(actor);
		return false;
	}
	bool Fighting(Id actor) {
		if (!head) head = actor;
		return Record(Port::CombatState(actor), actor);
	}
	bool CanContinue() {
		later = true;
		return why == Reason::NotFighting;
	}
	bool Stable(Id actor) {
		const auto state = Port::MemberState(actor);
		if constexpr (Expanded) {
			if (state == Reason::Flee && Port::FlightPending(actor)) {
				pending = true;
				return true;
			}
		}
		return Record(state, actor);
	}
};

template<class Port, bool Expanded = false, class Id, class Original, class Match>
Decision Diagnose(Route<Id>& route, Fallbacks& totals, Id head, bool sameKind, Original original, Match match) {
	Observed<Port, Id, Expanded> p;
	const bool counted = route.Outer() && sameKind;
	if (!route.Searching()) p.why = Reason::Bypass;
	const auto before = route.frame.hits + route.frame.misses;
	const auto answer = route.template Visit<Expanded>(p, head, sameKind, original, match);
	if (counted) {
		if (before == route.frame.hits + route.frame.misses) totals.Add(p.why, p.first, p.form);
		else {
			totals.later += p.later;
			// Cache hits need no package inspection. This is a lower bound.
			totals.pending += p.pending;
		}
	}
	return answer;
}
}
