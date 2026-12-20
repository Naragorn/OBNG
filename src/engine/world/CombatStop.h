#pragma once

// Class A. One owner's ally phase in Actor::StopCombat. Never cache across
// actors, the following event cleanup, re-entry or a change of controller.
#include "PeriodicRoute.h"

namespace obng::engine::stop {
using allies::Mode;
using allies::Tick;

struct Sample {
	unsigned calls{}, built{}, raw{}, checks{}, skipped{}, wrong{};
	Tick team{}, whole{}, longest{};
};

// The first stock removal synchronizes the count, except when the owner
// is the controller's attacker (always a no-op). A repeated removal may
// still be necessary: BSSimpleList::Remove removes one occurrence only.
template<class Id, unsigned Slots>
class Removed {
	static_assert(Slots && !(Slots & (Slots - 1)));
	struct Entry { Id controller; unsigned generation; bool absent; };
	Entry entries[Slots]{};
	unsigned generation{};

public:
	void Reset() {
		if (!++generation) {
			for (auto& e : entries) e.generation = 0;
			generation = 1;
		}
	}
	template<class Port>
	static bool Absent(Port& p, Id controller, Id owner) {
		for (Id n = p.Allies(controller); n; n = p.Next(n))
			if (p.Item(n) == owner) return false;
		return true;
	}
	template<class Port>
	bool Redundant(Port& p, Id controller, Id owner) {
		const auto key = static_cast<unsigned>(controller);
		auto& e = entries[(key ^ (key >> 4) ^ (key >> 13)) & (Slots - 1)];
		if (e.generation != generation || e.controller != controller) {
			e = {controller, generation, false};
			return false;
		}
		if (!e.absent) e.absent = Absent(p, controller, owner);
		return e.absent;
	}
};

template<class Id, unsigned Slots = 1024, unsigned Limit = 32768>
class Route {
	allies::Collection<Id, Slots, Limit, true> team;
	Removed<Id, Slots> removed;
	unsigned serial{}, depth{}, arm{};
	Id current{};
	bool interrupted{}, checking{};
	Tick start{};
	bool Timed() const { return mode == Mode::Alternate || mode == Mode::Reverse; }

	template<class Port>
	void Consume(Port& p, Id owner) {
		team.Apply(p);
		team.Reverse([&](Id m) {
			const auto controller = p.Controller(p.Item(m));
			if (!controller) return;
			const bool skip = !interrupted && removed.Redundant(p, controller, owner);
			if (mode != Mode::Compact) {
				++frame[arm].checks;
				frame[arm].skipped += skip;
			}
			if (!skip) p.Remove(controller, owner);
		});
	}

public:
	Mode mode{};
	Sample frame[2]{};

	template<class Log>
	void Report(unsigned step, Tick endUs, Tick frequency, Log log) {
		const auto& a = frame[0];
		const auto& b = frame[1];
		log("StopStep %u %u %llu %llu %u/%u/%u/%u/%u/%u/%llu/%llu/%llu %u/%u/%u/%u/%u/%u/%llu/%llu/%llu",
		    unsigned(mode), step, endUs, frequency,
		    a.calls, a.built, a.raw, a.checks, a.skipped, a.wrong, a.team, a.whole, a.longest,
		    b.calls, b.built, b.raw, b.checks, b.skipped, b.wrong, b.team, b.whole, b.longest);
		frame[0] = frame[1] = {};
	}

	template<class Port, class Original>
	Id Begin(Port& p, Id events, Id owner, Original original) {
		if (mode == Mode::Original) return original();
		if (depth++) {
			interrupted = true;
			return original();
		}
		current = owner;
		interrupted = checking = false;
		arm = !Timed() || (((++serial & 2) != 0) != (mode == Mode::Reverse));
		auto& sample = frame[arm];
		if (mode != Mode::Compact) ++sample.calls;
		if (Timed()) start = p.Now();
		const bool built = arm && team.Build(p, events, owner) && !interrupted;
		const Id list = !built || mode == Mode::Check ? original() : 0;
		if (Timed()) sample.team += p.Now() - start;
		if (!built) return list;
		removed.Reset();
		if (mode != Mode::Compact) {
			++sample.built;
			sample.raw += team.count;
		}
		if (mode == Mode::Check) {
			checking = !interrupted && team.Matches(p, list);
			sample.wrong += !checking;
		} else Consume(p, owner);
		return list;
	}

	// Compare mode runs the stock loop, including the proposed skips.
	template<class Port>
	void Observe(Port& p, Id controller, Id owner) {
		if (depth == 1 && checking && !interrupted && owner == current) {
			auto& sample = frame[1];
			++sample.checks;
			if (removed.Redundant(p, controller, owner)) {
				++sample.skipped;
				sample.wrong += !removed.Absent(p, controller, owner);
			}
		}
		p.Remove(controller, owner);
	}

	template<class Port>
	void End(Port& p) {
		if (!depth || --depth) return;
		checking = false;
		current = 0;
		if (Timed()) {
			auto& sample = frame[arm];
			const Tick elapsed = p.Now() - start;
			sample.whole += elapsed;
			if (elapsed > sample.longest) sample.longest = elapsed;
		}
	}
};
}  // namespace obng::engine::stop
