#pragma once

#include <cstdint>

namespace obng::engine::allies {
using Id = std::uint32_t;
enum class Visit { First, Repeat, Unknown };

template <unsigned N>
class Seen {
	static_assert(N && !(N & (N - 1)));
	struct Entry {
		Id actor{}, generation{};
		unsigned last{}, events{};
	};
	Entry table[N]{};
	Id generation = 1;

public:
	void Clear() {
		if (!++generation) {
			for (auto& e : table) e = {};
			generation = 1;
		}
	}

	Visit VisitActor(Id actor, unsigned event, unsigned& frequency, bool& within) {
		if (!actor) return Visit::Unknown;
		unsigned index = ((actor >> 3) * 2654435761u) & (N - 1);
		for (unsigned i = 0; i < N; ++i) {
			auto& e = table[index];
			if (e.generation != generation) {
				e = {actor, generation, event, 1};
				frequency = 1;
				return Visit::First;
			}
			if (e.actor == actor) {
				within = e.last == event;
				e.last = event;
				e.events += !within;
				frequency = e.events;
				return Visit::Repeat;
			}
			index = (index + 1) & (N - 1);
		}
		return Visit::Unknown;
	}

	Visit Visit(Id actor) {
		unsigned count{};
		bool within{};
		return VisitActor(actor, 0, count, within);
	}
};

struct Snapshot {
	unsigned events{}, combat{}, members{}, distinct{}, within{}, maxEvents{}, lost{};
};

struct Memberships {
	Snapshot summary;
	Seen<4096> actors;

	void Begin() {
		summary = {};
		actors.Clear();
	}
	void Event(unsigned type) {
		++summary.events;
		summary.combat += type == 12;
	}
	void Member(Id actor) {
		unsigned count{};
		bool within{};
		const auto result = actors.VisitActor(actor, summary.events, count, within);
		++summary.members;
		summary.within += within;
		summary.distinct += result == Visit::First;
		summary.lost += result == Visit::Unknown;
		if (count > summary.maxEvents) summary.maxEvents = count;
	}
};

struct Counts {
	unsigned passes{}, checks{}, accepted{}, repeated{}, repeatAccepted{}, maxList{}, lost{};
};

struct Census {
	Seen<4096> seen;
	Counts step;
	unsigned length{};

	void Next() {
		step = {};
		length = 0;
		seen.Clear();
	}
	void Start() {
		++step.passes;
		length = 0;
		seen.Clear();
	}
	void Check(Id actor, bool added) {
		const auto state = seen.Visit(actor);
		++step.checks;
		step.accepted += added;
		step.repeated += state == Visit::Repeat;
		step.repeatAccepted += state == Visit::Repeat && added;
		step.lost += state == Visit::Unknown || !step.passes;
		if (++length > step.maxList) step.maxList = length;
	}
};
}  // namespace obng::engine::allies
