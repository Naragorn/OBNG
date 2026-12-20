#pragma once

// Included at the end of the pinned SpectatorPackage translation unit.
#include "NativeTeamPort.h"
#include "engine/world/CombatStop.h"

namespace obstop {
using obally::Id;
using obally::Key;
using obally::List;
namespace pa = obng::engine::allies;
static obng::engine::stop::Route<Id> route;
static thread_local bool mainThread{};

struct Port : obally::TeamPort {
	// Native uses the fork's virtual dispatch, including the player override.
	static bool Supported(Id) { return true; }
	static Id Controller(Id actor) { return Key(reinterpret_cast<Actor*>(actor)->GetCombatController()); }
	static Id Allies(Id controller) { return Key(reinterpret_cast<CombatController*>(controller)->GetCurrentAllies()); }
	static void Remove(Id controller, Id owner) {
		reinterpret_cast<CombatController*>(controller)->CheckRemoveAlly(reinterpret_cast<Actor*>(owner));
	}
	static pa::Tick Now() {
		timespec t{};
		clock_gettime(CLOCK_MONOTONIC, &t);
		return t.tv_sec * 1000000000ULL + t.tv_nsec;
	}
};
}  // namespace obstop

void ObngStopStep(int setting, unsigned long long us) {
	using namespace obstop;
	mainThread = true;
#ifdef OBNG_STOP_GAME
	route.mode = setting == 1 ? pa::Mode::Compact : pa::Mode::Original;
#else
	static unsigned serial;
	route.mode = pa::Setting(setting);
	if (route.mode != pa::Mode::Original && route.mode != pa::Mode::Compact) {
		route.Report(serial++, us, 1000000000ULL, [](const char* format, auto... args) {
			std::fprintf(stderr, format, args...);
			std::fputc('\n', stderr);
		});
	}
#endif
}

obally::List* ObngStopBegin(AllSpectatorEvents& events, Actor* actor) {
	using namespace obstop;
	auto original = [&] { return Key(events.GetActorsOnTeam(actor, PROCESS_TYPE_COUNT)); };
	if (!mainThread || route.mode == pa::Mode::Original) return reinterpret_cast<List*>(original());
	Port p;
	auto result = route.Begin(p, p.Item(Key(&events)), Key(actor), original);
	if (route.mode == pa::Mode::Compact) route.End(p);
	return reinterpret_cast<List*>(result);
}

#ifndef OBNG_STOP_GAME
bool ObngStopChecking() {
	return obstop::mainThread && obstop::route.mode == obstop::pa::Mode::Check;
}

void ObngStopObserve(CombatController* controller, Actor* actor) {
	using namespace obstop;
	if (!mainThread || route.mode != pa::Mode::Check) return controller->CheckRemoveAlly(actor);
	Port p;
	route.Observe(p, Key(controller), Key(actor));
}

void ObngStopEnd() {
	using namespace obstop;
	if (!mainThread || route.mode == pa::Mode::Compact) return;
	Port p;
	route.End(p);
}
#endif
