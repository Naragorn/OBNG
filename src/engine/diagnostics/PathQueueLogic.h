#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// Diagnostic observations only. An equal destination is not proof that
// the actor, obstacles, flags, or path result can be reused.
namespace obng::engine::path_queue {

using Handle = std::uint32_t;
using Tick = std::uint64_t;

struct Destination {
	Handle cell, world, x, y, z;  // exact coordinate bits as supplied
	constexpr bool operator==(const Destination&) const = default;
};
static_assert(sizeof(Destination) == 20);

struct Time {
	Tick calls{}, ticks{}, peak{};
	void Add(Tick duration) {
		++calls;
		ticks += duration;
		if (duration > peak) peak = duration;
	}
};

struct Window {
	Tick from{}, until{};
	Time requests, checks, removes, updates, inlineBuilds, waitSuccess, waitFailure;
	Tick immediate{}, ignored{}, sameWaiting{}, sameSuccess{}, sameFailure{}, changed{}, cancelled{};
	Tick pending{}, success{}, failure{}, unmatched{}, lost{};
	Tick high{}, ordinary{}, peakDepth{}, inFlight{}, idleWithQueue{};
};

enum class State : std::uint8_t { Waiting, Success, Failure };

struct Entry {
	Handle builder{}, actor{};
	Destination target{};
	State state{};
	Tick first{};
};

// Used on the game thread only. Keep the bounded search even on a full
// table. Do not evict pending observations to make room for a new one.
template <std::size_t Capacity = 2048, std::size_t Probes = 12>
class Observer {
	static_assert(Capacity && !(Capacity & (Capacity - 1)) && Probes && Probes <= Capacity);
	std::array<Entry, Capacity> entries_{};
	Window window_{};

	Entry* Find(Handle builder, Handle actor, bool insert) {
		if (!actor || !builder) return nullptr;
		const auto mixed = (actor >> 3) * 0x9E3779B9u;
		const auto hash = (mixed ^ (mixed >> 16)) & (Capacity - 1);
		Entry* free = nullptr;
		Entry* old = nullptr;
		for (std::size_t i = 0; i < Probes; ++i) {
			auto& e = entries_[(hash + i) & (Capacity - 1)];
			if (e.actor == actor && e.builder == builder) return &e;
			if (!e.actor && !free) free = &e;
			if (e.state != State::Waiting && (!old || e.first < old->first)) old = &e;
		}
		if (!insert) return nullptr;
		if (!free) {
			++window_.lost;
			free = old;
		}
		if (free) *free = {};
		return free;
	}

public:
	void Request(Handle builder, Handle actor, Destination target, bool immediate, Tick at, Tick duration) {
		window_.requests.Add(duration);
		if (!builder || !actor || (!target.cell && !target.world)) {
			++window_.ignored;
			return;
		}
		window_.immediate += immediate;
		auto* const e = Find(builder, actor, true);
		if (!e) return;
		if (e->actor && e->target == target) {
			if (e->state == State::Waiting) {
				++window_.sameWaiting;
				return;  // keep the first request tick across repeat polls
			}
			++(e->state == State::Success ? window_.sameSuccess : window_.sameFailure);
		} else if (e->actor && e->state == State::Waiting) ++window_.changed;
		*e = {builder, actor, target, State::Waiting, at};
	}

	void Check(Handle builder, Handle actor, bool ready, bool success, Tick at, Tick duration) {
		window_.checks.Add(duration);
		if (!ready) {
			++window_.pending;
			return;
		}
		++(success ? window_.success : window_.failure);
		auto* const e = Find(builder, actor, false);
		if (!e || e->state != State::Waiting || at < e->first) {
			++window_.unmatched;
			return;
		}
		e->state = success ? State::Success : State::Failure;
		(success ? window_.waitSuccess : window_.waitFailure).Add(at - e->first);
	}

	void Remove(Handle builder, Handle actor, Tick duration) {
		window_.removes.Add(duration);
		if (auto* e = Find(builder, actor, false)) {
			window_.cancelled += e->state == State::Waiting;
			*e = {};
		}
	}

	void Build(Tick duration) { window_.inlineBuilds.Add(duration); }

	// Point sample after the manager update. Map totals include the in-flight path.
	void Update(Handle high, Handle ordinary, bool current, Tick duration) {
		window_.updates.Add(duration);
		window_.high += high;
		window_.ordinary += ordinary;
		const Tick depth = Tick{high} + ordinary;
		if (depth > window_.peakDepth) window_.peakDepth = depth;
		window_.inFlight += current;
		window_.idleWithQueue += !current && depth;
	}

	Window Cut(Tick at) {
		Window result = window_;
		result.until = at;
		window_ = {};
		window_.from = at;
		return result;
	}
};

}  // namespace obng::engine::path_queue
