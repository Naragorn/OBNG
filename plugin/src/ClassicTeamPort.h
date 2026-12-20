#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "Types.h"

namespace obng::plugin::allies {
using Id = std::uint32_t;
// Slot 12ce4840 disassembly 0x0067C880..0x0067CB4B. Independent layouts in
// SpectatorPackage.h, MobileObject.h, Actor.h and BaseProcess.h. See actor-frame-map.md.
struct Node { Id item, next; };
struct Member { Id actor; UInt8 side; UInt8 padding[3]; int team; };
static_assert(sizeof(Node) == 8 && offsetof(Node, next) == 4 && sizeof(Id) == sizeof(void*));
static_assert(sizeof(Member) == 12 && offsetof(Member, side) == 4 && offsetof(Member, team) == 8);

struct TeamPort {
	static Id Item(Id address) {
		Id word;
		std::memcpy(&word, reinterpret_cast<void*>(address), sizeof(word));
		return word;
	}
	static Id Next(Id node) { return Item(node + offsetof(Node, next)); }
	static Id Members(Id event) { return Item(event); }
	static int Side(Id m) { return *reinterpret_cast<UInt8*>(m + offsetof(Member, side)); }
	static int Team(Id m) { return static_cast<int>(Item(m + offsetof(Member, team))); }
	static void Write(Id m, int value) {
		std::memcpy(reinterpret_cast<void*>(m + offsetof(Member, team)), &value, sizeof(value));
	}
	static Id Player() { return Item(0x00B333C4); }
	static Id Process(Id actor) { return Item(actor + 0x58); }
	static Id Command(Id process) { return reinterpret_cast<Id(__thiscall*)(Id)>(Item(Item(process) + 0x3D0))(process); }
	static bool High(Id process) { return reinterpret_cast<Id(__thiscall*)(Id)>(Item(Item(process) + 8))(process) == 0; }

	static bool Friendly(Id subject, Id toward) {
		// Preserve the evaluation order and the single-precision distance passed at 0x0067CAB3.
		const Id vtable = Item(subject);
		const bool creature = reinterpret_cast<bool(__thiscall*)(Id)>(0x005E3270)(subject);
		const bool fighting = reinterpret_cast<bool(__thiscall*)(Id, bool)>(Item(vtable + 0x334))(subject, true);
		const float distance = reinterpret_cast<float(__thiscall*)(Id, Id, bool)>(0x004D7E90)(subject, toward, false);
		using Query = int(__thiscall*)(Id, Id);
		const int aggression = reinterpret_cast<Query>(Item(vtable + 0x284))(subject, 33);
		const int disposition = reinterpret_cast<Query>(Item(vtable + 0x224))(subject, toward);
		using Engage = int(__cdecl*)(int, int, int, float, bool, bool, bool, int);
		return reinterpret_cast<Engage>(0x00546190)(disposition, 0, aggression, distance, fighting, creature, false, 100) <= 0;
	}

};
}  // namespace obng::plugin::allies
