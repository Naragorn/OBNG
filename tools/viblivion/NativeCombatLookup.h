#pragma once

// Included before the pinned event lookup in the local Linux build.
#include <cstdint>
#include <cstdio>
#include <ctime>
#include "engine/world/CombatFallback.h"

int ObngLookupMode();

namespace oblookup {
namespace lk = obng::engine::lookup;
using Id = std::uintptr_t;
using List = BSSimpleList<SpectatorEventActor*>;
using Tick = unsigned long long;
static_assert(sizeof(Id) == 8);
static thread_local lk::Route<Id> route;
static thread_local lk::Fallbacks failures;
using Why = lk::Reason;

template<class T>
Id Key(T* p) { return reinterpret_cast<Id>(p); }

struct Native {
	static Id Actor(Id n) {
		const auto m = reinterpret_cast<List*>(n)->m_item;
		return m ? Key(m->pActor) : 0;
	}
	static Id Next(Id n) { return Key(reinterpret_cast<List*>(n)->m_pkNext); }
	static unsigned Form(Id id) { return reinterpret_cast<::Actor*>(id)->GetFormID(); }
	static Why CombatState(Id id) {
		return reinterpret_cast<::Actor*>(id)->IsInCombat(false) ? Why::Clear : Why::NotFighting;
	}
	static Why MemberState(Id id) {
		auto* a = reinterpret_cast<::Actor*>(id);
		if (a != pPlayer) {
			if (a->IsDead(false)) return Why::Dead;
			if (a->GetDelete() || a->TESForm::GetDisabled()) return Why::Flagged;
		}
		auto* proc = a->GetCurrentAIProcess();
		auto* pack = proc ? proc->GetPackageThatIsRunning() : nullptr;
		return pack && pack->GetPackType() == 16 ? Why::Flee : Why::Clear;
	}
	static bool Fighting(Id id) { return CombatState(id) == Why::Clear; }
	static bool Stable(Id id) { return MemberState(id) == Why::Clear; }
	static bool FlightPending(Id id) {
		auto* a = reinterpret_cast<::Actor*>(id);
		if (a == pPlayer) return false;
		auto* proc = a->GetCurrentAIProcess();
		auto* pack = proc ? proc->GetPackageThatIsRunning() : nullptr;
		return pack && pack->GetPackType() == 16 && !static_cast<FleePackage*>(pack)->GetFleeSucceeded();
	}
};

static Tick Now() {
	timespec t{};
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000000000ULL + t.tv_nsec;
}

struct Scope {
	Tick start;
	Scope(bool combat, ::Actor* actor) : start(combat && route.Timed() ? Now() : 0) {
		route.Begin(combat ? Key(actor) : 0);
	}
	~Scope() {
		route.End();
		if (start) route.frame.ticks += Now() - start;
	}
};

static lk::Decision Inspect(SpectatorEvent* event, ::Actor* actor) {
	Native p;
	auto match = [&] {
		for (auto* n = event->GetActorList(); n && n->m_item; n = n->m_pkNext)
			if (n->m_item->pActor == actor) return true;
		return false;
	};
	auto original = [&] { return event->IsEventStillActive(); };
	if (route.mode >= 6 && route.Fast())
		return lk::Diagnose<Native, true>(route, failures, Key(event->GetActorList()), event->eEventType == 12, original, match);
	if (route.mode >= 5)
		return lk::Diagnose<Native>(route, failures, Key(event->GetActorList()), event->eEventType == 12, original, match);
	return route.Visit(p, Key(event->GetActorList()), event->eEventType == 12, original, match);
}
}  // namespace oblookup

void ObngLookupStep(unsigned long long us) {
	using namespace oblookup;
	const unsigned mode = ObngLookupMode();
	route.mode = mode <= 8 ? mode : 0;
	if (route.mode < 2) return;
	const auto& f = route.frame;
	std::fprintf(stderr, "EventLookup %u %u %llu %u %u %u %u %u %u %llu\n", mode, route.serial, us,
	             unsigned(route.Fast()), f.queries, f.events, f.hits, f.misses, f.wrong, f.ticks);
	if (mode >= 5) {
		if (failures.later || failures.pending)
			std::fprintf(stderr, "EventExtended %u %u %u\n", route.serial, failures.later, failures.pending);
		failures.Report([](const char* reason, const lk::Fallbacks::Row& r) {
			std::fprintf(stderr, "EventReject %u %s %u %u %08X %u\n", route.serial, reason, r.count, r.first, r.form, r.same);
		});
		failures = {};
	}
	++route.serial;
	route.frame = {};
}
