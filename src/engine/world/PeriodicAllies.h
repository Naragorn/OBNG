#pragma once

// Class A. Only the periodic combat consumer ignores every later occurrence of an
// already added actor. The order it sees is the reverse of the event walk.
#include <cstdint>

namespace obng::engine::allies {

template <typename Id, unsigned Slots = 1024, unsigned Limit = 32768, bool AllLevels = false>
class Collection {
	static_assert(Slots && !(Slots & (Slots - 1)));
	struct Entry {
		Id actor;
		unsigned generation, last;
		unsigned char known, accepted;
	};
	struct Hit {
		Id member;
		int team;
		unsigned slot;
	};
	static constexpr unsigned NoWrite = Slots;
	Entry table[Slots]{};
	Hit hits[Limit];
	unsigned generation = 0;

	unsigned Find(Id actor) {
		const auto hash = static_cast<std::uint32_t>((actor >> 3) * 2654435761u);
		unsigned i = (hash ^ (hash >> 16)) & (Slots - 1);
		for (unsigned n = 0; n < Slots; ++n) {
			auto& e = table[i];
			if (e.generation != generation) {
				e = {actor, generation, 0, 0, 0};
				return i;
			}
			if (e.actor == actor) return i;
			i = (i + 1) & (Slots - 1);
		}
		return Slots;
	}

	template <class Port>
	static bool Eligible(Port& p, Id owner, Id actor, bool sameEvent) {
		const Id process = p.Process(actor);
		if (!process) return false;
		if constexpr (!AllLevels) if (sameEvent && !p.High(process)) return false;
		const Id leader = p.Command(process);
		if (leader == owner) return true;
		const Id observing = p.Process(owner);
		const Id commander = observing ? p.Command(observing) : 0;
		if (commander == actor) return true;
		if (!sameEvent) return false;
		const Id subject = leader ? leader : actor;
		if (commander && commander == p.Player()) return p.Friendly(commander, subject);
		return p.Friendly(subject, commander ? commander : owner);
	}

	template <class Port>
	bool Event(Port& p, Id owner, Id head) {
		Id self = 0;
		for (Id n = head; n && p.Item(n); n = p.Next(n)) {
			const Id member = p.Item(n);
			if (p.Item(member) == owner) {
				self = member;
				break;
			}
		}
		// In an event without the owner only a direct command relationship qualifies.
		const unsigned char bit = self ? 1 : 2;
		for (Id n = head; n && p.Item(n); n = p.Next(n)) {
			const Id m = p.Item(n);
			const Id actor = p.Item(m);
			if (!actor) return false;
			if (actor == owner || (self && p.Side(m) != p.Side(self))) continue;
			const unsigned slot = Find(actor);
			if (slot == Slots) return false;
			auto& entry = table[slot];
			if (!(entry.known & bit)) {
				// StopCombat requests all levels. Without a process the game
				// can still test disposition. Leave that case to the engine.
				if constexpr (AllLevels) {
					if (!p.Supported(actor) || (self && !p.Process(actor))) return false;
				}
				entry.known |= bit;
				if (Eligible(p, owner, actor, self != 0)) entry.accepted |= bit;
			}
			if (!(entry.accepted & bit)) continue;
			if (count == Limit) return false;
			hits[count++] = {m, self ? p.Team(self) : 0, slot | (self ? 0u : NoWrite)};
			if (!entry.last) ++unique;
			entry.last = count;
		}
		return true;
	}

public:
	unsigned count = 0, unique = 0;

	// Nothing has been written if the caller needs to fall back.
	template <class Port>
	bool Build(Port& p, Id events, Id owner) {
		count = unique = 0;
		if (!owner || !events || !p.Item(events) || !p.Next(events) || !p.Item(p.Next(events))) return false;
		if (!++generation) {
			for (auto& e : table) e.generation = 0;
			generation = 1;
		}
		for (Id node = events; node && p.Item(node); node = p.Next(node)) {
			if (!Event(p, owner, p.Members(p.Item(node)))) return false;
		}
		return true;
	}

	template <class Port>
	void Apply(Port& p) const {
		for (unsigned i = 0; i < count; ++i) {
			const Hit& h = hits[i];
			if (!(h.slot & NoWrite)) p.Write(h.member, h.team);
		}
	}

	// The engine's AddHead reverses this stream. Keep each actor's last accepted record.
	template <class Append>
	void Emit(Append addHead) const {
		for (unsigned i = 0; i < count; ++i) {
			const Hit& h = hits[i];
			if (table[h.slot & (Slots - 1)].last == i + 1) addHead(h.member);
		}
	}

	// StopCombat consumes all occurrences, in the engine's AddHead order.
	template <class Visit>
	void Reverse(Visit visit) const {
		for (unsigned i = count; i; --i) visit(hits[i - 1].member);
	}

	// Compare every occurrence, even those that the compact result would drop.
	template <class Port>
	bool Matches(Port& p, Id list) const {
		for (unsigned i = count; i; --i) {
			const Hit& h = hits[i - 1];
			if (!list || p.Item(list) != h.member || (!(h.slot & NoWrite) && p.Team(h.member) != h.team)) return false;
			list = p.Next(list);
		}
		return !list;
	}
};
}  // namespace obng::engine::allies
