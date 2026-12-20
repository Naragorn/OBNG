#pragma once

// Team choice and final count for SpectatorEvent (Classic 0x0067CDB0 / 0x0067CC60).
// No writes or ownership. Keep the original in charge of membership and flags.
#include <cstdint>
namespace obng::engine::events {
enum class Action { Original, Duplicate, Insert };
struct Choice {
	Action action;
	int team;
};

// Class B. The last qualifying member wins. Keep the original in charge
// of guard / chase effects, explicit teams, re-entry and unusual lists.
template <typename Id, unsigned Limit = 512>
class TeamSearch {
	Id records[Limit];

public:
	template <bool DuplicateOnly = false, class Port>
	Choice Plan(Port& p, Id head, Id entrant, int requestedTeam, bool needsOriginal, unsigned* queries = nullptr) {
		constexpr Choice fallback{Action::Original, 0};
		if (!head || !entrant || requestedTeam != -1 || needsOriginal) return fallback;
		unsigned count = 0;
		bool duplicate = false;
		for (Id n = head; n; n = p.Next(n)) {
			const Id m = p.Item(n);
			if (!m) break;
			const Id actor = p.Actor(m);
			if (!actor || count == Limit) return fallback;
			if (!p.Supported(actor)) return fallback;
			duplicate |= actor == entrant;
			if constexpr (!DuplicateOnly) records[count] = m;
			++count;
		}
		if (duplicate) return {Action::Duplicate, 0};
		// Guard setup remains in the engine, before any disposition query.
		if constexpr (DuplicateOnly) return fallback;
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

enum class Mode { Original, Live, Compare };
constexpr Mode ModeFor(unsigned raw) {
	return raw == 1 ? Mode::Live : raw == 2 ? Mode::Compare : Mode::Original;
}

// AddActorToEvent sign-extends the low byte. -1 requests the full search.
// Duplicates still pass through the original allocation, guard and free paths.
constexpr std::uint32_t TeamArgument(Choice plan, std::uint32_t original) {
	if (plan.action == Action::Duplicate) return 0;
	if (plan.action == Action::Original || plan.team < -128 || plan.team > 127 || plan.team == -1) return original;
	return static_cast<std::uint32_t>(plan.team);
}
}  // namespace obng::engine::events
