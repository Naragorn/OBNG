#pragma once

// Included in the hash-checked spectator translation unit. The original
// always performs joins and cleanup. Only the main thread collects data.
#include <cstdint>
#include <cstdio>

#include "engine/diagnostics/CombatEventTrial.h"

namespace obtrial {
using Id = std::uintptr_t;
using Record = SpectatorEventActor;
using List = BSSimpleList<Record*>;
static_assert(sizeof(Id) == 8);
static thread_local bool mainThread{};
static obng::engine::events::Study<Id> study;

struct Native {
	static bool Supported(Id) { return true; }
	static Id Item(Id node) { return reinterpret_cast<Id>(reinterpret_cast<List*>(node)->m_item); }
	static Id Next(Id node) { return reinterpret_cast<Id>(reinterpret_cast<List*>(node)->m_pkNext); }
	static Id Actor(Id m) { return reinterpret_cast<Id>(reinterpret_cast<Record*>(m)->pActor); }
	static int Team(Id m) { return reinterpret_cast<Record*>(m)->iTeam; }
	static bool Matches(Id entrant, Id member) {
		auto* a = reinterpret_cast<::Actor*>(entrant);
		auto* b = reinterpret_cast<::Actor*>(member);
		if (a->GetDisposition(b) < 80) return false;
		auto* controller = b->GetCombatController();
		return !controller || !controller->IsActoraCombatTarget(a);
	}
};
}  // namespace obtrial

void ObngTrialJoin(SpectatorEvent* event, Actor* actor, bool side) {
	using namespace obtrial;
	if (!mainThread) return event->AddActorToEvent(actor, side, -1);
	Native p;
	const bool special = !actor || actor == pPlayer || actor->IsActoraGuard();
	study.Join(p, reinterpret_cast<Id>(event->GetActorList()), reinterpret_cast<Id>(actor), -1, special, [&] {
		event->AddActorToEvent(actor, side, -1);
		auto* head = event->GetActorList();
		return head ? reinterpret_cast<Id>(head->m_item) : Id{};
	});
}

bool ObngTrialActive(SpectatorEvent* event) {
	using namespace obtrial;
	const bool result = event->IsEventStillActive();
	if (result && mainThread) {
		Native p;
		study.Active(p, reinterpret_cast<Id>(event->GetActorList()));
	}
	return result;
}

void ObngTrialStep(unsigned long long tick) {
	using namespace obtrial;
	mainThread = true;
	auto& c = study.counts;
	if (!c.active && !c.skips && !c.insertions && !c.duplicates) return;
	std::fprintf(stderr, "EventTrial %llu %llu %llu %llu %llu %llu %llu %llu %llu %llu\n",
	             tick, c.duplicates, c.insertions, c.skips, c.forward, c.reverse, c.active, c.nodes, c.shortWalk, c.wrong);
	c = {};
}
