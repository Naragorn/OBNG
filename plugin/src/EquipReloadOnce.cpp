#include "EquipReloadOnce.h"

#include <windows.h>

#include <atomic>
#include <cstdint>

#include "engine/animation/EquipReloadOnceLogic.h"

namespace obng::plugin {

namespace {

namespace ro = obng::engine::animation::equip_reload_once;

// Read 2026-12-15 in Oblivion.exe 1.2.416 (objdump) and tes4decomp (Actor.cpp:5466, Animation.cpp:732,
// NiDefaultAVObjectPalette.cpp:498):
// Actor::AddWornItem, __thiscall(actor, object, count, extra, bool force) -> bool, RET 0x10 (the one return at
// 0x005F383F); the entry push -1; push 0x009C28D6. Its own call of Actor::ReloadTargets at 0x005F34AB.
constexpr UInt32 kAddWornItem = 0x005F3140;
constexpr UInt8 kAddWornItemBytes[] = {0x6A, 0xFF, 0x68, 0xD6, 0x28, 0x9C, 0x00};
// Animation::ReloadTargets, __thiscall(animation, bool store), RET 4 (0x00473390); the entry push ebp; push esi;
// mov esi, ecx; xor ebp, ebp.
constexpr UInt32 kReload = 0x00473200;
constexpr UInt8 kReloadBytes[] = {0x55, 0x56, 0x8B, 0xF1, 0x33, 0xED};
// What the reload reads (its instructions): the controller manager at animation +0x98, the manager's palette at
// +0x7C, its sequence array at +0x40 with the count (a word) at +0x46; the palette's scene at +0x1C (0x00716693).
// The palette's fill 0x007165B0: an object's name at +0x08, the object as a node through vtable slot +0x08, a node's
// children at +0xB0 with their count (a word) at +0xB6.
constexpr UInt32 kAnimationSize = 0xDC;  // through pAnimIdleFreeWhenInactive[2] at +0xD4 (tes4decomp Animation.h)
constexpr UInt32 kAnimationManager = 0x98;
constexpr UInt32 kManagerPalette = 0x7C;
constexpr UInt32 kManagerSequences = 0x40;
constexpr UInt32 kManagerSequenceCount = 0x46;
constexpr UInt32 kPaletteScene = 0x1C;
constexpr UInt32 kObjectName = 0x08;
constexpr UInt32 kSlotAsNode = 0x08;
constexpr UInt32 kNodeChildren = 0xB0;
constexpr UInt32 kNodeChildCount = 0xB6;
constexpr unsigned kDepthAtMost = 64, kObjectsAtMost = 8192;

using AddWornItemFn = bool(__thiscall*)(void* actor, void* object, SInt32 count, void* extra, UInt32 force);
using ReloadFn = void(__thiscall*)(void* animation, UInt32 store);
using AsNodeFn = UInt32(__thiscall*)(void* object);

LogFn g_log = nullptr;
bool g_on = false;
ro::Mode g_mode = ro::Mode::Off;
void* g_addWornItem = nullptr;
void* g_reload = nullptr;
thread_local ro::Scope t_scope;
std::atomic<unsigned long long> g_equips{0}, g_reloads{0}, g_leftOut{0}, g_checked{0}, g_changed{0}, g_unreadable{0};

template <typename T>
T At(UInt32 address) {
	return *reinterpret_cast<const T*>(static_cast<std::uintptr_t>(address));
}

// The palette's fill, walked the same way: every object with its name, then a node's children in their order.
bool Walk(UInt32 object, unsigned depth, ro::Print& print) {
	if (object == 0) {
		return true;
	}
	if (depth > kDepthAtMost || print.objects >= kObjectsAtMost) {
		return false;
	}
	ro::MixObject(print, object, reinterpret_cast<const char*>(static_cast<std::uintptr_t>(At<UInt32>(object + kObjectName))));
	const UInt32 vtable = At<UInt32>(object);
	const UInt32 node = reinterpret_cast<AsNodeFn>(static_cast<std::uintptr_t>(At<UInt32>(vtable + kSlotAsNode)))(
	    reinterpret_cast<void*>(static_cast<std::uintptr_t>(object)));
	if (node == 0) {
		return true;
	}
	const UInt32 count = At<UInt16>(node + kNodeChildCount);
	const UInt32 children = At<UInt32>(node + kNodeChildren);
	for (UInt32 i = 0; i < count; ++i) {
		if (!Walk(At<UInt32>(children + i * 4), depth + 1, print)) {
			return false;
		}
	}
	return true;
}

// The print of what a reload of this animation works on; false when it could not be taken (then the reload runs).
bool PrintOf(UInt32 animation, ro::Print& print) {
	__try {
		const UInt32 manager = At<UInt32>(animation + kAnimationManager);
		if (manager == 0) {
			return false;  // the reload returns at once
		}
		ro::MixBytes(print, reinterpret_cast<const UInt8*>(static_cast<std::uintptr_t>(animation)), kAnimationSize);
		const UInt32 count = At<UInt16>(manager + kManagerSequenceCount);
		const UInt32 sequences = At<UInt32>(manager + kManagerSequences);
		for (UInt32 i = 0; i < count; ++i) {
			ro::MixSequence(print, At<UInt32>(sequences + i * 4));
		}
		const UInt32 palette = At<UInt32>(manager + kManagerPalette);
		ro::MixWord(print, palette);
		return palette == 0 || Walk(At<UInt32>(palette + kPaletteScene), 0, print);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

bool __fastcall AddWornItem(void* actor, void* /*edx*/, void* object, SInt32 count, void* extra, UInt32 force) {
	ro::Scope& scope = t_scope;
	ro::Begin(scope);
	g_equips.fetch_add(1, std::memory_order_relaxed);
	const bool result = reinterpret_cast<AddWornItemFn>(g_addWornItem)(actor, object, count, extra, force);
	ro::End(scope);
	return result;
}

void __fastcall Reload(void* animation, void* /*edx*/, UInt32 store) {
	ro::Scope& scope = t_scope;
	const auto original = reinterpret_cast<ReloadFn>(g_reload);
	if (scope.depth == 0) {
		original(animation, store);
		return;
	}
	const UInt32 handle = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(animation));
	const bool storing = (store & 0xFF) != 0;
	ro::Print before;
	const bool readable = !storing && PrintOf(handle, before);
	const bool redundant = ro::StepOf(scope, handle, storing, readable, before) == ro::Step::LeaveOut;
	if (redundant && g_mode == ro::Mode::Route) {
		g_leftOut.fetch_add(1, std::memory_order_relaxed);
		return;
	}
	original(animation, store);
	g_reloads.fetch_add(1, std::memory_order_relaxed);
	ro::Print after;
	const bool readableAfter = !storing && PrintOf(handle, after);
	if (!storing && !(readable && readableAfter)) {
		g_unreadable.fetch_add(1, std::memory_order_relaxed);
	}
	if (redundant) {  // check mode: a reload the route would have left out must leave the print as it was
		g_checked.fetch_add(1, std::memory_order_relaxed);
		if (!readableAfter || !ro::Same(before, after)) {
			g_changed.fetch_add(1, std::memory_order_relaxed);
		}
	}
	ro::Ran(scope, handle, storing, readableAfter, after);
}

}  // namespace

void InstallEquipReloadOnce(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	g_mode = ro::ModeOf(static_cast<int>(GetPrivateProfileIntA("Route", "EquipReloadOnce", ro::Shipped(), iniPath)));
	if (g_mode == ro::Mode::Off) {
		log("Route: equip reload once - off in OBNG.ini; a switch away from a bow binds the actor's animation sequences twice, as the game does it");
		return;
	}
	g_log = log;
	if (!InstallEntryDetour("Animation::ReloadTargets 0x00473200 (equip reload once)", kReload, kReloadBytes, sizeof(kReloadBytes),
	                        reinterpret_cast<const void*>(&Reload), &g_reload, log, DetourRole::Route)) {
		g_mode = ro::Mode::Off;
		return;
	}
	// The reload's detour alone changes nothing (no scope is ever open), so a refused second detour leaves the game's way.
	if (!InstallEntryDetour("Actor::AddWornItem 0x005F3140 (equip reload once)", kAddWornItem, kAddWornItemBytes, sizeof(kAddWornItemBytes),
	                        reinterpret_cast<const void*>(&AddWornItem), &g_addWornItem, log, DetourRole::Route)) {
		g_mode = ro::Mode::Off;
		return;
	}
	g_on = true;
	log("Route: equip reload once (%s) - inside one AddWornItem a second reload of an animation's targets is %s",
	    g_mode == ro::Mode::Check ? "check" : "route",
	    g_mode == ro::Mode::Check ? "run as the game runs it, and checked to change nothing" : "left out when nothing it works on moved since the first");
}

void LogEquipReloadOnceSummary() {
	if (!g_on) {
		return;
	}
	g_log("Route: equip reload once (%s) - since the start %llu AddWornItem calls, inside them %llu reloads run and %llu left out; checked %llu, of "
	      "them %llu changed something; %llu reloads whose print could not be taken",
	      g_mode == ro::Mode::Check ? "check" : "route", g_equips.load(std::memory_order_relaxed), g_reloads.load(std::memory_order_relaxed),
	      g_leftOut.load(std::memory_order_relaxed), g_checked.load(std::memory_order_relaxed), g_changed.load(std::memory_order_relaxed),
	      g_unreadable.load(std::memory_order_relaxed));
}

}  // namespace obng::plugin
