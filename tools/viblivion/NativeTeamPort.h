#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>

#include "engine/world/PeriodicRoute.h"

namespace obally {
namespace pa = obng::engine::allies;
using Id = std::uintptr_t;
using List = BSSimpleList<SpectatorEventActor*>;
static_assert(sizeof(Id) == 8 && sizeof(AllSpectatorEvents) == sizeof(Id));
static_assert(offsetof(List, m_item) == 0 && offsetof(List, m_pkNext) == sizeof(Id));
static_assert(offsetof(SpectatorEventActor, pActor) == 0);

template <class T>
Id Key(T* p) { return reinterpret_cast<Id>(p); }

struct TeamPort {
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
};
}  // namespace obally
