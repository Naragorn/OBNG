#pragma once

// Included at the end of the pinned SpectatorPackage translation unit.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>

#include "engine/world/PeriodicRoute.h"

int ObngAllyMode();

namespace obally {
namespace pa = obng::engine::allies;
using Id = std::uintptr_t;
using List = BSSimpleList<SpectatorEventActor*>;
static_assert(sizeof(Id) == 8 && sizeof(AllSpectatorEvents) == sizeof(Id));
static_assert(offsetof(List, m_item) == 0 && offsetof(List, m_pkNext) == sizeof(Id));
static_assert(offsetof(SpectatorEventActor, pActor) == 0);
static thread_local pa::Route<Id> route;

template <class T>
Id Key(T* p) { return reinterpret_cast<Id>(p); }

struct Native {
	static Id Item(Id node) {
		Id pointer;
		std::memcpy(&pointer, reinterpret_cast<void*>(node), sizeof(pointer));
		return pointer;
	}
	static Id Next(Id node) { return Item(node + sizeof(Id)); }
	static Id Members(Id event) { return Key(reinterpret_cast<SpectatorEvent*>(event)->GetActorList()); }
	static int Side(Id m) { return reinterpret_cast<SpectatorEventActor*>(m)->bBadGuy; }
	static int Team(Id m) { return reinterpret_cast<SpectatorEventActor*>(m)->iTeam; }
	static void Write(Id m, int value) { reinterpret_cast<SpectatorEventActor*>(m)->iTeam = value; }
	static Id Process(Id actor) { return Key(reinterpret_cast<Actor*>(actor)->GetCurrentAIProcess()); }
	static bool High(Id process) { return reinterpret_cast<BaseProcess*>(process)->GetProcessLevel() == PROCESS_TYPE_HIGH; }
	static Id Command(Id process) { return Key(reinterpret_cast<BaseProcess*>(process)->GetCommandingActor()); }
	static Id Player() { return Key(pPlayer); }
	static bool Friendly(Id subject, Id toward) {
		auto* a = reinterpret_cast<Actor*>(subject);
		auto* b = reinterpret_cast<Actor*>(toward);
		const int disposition = a->GetDisposition(b);
		const int aggression = a->GetActorValue(ActorValue::AGGRESSION);
		const float distance = a->GetDistanceFromReference(b, false);
		const bool fighting = a->IsInCombat(true);
		return AiFormulas::WantsEngageCombat(disposition, 0, aggression, distance, fighting, a->IsCreature(), false, 100) <= 0;
	}
	static bool Prepend(Id& result, Id m) {
		auto* node = new List(reinterpret_cast<SpectatorEventActor*>(m));
		if (!node) return false;
		node->m_pkNext = reinterpret_cast<List*>(result);
		result = Key(node);
		return true;
	}
	static void Free(Id result) {
		if (auto* list = reinterpret_cast<List*>(result)) {
			list->RemoveAll();
			delete list;
		}
	}
	static pa::Tick Now() {
		timespec t{};
		clock_gettime(CLOCK_MONOTONIC, &t);
		return t.tv_sec * 1000000ULL + t.tv_nsec / 1000;
	}
};
}  // namespace obally

#ifndef OBNG_ALLIES_GAME
void ObngAllyStep(unsigned long long us) {
	using namespace obally;
	route.mode = pa::Setting(ObngAllyMode());
	if (route.mode != pa::Mode::Original && route.mode != pa::Mode::Compact) {
		route.Step(us, [](const char* text) { std::fprintf(stderr, "%s\n", text); });
	}
}
#endif

static obally::List* CollectForController(AllSpectatorEvents& events, Actor* actor) {
	using namespace obally;
#ifdef OBNG_ALLIES_GAME
	route.mode = ObngAllyMode() == 1 ? pa::Mode::Compact : pa::Mode::Original;
#endif
	Native p;
	auto original = [&] { return Key(events.GetActorsOnTeam(actor, PROCESS_TYPE_HIGH)); };
	return reinterpret_cast<List*>(route.Get(p, p.Item(Key(&events)), Key(actor), original));
}


obally::List* ObngPeriodicAllies(AllSpectatorEvents& events, Actor* actor) {
#ifdef OBNG_ALLIES_OVERLAP
	// Only the benchmark binary makes a private registry. Keep each event's
	// copies adjacent so the ordering of distinct candidates is unchanged.
	using namespace obally;
	static bool reported = false;
	if (!reported) {
		std::fprintf(stderr, "AllyOverlap synthetic 63 references, bounded to whole copies\n");
		reported = true;
	}
	SpectatorEvent* source[32];
	unsigned count = 0;
	for (Id n = Native::Item(Key(&events)); n && Native::Item(n); n = Native::Next(n)) {
		if (count == 32) return CollectForController(events, actor);
		source[count++] = reinterpret_cast<SpectatorEvent*>(Native::Item(n));
	}
	if (count && count < 32) {
		AllSpectatorEvents repeated;
		const unsigned copies = 63 / count;
		for (unsigned i = count; i; --i) {
			for (unsigned j = 0; j < copies; ++j) repeated.AddEvent(source[i - 1]);
		}
		return CollectForController(repeated, actor);
	}
#endif
	return CollectForController(events, actor);
}
