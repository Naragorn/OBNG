#pragma once

#include "engine/world/CombatEvents.h"

namespace obng::engine::events {
template <typename Id, unsigned Limit = 512>
using JoinTrial = TeamSearch<Id, Limit>;

struct Counts {
	unsigned long long duplicates{}, insertions{}, skips{}, forward{}, reverse{}, active{}, nodes{}, shortWalk{}, wrong{};
};

// Estimate the number of disposition queries and final count visits on the
// same input. The original does all mutations and returns the new head item.
template <typename Id>
class Study {
	JoinTrial<Id> trial;
	bool busy{};

public:
	Counts counts{};

	template <class Port, class Original>
	void Join(Port& p, Id head, Id actor, int requestedTeam, bool special, Original original) {
		if (busy || special || !head || !actor || requestedTeam != -1) {
			++counts.skips;
			original();
			return;
		}
		busy = true;
		const Id before = p.Item(head);
		unsigned queries = 0;
		auto choice = trial.Plan(p, head, actor, requestedTeam, false, &queries);
		if (choice.action == Action::Original) {
			++counts.skips;
			original();
		} else {
			for (Id n = head; n && p.Item(n); n = p.Next(n)) ++counts.forward;
			counts.reverse += queries;
			const Id after = original();
			if (choice.action == Action::Duplicate) {
				++counts.duplicates;
				counts.wrong += before != after;
			} else {
				++counts.insertions;
				counts.wrong += !after || before == after || p.Actor(after) != actor || p.Team(after) != choice.team;
			}
		}
		busy = false;
	}

	// A positive result with a list implies that the engine performed its
	// final count after completing the cleanup. Observe those cases only.
	template <class Port>
	void Active(Port& p, Id head) {
		if (!head) return;
		++counts.active;
		unsigned found = 0;
		for (Id n = head; n; n = p.Next(n)) {
			++counts.nodes;
			counts.shortWalk += found < 2;
			found += p.Item(n) != 0;
		}
		counts.wrong += !AtLeastTwo(p, head) || found < 2;
	}
};
}  // namespace obng::engine::events
