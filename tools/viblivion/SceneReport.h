#pragma once

// At the bottom of the hash-checked SpectatorPackage translation unit.
#include <cstddef>
#include <cstring>
#include <type_traits>
#include "engine/diagnostics/CombatOrigins.h"

namespace sceneprobe {
using Id = std::uintptr_t;
using List = BSSimpleList<SpectatorEvent*>;
using Members = BSSimpleList<SpectatorEventActor*>;
static_assert(sizeof(Id) == 8 && sizeof(List) == 16 && sizeof(Members) == 16, "x64 list");
static_assert(offsetof(List, m_item) == 0 && offsetof(List, m_pkNext) == sizeof(Id), "event nodes");
static_assert(offsetof(Members, m_item) == 0 && offsetof(Members, m_pkNext) == sizeof(Id), "member nodes");
static_assert(std::is_standard_layout<AllSpectatorEvents>::value &&
              sizeof(AllSpectatorEvents) == sizeof(List*), "single list");

thread_local bool mainThread = false;
State data;
namespace origin = obng::engine::origins;
static origin::Stats combat, detect;

struct Events {
	static Id Read(Id address) {
		Id word;
		std::memcpy(&word, reinterpret_cast<const void*>(address), sizeof(word));
		return word;
	}
	static Id Item(Id n) { return Read(n); }
	static Id Next(Id n) { return Read(n + sizeof(Id)); }
	static bool Combat(Id e) { return reinterpret_cast<SpectatorEvent*>(e)->eEventType == PTYPE_COMBAT; }
	static Id Members(Id e) { return reinterpret_cast<Id>(reinterpret_cast<SpectatorEvent*>(e)->GetActorList()); }
	static Id Actor(Id m) { return reinterpret_cast<Id>(reinterpret_cast<SpectatorEventActor*>(m)->pActor); }
};

void Seed(bool detection, const void* event, const void* first, const void* second) {
	if (!mainThread) return;
	Events p;
	auto& s = detection ? detect : combat;
	const Id list = p.Read(reinterpret_cast<Id>(&SpectatorEventsRunning));
	s.Seed(p, list, reinterpret_cast<Id>(event), reinterpret_cast<Id>(first), reinterpret_cast<Id>(second),
	       reinterpret_cast<Id>(pPlayer));
}

void Target(const void* list, bool player) {
	if (!mainThread) return;
	Events p;
	combat.Target(p, reinterpret_cast<Id>(list), player);
}

void Step(Tick tick) {
	const auto write = [](const char* format, auto... args) {
		std::fprintf(stderr, format, args...);
		std::fputc('\n', stderr);
	};
	if (mainThread) {
		auto& t = data.totals;
		write("Skeleton %llu roots=%u ns=%llu transforms=%u controllers=%u collisions=%u upward=%u shared=%u "
		      "skin=%u bones=%u skinNs=%llu rootsCollision=%u rootsController=%u nested=%u lost=%u",
		      tick, t.roots, t.rootNs, t.transforms, t.controllers, t.collisions, t.upward, t.shared, t.skin, t.bones,
		      t.skinNs, t.withCollision, t.withController, t.nested, t.lost + data.depth);
		origin::Report(write, "combat", tick, combat);
		origin::Report(write, "detect", tick, detect);
	}
	data.totals = {};
	data.seen.Reset();
	combat = {};
	detect = {};
	mainThread = true;
}
}  // namespace sceneprobe
