#pragma once

// Class A. For one synchronous combat query, a stable actor cannot cause
// cleanup. Walk membership to the end even after a hit. Any uncertain case
// hands the entire event to the engine, which owns all mutations and order.
namespace obng::engine::lookup {
enum class Result : unsigned { Original, Hit, Miss };

template<class Id, unsigned Slots = 512, unsigned Limit = 4096>
class Search {
	static_assert(Slots && !(Slots & (Slots - 1)));
	struct Entry { Id actor; unsigned generation; };
	Entry recent[Slots]{};
	unsigned generation{};
	bool enabled{};

	template<class Port>
	bool Stable(Port& p, Id actor) {
		const auto key = static_cast<unsigned>(actor);
		auto& e = recent[((key >> 4) ^ (key >> 13)) & (Slots - 1)];
		if (e.generation == generation && e.actor == actor) return true;
		if (!p.Stable(actor)) return false;
		e = {actor, generation};
		return true;
	}

public:
	void Begin() { Invalidate(); enabled = true; }
	void Stop() { enabled = false; }
	void Invalidate() {
		if (!++generation) {
			for (auto& e : recent) e.generation = 0;
			generation = 1;
		}
	}

	template<bool Expanded = false, class Port>
	Result Check(Port& p, Id head, Id target) {
		if (!enabled || !head || !target) return Result::Original;
		bool fighting = false;
		bool found = false;
		unsigned count = 0;
		for (Id n = head; n; n = p.Next(n)) {
			const Id actor = p.Actor(n);
			if (!actor) break;
			if (++count > Limit) return Result::Original;
			if constexpr (Expanded) {
				if (!fighting && !(fighting = p.Fighting(actor)) && !p.CanContinue()) return Result::Original;
			} else if (count == 1 && !p.Fighting(actor)) return Result::Original;
			if (!Stable(p, actor)) return Result::Original;
			found |= actor == target;
		}
		if constexpr (Expanded) if (!fighting) return Result::Original;
		if (count < 2 || !enabled) return Result::Original;
		return found ? Result::Hit : Result::Miss;
	}
};
}
