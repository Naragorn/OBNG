#pragma once

// Included at the end of the pinned SpectatorPackage translation unit.
#include "NativeTeamPort.h"

int ObngAllyMode();

namespace obally {
static thread_local pa::Route<Id> route;

struct Native : TeamPort {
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
