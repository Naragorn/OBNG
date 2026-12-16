#include "ShadowListByDistance.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

#include "Memory.h"
#include "engine/render/ShadowListByDistanceLogic.h"

namespace obng::plugin {

namespace {

namespace sl = obng::engine::render::shadow_list_by_distance;

// Read 2026-12-15 in Oblivion.exe 1.2.416 (objdump) and tes4decomp (ProcessLists.cpp:3847, 3969, 1580):
// mov ecx,0xB3BD00; call 0x00674820 - the one caller; __thiscall(manager, actor, float distance), RET 8.
constexpr UInt32 kSite = 0x0067812C;
constexpr UInt8 kSiteBytes[] = {0xE8, 0xEF, 0xC6, 0xFF, 0xFF};
constexpr UInt32 kInsert = 0x00674820;
constexpr UInt32 kListOffset = 0x60;      // add ecx,0x60 at 0x00674828; a node: the actor at +0, the next at +4
constexpr UInt32 kAddHead = 0x00446CB0;   // __thiscall(node, item), RET 4: the item into the node, the node's own behind it
constexpr UInt32 kCompare = 0x00673B70;   // __cdecl(a, b): -1 when a is nearer to the player - the sort's comparison
// The shadow step's count: mov esi,[0xB06F04], or [0xB06EFC] when [[0xB333A0]+0x34] is 0 (0x004074CB-0x004074DB).
constexpr UInt32 kTes = 0x00B333A0, kInteriorCell = 0x34;
constexpr UInt32 kShadowsInside = 0x00B06F04, kShadowsOutside = 0x00B06EFC;

using InsertFn = void(__thiscall*)(void* manager, UInt32 actor, float distance);
using AddHeadFn = void(__thiscall*)(void* node, UInt32 item);
using CompareFn = int(__cdecl*)(UInt32 a, UInt32 b);

LogFn g_log = nullptr;
sl::Mode g_mode = sl::Mode::Off;
// The actors' update runs on the main thread; plain counts.
unsigned long long g_calls = 0, g_added = 0, g_shadows = 0;

UInt32& At(UInt32 address) {
	return *reinterpret_cast<UInt32*>(static_cast<std::uintptr_t>(address));
}

struct Memory {
	UInt32 Actor(UInt32 node) const { return At(node); }
	UInt32 Next(UInt32 node) const { return At(node + 4); }
};

void Put(const sl::Place& place, UInt32 actor) {
	const auto addHead = reinterpret_cast<AddHeadFn>(static_cast<std::uintptr_t>(kAddHead));
	addHead(reinterpret_cast<void*>(static_cast<std::uintptr_t>(place.node)), actor);
	const UInt32 next = At(place.node + 4);
	if (place.after && next != 0) {  // behind the last one: the two change places
		const UInt32 last = At(next);
		At(next) = actor;
		At(place.node) = last;
	}
}

void __fastcall Insert(void* manager, void* /*edx*/, UInt32 actor, float distance) {
	++g_calls;
	if (actor == 0) {
		return;
	}
	const UInt32 head = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(manager)) + kListOffset;
	const sl::Place place = sl::PlaceFor(Memory{}, head, actor, [](UInt32 a, UInt32 b) {
		return reinterpret_cast<CompareFn>(static_cast<std::uintptr_t>(kCompare))(a, b) < 0;
	});
	if (place.listed) {
		return;
	}
	++g_added;
	const UInt32 tes = At(kTes);
	const bool inside = tes != 0 && At(tes + kInteriorCell) != 0;
	g_shadows += sl::TakesAShadow(place, At(inside ? kShadowsInside : kShadowsOutside)) ? 1 : 0;
	if (g_mode == sl::Mode::Route) {
		Put(place, actor);
	} else {
		reinterpret_cast<InsertFn>(static_cast<std::uintptr_t>(kInsert))(manager, actor, distance);
	}
}

}  // namespace

void InstallShadowListByDistance(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	const sl::Mode mode = sl::ModeOf(static_cast<int>(GetPrivateProfileIntA("Route", "ShadowListByDistance", sl::Shipped(), iniPath)));
	if (mode == sl::Mode::Off) {
		log("Route: shadow list by distance - off in OBNG.ini; an actor new on the shadows' list is put first, as the game does it");
		return;
	}
	if (!Verify(kSite, kSiteBytes, sizeof(kSiteBytes))) {
		log("Route: shadow list by distance - the call at %08X is not the game's own; left as it is", kSite);
		return;
	}
	g_log = log;
	g_mode = mode;
	UInt8 patch[sizeof(kSiteBytes)] = {0xE8};
	const UInt32 rel = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&Insert)) - (kSite + 5);
	std::memcpy(patch + 1, &rel, 4);
	if (!SafeWrite(kSite, patch, sizeof(patch))) {
		g_mode = sl::Mode::Off;
		log("Route: shadow list by distance - the call at %08X could not be written; left as it is", kSite);
		return;
	}
	log("Route: shadow list by distance (%s) at %08X - an actor new on the shadows' list is put %s", mode == sl::Mode::Route ? "route" : "count",
	    kSite, mode == sl::Mode::Route ? "at its place by distance" : "first, as the game does it, and counted");
}

void LogShadowListByDistanceSummary() {
	if (g_mode == sl::Mode::Off) {
		return;
	}
	g_log("Route: shadow list by distance (%s) - since the start %llu calls, %llu actors put on the list; the first place would have taken %llu of "
	      "them a shadow from a nearer one",
	      g_mode == sl::Mode::Route ? "route" : "count", g_calls, g_added, g_shadows);
}

}  // namespace obng::plugin
