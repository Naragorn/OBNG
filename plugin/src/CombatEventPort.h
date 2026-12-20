#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace obng::plugin::combat {
using Id = std::uint32_t;
struct Record { Id actor, flags; int team; };
struct Node { Id item, next; };
static_assert(sizeof(Id) == sizeof(void*) && sizeof(Record) == 12 && offsetof(Record, team) == 8);
static_assert(sizeof(Node) == 8 && offsetof(Node, next) == 4);

// Layouts checked against the slot executable and SpectatorPackage.h.
struct Classic {
	// Actor.cpp:1079,1348,7771 and the virtual dispatches at 0x0067CE73/84/95.
	static bool Eligible(Id actor) {
		return actor && actor != Item(0x00B333C4) && Item(Item(actor) + 0x224) == 0x005EA800 &&
		       !reinterpret_cast<bool(__thiscall*)(Id)>(0x005E6C60)(actor);
	}
	static bool Supported(Id member) { return Item(Item(member) + 0x330) == 0x005E6190; }
	static Id Item(Id address) {
		Id word;
		std::memcpy(&word, reinterpret_cast<const void*>(address), sizeof(word));
		return word;
	}
	static Id Actor(Id m) { return Item(m); }
	static Id Next(Id n) { return Item(n + offsetof(Node, next)); }
	static int Team(Id m) { return static_cast<int>(Item(m + offsetof(Record, team))); }
	static bool Matches(Id entrant, Id member) {
		using Disposition = int(__thiscall*)(Id, Id);
		using Controller = Id(__thiscall*)(Id);
		using IsTarget = bool(__thiscall*)(Id, Id);
		if (reinterpret_cast<Disposition>(Item(Item(entrant) + 0x224))(entrant, member) < 80) return false;
		const Id controller = reinterpret_cast<Controller>(Item(Item(member) + 0x330))(member);
		return !controller || !reinterpret_cast<IsTarget>(0x00613670)(controller, entrant);
	}
};

}  // namespace obng::plugin::combat
