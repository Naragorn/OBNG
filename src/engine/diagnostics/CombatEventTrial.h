#pragma once

// Diagnostic candidates for SpectatorEvent (Classic 0x0067CDB0 / 0x0067CC60).
// No writes or ownership. Callers must still run the original in a shadow test.
namespace obng::engine::events {
enum class Action { Original, Duplicate, Insert };
struct Choice {
	Action action;
	int team;
};

// Class B. The last qualifying member wins. Keep the original in charge
// of guard / chase effects, explicit teams, re-entry and unusual lists.
template <typename Id, unsigned Limit = 512>
class JoinTrial {
	Id records[Limit];

public:
	template <class Port>
	Choice Plan(Port& p, Id head, Id entrant, int requestedTeam, bool needsOriginal, unsigned* queries = nullptr) {
		constexpr Choice fallback{Action::Original, 0};
		if (!head || !entrant || requestedTeam != -1 || needsOriginal) return fallback;
		unsigned count = 0;
		for (Id n = head; n; n = p.Next(n)) {
			const Id m = p.Item(n);
			if (!m) break;
			const Id actor = p.Actor(m);
			if (!actor || count == Limit) return fallback;
			if (actor == entrant) return {Action::Duplicate, 0};
			records[count++] = m;
		}
		// In the absence of a match the engine reloads the still-zero
		// prospective team on every iteration, then increments it once.
		const int unmatched = count ? 1 : 0;
		while (count) {
			const Id m = records[--count];
			if (queries) ++*queries;
			if (p.Matches(entrant, p.Actor(m))) return {Action::Insert, p.Team(m)};
		}
		return {Action::Insert, unmatched};
	}
};

// Class A. Only replace the final count after the live cleanup and combat
// checks. A null item can occur before a populated node in a sparse list.
template <class Port, class Id>
bool AtLeastTwo(Port& p, Id head) {
	bool one = false;
	for (Id n = head; n; n = p.Next(n)) {
		if (!p.Item(n)) continue;
		if (one) return true;
		one = true;
	}
	return false;
}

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
