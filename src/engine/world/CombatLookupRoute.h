#pragma once

#include "CombatLookup.h"

namespace obng::engine::lookup {
enum class Decision : unsigned { Inactive, Active, Hit, Miss };

struct Frame {
	unsigned queries{}, events{}, hits{}, misses{}, wrong{};
	unsigned long long ticks{};
};

// One route per thread. The engine is still the only owner of both lists.
// Active/Inactive continue its ordinary lookup or removal. Hit/Miss mean
// the whole active member walk succeeded and membership is already known.
template<class Id>
class Route {
	Search<Id> search;
	Id target{};
	unsigned depth{};
	bool enabled{};

public:
	unsigned mode{}, serial{};
	Frame frame{};
	bool Fast() const {
		if (mode == 3 || mode == 4) return (((serial + 1) & 2) != 0) != (mode == 4);
		return mode == 1 || mode == 5;
	}
	bool Timed() const { return mode == 3 || mode == 4 || mode == 5; }
	bool Outer() const { return depth == 1; }
	bool Searching() const { return enabled; }

	void Begin(Id actor) {
		enabled = !depth && actor && (mode == 2 || Fast());
		++depth;
		if (enabled) {
			target = actor;
			search.Begin();
		} else search.Stop();
		if (depth == 1 && mode >= 2 && actor) ++frame.queries;
	}
	void End() {
		--depth;
		search.Stop();
		enabled = false;
	}

	template<class Port, class Original, class Match>
	Decision Visit(Port& p, Id head, bool sameKind, Original original, Match match) {
		if (mode >= 2 && depth == 1 && sameKind) ++frame.events;
		if (enabled && sameKind) {
			const auto answer = search.Check(p, head, target);
			if (answer != Result::Original) {
				const bool hit = answer == Result::Hit;
				if (mode >= 2) {
					frame.hits += hit;
					frame.misses += !hit;
				}
				if (mode != 2) return hit ? Decision::Hit : Decision::Miss;
				const bool active = original();
				if (!active || match() != hit) {
					++frame.wrong;
					search.Invalidate();
				}
				return active ? Decision::Active : Decision::Inactive;
			}
		}
		// Removals, restarts or flee/other effects can change later events.
		if (enabled) search.Invalidate();
		return original() ? Decision::Active : Decision::Inactive;
	}
};
}
