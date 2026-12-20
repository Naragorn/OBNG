#include "DetectionProbe.h"

#include <windows.h>
#include <atomic>
#include <cstring>

#include "Memory.h"
#include "StepHooks.h"
#include "engine/diagnostics/CombatEventTrial.h"

namespace obng::plugin {
namespace {
using Id = std::uint32_t;
static_assert(sizeof(Id) == sizeof(void*));
using Study = engine::events::Study<Id>;
Study study;
std::atomic<DWORD> mainId{};
LogFn logger;

// Slot 12ce4840 vs Actor.h, CombatController.h and SpectatorPackage.cpp.
// Only the target-event loop and the active check during an event query.
// See knowledge/actor-frame-map.md. Leave both original functions intact.
struct Classic {
	static Id Item(Id address) {
		Id word;
		std::memcpy(&word, reinterpret_cast<const void*>(address), sizeof(word));
		return word;
	}
	static Id Actor(Id m) { return Item(m); }
	static Id Next(Id n) { return Item(n + sizeof(Id)); }
	static int Team(Id m) { return static_cast<int>(Item(m + 8)); }
	static bool Matches(Id entrant, Id member) {
		using Disposition = int(__thiscall*)(Id, Id);
		using Controller = Id(__thiscall*)(Id);
		using IsTarget = bool(__thiscall*)(Id, Id);
		if (reinterpret_cast<Disposition>(Item(Item(entrant) + 0x224))(entrant, member) < 80) return false;
		const Id controller = reinterpret_cast<Controller>(Item(Item(member) + 0x330))(member);
		return !controller || !reinterpret_cast<IsTarget>(0x00613670)(controller, entrant);
	}
};

void __fastcall Join(Id self, void*, Id actor, Id side, Id team) {
	auto original = [&] {
		using Add = void(__thiscall*)(Id, Id, Id, Id);
		reinterpret_cast<Add>(0x0067CDB0)(self, actor, side, team);
	};
	if (GetCurrentThreadId() != mainId.load(std::memory_order_relaxed)) return original();
	Classic p;
	const bool special = !actor || actor == p.Item(0x00B333C4) ||
	                     reinterpret_cast<bool(__thiscall*)(Id)>(0x005E6C60)(actor);
	study.Join(p, p.Item(self), actor, static_cast<signed char>(team), special, [&] {
		original();
		const Id head = p.Item(self);
		return head ? p.Item(head) : 0u;
	});
}

bool __fastcall Active(Id self, void*) {
	const bool result = reinterpret_cast<bool(__thiscall*)(Id)>(0x0067CC60)(self);
	if (result && GetCurrentThreadId() == mainId.load(std::memory_order_relaxed)) {
		Classic p;
		study.Active(p, p.Item(self));
	}
	return result;
}

void Step() {
	mainId.store(GetCurrentThreadId(), std::memory_order_relaxed);
	auto& c = study.counts;
	if (!c.active && !c.skips && !c.insertions && !c.duplicates) return;
	LARGE_INTEGER qpc;
	QueryPerformanceCounter(&qpc);
	logger("EventTrial %llu %llu %llu %llu %llu %llu %llu %llu %llu %llu",
	       static_cast<unsigned long long>(qpc.QuadPart), c.duplicates, c.insertions, c.skips, c.forward, c.reverse,
	       c.active, c.nodes, c.shortWalk, c.wrong);
	c = {};
}

bool Redirect(Id site, Id target) {
	UInt8 bytes[5] = {0xE8};
	const Id displacement = target - (site + 5);
	std::memcpy(bytes + 1, &displacement, sizeof(displacement));
	return SafeWrite(site, bytes, sizeof(bytes));
}
}  // namespace

void InstallCombatEventTrial(const char* iniPath, LogFn log) {
	if (GetPrivateProfileIntA("Probe", "EventTrial", 0, iniPath) != 1) return;
	logger = log;
	constexpr UInt8 join[] = {0xE8, 0x7B, 0x0B, 0x03, 0};
	constexpr UInt8 active[] = {0xE8, 0x94, 0xFC, 0xFF, 0xFF};
	constexpr UInt8 addEntry[] = {0x51, 0x55, 0x8B, 0x6C, 0x24, 0x0C};
	constexpr UInt8 activeEntry[] = {0x83, 0xEC, 0x08, 0x8B, 0xC1};
	if (!Verify(0x0064C230, join, sizeof(join)) || !Verify(0x0067CFC7, active, sizeof(active)) ||
	    !Verify(0x0067CDB0, addEntry, sizeof(addEntry)) || !Verify(0x0067CC60, activeEntry, sizeof(activeEntry)) ||
	    !AddStepHook(Step, "event trial", log) || !Redirect(0x0064C230, reinterpret_cast<Id>(&Join)) ||
	    !Redirect(0x0067CFC7, reinterpret_cast<Id>(&Active))) {
		log("EventTrial incomplete, discard capture");
		return;
	}
	log("EventTrial installed");
}
}  // namespace obng::plugin
