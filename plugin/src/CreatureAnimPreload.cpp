#include "CreatureAnimPreload.h"

#include <windows.h>

#include <atomic>
#include <cstring>

#include "CreatureAnimPreloadLogic.h"
#include "Memory.h"

namespace obng::plugin {

namespace {

namespace cap = obng::plugin::creature_anim_preload;

// Read 2026-12-07 (Oblivion.exe.Backup, 0x0043DDB9): mov ecx,[0x00B33A1C]; push edi; call 0x0043D000. The ecx is the
// model loader, the six arguments are on the stack (the TESModel in edi first, then the priority, the parent task,
// the reference, abCreature = 1 and abForceAnimationLoad = 0 pushed last), the callee pops them (RET 0x18).
constexpr UInt32 kContext = 0x0043DDB9;
constexpr UInt8 kContextBytes[] = {0x8B, 0x0D, 0x1C, 0x3A, 0xB3, 0x00, 0x57, 0xE8, 0x3B, 0xF2, 0xFF, 0xFF};
constexpr UInt32 kModelPathSlot = 5;  // the TESModel's vtable: its path, __thiscall(model) -> char* (0x0043D000's first call, vtable +0x14)
constexpr UInt32 kIsDeadSlot = 0x198 / 4;  // the reference's vtable: __thiscall(ref, 0) -> al (0x0043D000's test, vtable +0x198)
constexpr UInt32 kGetAtSlot = 1;           // the model map's vtable +4: __thiscall(map, name, &out) -> al; the map is the loader's first field

using QueueFn = void(__thiscall*)(void* loader, void* model, UInt32 priority, void* parent, void* ref, UInt32 creature, UInt32 force);
using PathFn = const char*(__thiscall*)(void* model);
using IsDeadFn = UInt32(__thiscall*)(void* ref, UInt32 zero);
using GetAtFn = UInt8(__thiscall*)(void* map, const char* name, void** out);

cap::Mode g_mode = cap::Mode::kOff;
LogFn g_log = nullptr;
std::atomic<unsigned long long> g_calls{0}, g_kind[6] = {}, g_forced{0};

void** TableOf(void* object) {
	return *reinterpret_cast<void***>(object);
}

// What the game's own test would find for this call. Nothing here changes any state of the game.
cap::Kind KindOf(void* loader, void* model, void* ref, UInt32 creature, UInt32 force) {
	cap::Query q;
	q.creature = creature != 0;
	q.force = force != 0;
	if (!q.creature || q.force || model == nullptr) {
		return cap::Classify(q);
	}
	q.dead = ref != nullptr && (reinterpret_cast<IsDeadFn>(TableOf(ref)[kIsDeadSlot])(ref, 0) & 0xFF) != 0;
	if (q.dead) {
		return cap::Classify(q);
	}
	const char* path = reinterpret_cast<PathFn>(TableOf(model)[kModelPathSlot])(model);
	q.leafIsSkeleton = cap::LeafIsSkeleton(path);
	if (!q.leafIsSkeleton) {
		return cap::Classify(q);
	}
	void* map = *reinterpret_cast<void**>(loader);
	void* found = nullptr;
	q.cached = map != nullptr && reinterpret_cast<GetAtFn>(TableOf(map)[kGetAtSlot])(map, path, &found) != 0;
	return cap::Classify(q);
}

void __fastcall Replacement(void* loader, void*, void* model, UInt32 priority, void* parent, void* ref, UInt32 creature, UInt32 force) {
	const cap::Kind kind = KindOf(loader, model, ref, creature, force);
	const UInt32 pass = cap::ForceArgument(g_mode, kind, force != 0);
	g_calls.fetch_add(1, std::memory_order_relaxed);
	g_kind[static_cast<int>(kind)].fetch_add(1, std::memory_order_relaxed);
	if (kind == cap::Kind::kReturning && pass != 0) {
		g_forced.fetch_add(1, std::memory_order_relaxed);
	}
	reinterpret_cast<QueueFn>(cap::kQueueAnimations)(loader, model, priority, parent, ref, creature, pass);
}

}  // namespace

void InstallCreatureAnimPreload(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	const cap::Mode mode = cap::ModeFromIni(static_cast<int>(GetPrivateProfileIntA("Route", "CreatureAnimPreload", 0, iniPath)));
	if (mode == cap::Mode::kOff) {
		return;
	}
	if (!Verify(kContext, kContextBytes, sizeof(kContextBytes))) {
		char found[64];
		DescribeBytes(kContext, found, sizeof(found));
		log("Route: creature anim preload - the call at %08X is not the game's own (%s); not installed", cap::kCallSite, found);
		return;
	}
	UInt8 patch[cap::kCallSiteLength] = {0xE8};
	const UInt32 distance = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&Replacement)) - (cap::kCallSite + 5);
	std::memcpy(patch + 1, &distance, 4);
	g_log = log;
	g_mode = mode;
	if (!SafeWrite(cap::kCallSite, patch, sizeof(patch))) {
		g_mode = cap::Mode::kOff;
		log("Route: creature anim preload - the call at %08X could not be written; not installed", cap::kCallSite);
		return;
	}
	log(mode == cap::Mode::kForce
	        ? "Route: creature anim preload (force) - a creature whose skeleton is already loaded has its animation files queued with it (the call at 0x0043DDC0 in 0x0043DD80)"
	        : "Route: creature anim preload (observe) - the creature queues counted by kind; the game's own call");
}

void LogCreatureAnimPreloadSummary() {
	if (g_mode == cap::Mode::kOff || g_log == nullptr) {
		return;
	}
	cap::Counts c;
	c.calls = g_calls.load(std::memory_order_relaxed);
	c.notCreature = g_kind[static_cast<int>(cap::Kind::kNotCreature)].load(std::memory_order_relaxed);
	c.dead = g_kind[static_cast<int>(cap::Kind::kDead)].load(std::memory_order_relaxed);
	c.forcedByCaller = g_kind[static_cast<int>(cap::Kind::kForcedByCaller)].load(std::memory_order_relaxed);
	c.noSkeletonLeaf = g_kind[static_cast<int>(cap::Kind::kNoSkeletonLeaf)].load(std::memory_order_relaxed);
	c.firstSight = g_kind[static_cast<int>(cap::Kind::kFirstSight)].load(std::memory_order_relaxed);
	c.returning = g_kind[static_cast<int>(cap::Kind::kReturning)].load(std::memory_order_relaxed);
	c.forced = g_forced.load(std::memory_order_relaxed);
	char line[500];
	cap::FormatSummary(c, g_mode, line, sizeof(line));
	g_log("%s", line);
}

}  // namespace obng::plugin
