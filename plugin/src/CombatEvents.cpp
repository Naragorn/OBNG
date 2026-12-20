#include "DetectionProbe.h"

#include <windows.h>
#include <atomic>

#include "CombatEventPort.h"
#include "Memory.h"
#include "StepHooks.h"
#include "engine/diagnostics/CombatJoinTiming.h"
#include "engine/diagnostics/CombatJoinSources.h"
#include "engine/world/CombatEvents.h"

namespace obng::plugin {
namespace {
namespace ev = engine::events;
using combat::Classic;
using combat::Id;
using ev::Mode;
constexpr Id joinSite = 0x0064C230;
constexpr Id add = 0x0067CDB0;
constexpr Id countLoop = 0x0067CD83;
constexpr Id countCmp = 0x0067CD94;
std::atomic<DWORD> mainId{};
ev::TeamSearch<Id> search;
ev::JoinTiming timing;
ev::JoinSources sources;
ev::GuardTrial guards;
bool traceSources{};
unsigned sourceSerial{};
bool busy{};
Mode joinMode{}, countMode{};
LogFn logger;
struct Stats {
	unsigned duplicate{}, inserted{}, fallback{}, wrong{};
};
Stats stats;
std::atomic<unsigned> positive{}, negative{}, mismatch{};

void __fastcall Join(Id self, void*, Id actor, Id side, Id team) {
	auto original = [&](Id arg) {
		using Add = void(__thiscall*)(Id, Id, Id, Id);
		reinterpret_cast<Add>(add)(self, actor, side, arg);
	};
	if (GetCurrentThreadId() != mainId.load(std::memory_order_relaxed) || busy) return original(team);
	busy = true;
	Classic p;
	const Id head = p.Item(self);
	auto choice = search.Plan(p, head, actor, static_cast<signed char>(team), !p.Eligible(actor));
	const Id arg = ev::TeamArgument(choice, team);
	if (joinMode == Mode::Live) {
		original(arg);
	} else if (arg == team) {
		++stats.fallback;
		original(team);
	} else {
		const Id before = p.Item(head);
		original(team);
		const Id list = p.Item(self);
		const Id after = list ? p.Item(list) : 0;
		if (choice.action == ev::Action::Duplicate) {
			++stats.duplicate;
			stats.wrong += before != after;
		} else {
			++stats.inserted;
			stats.wrong += !after || before == after || p.Actor(after) != actor ||
			               p.Team(after) != static_cast<signed char>(arg);
		}
	}
	busy = false;
}

ev::JoinTiming::Tick Now() {
	LARGE_INTEGER qpc;
	QueryPerformanceCounter(&qpc);
	return static_cast<ev::JoinTiming::Tick>(qpc.QuadPart);
}

struct JoinPort : Classic {
	bool playerBlocked{};
	bool guardTrial{};
	bool Supported(Id member) {
		if (Classic::Supported(member)) return true;
		playerBlocked = member == Item(0x00B333C4);
		// PlayerCharacter.h and the slot's player vtable at 0x00A73A0C.
		return guardTrial && playerBlocked && Item(Item(member) + 0x330) == 0x006F7070;
	}
};

// Only in the isolated probe. Time the original add, excluding Plan and
// classification, to compare against the timed function at 0x0067CDB0.
template<ev::JoinSource Site>
void __fastcall ObserveAdd(Id self, void*, Id actor, Id side, Id team) {
	auto original = [&](Id arg) {
		using Add = void(__thiscall*)(Id, Id, Id, Id);
		reinterpret_cast<Add>(add)(self, actor, side, arg);
	};
	if (GetCurrentThreadId() != mainId.load(std::memory_order_relaxed) || busy) return original(team);
	busy = true;
	JoinPort p;
	auto reason = Site;
	if constexpr (Site == ev::JoinSource::Explicit) {
		const bool eligible = p.Eligible(actor);
		const auto plan = search.Plan(p, p.Item(self), actor, static_cast<signed char>(team), !eligible);
		team = ev::TeamArgument(plan, team);
		reason = ev::ClassifyJoin(static_cast<signed char>(team) != -1, actor == p.Item(0x00B333C4),
		                          !actor || p.Item(p.Item(actor) + 0x224) != 0x005EA800, eligible, p.playerBlocked);
	}
	const Id ref = actor ? p.Item(actor + 0x0C) : 0;
	reason = guards.Arm(reason);
	const auto start = Now();
	if (reason == ev::JoinSource::GuardTrial) {
		p.guardTrial = true;
		const auto plan = search.Plan<true>(p, p.Item(self), actor, static_cast<signed char>(team), false);
		if (plan.action == ev::Action::Duplicate) team = ev::TeamArgument(plan, team);
		else reason = ev::JoinSource::GuardOriginal;
	}
	original(team);
	sources.Add(reason, Now() - start, ref);
	busy = false;
}

void SourcesStep() {
	sources.Report([](const char* reason, const ev::JoinSources::Row& r) {
		logger("EventAdd %u %s %u %llu %llu %08X", sourceSerial, reason, r.calls, r.total, r.longest, r.actor);
	});
	++sourceSerial;
	sources = {};
}

void __fastcall TimedJoin(Id self, void*, Id actor, Id side, Id team) {
	using Add = void(__thiscall*)(Id, Id, Id, Id);
	auto original = [&] { reinterpret_cast<Add>(add)(self, actor, side, team); };
	if (GetCurrentThreadId() != mainId.load(std::memory_order_relaxed) || busy) return original();
	const auto start = Now();
	if (timing.Fast()) Join(self, nullptr, actor, side, team);
	else original();
	timing.Add(Now() - start);
}

bool __fastcall Enough(Id head) {
	Classic p;
	return ev::AtLeastTwo(p, head);
}

bool __fastcall CompareCount(Id original, Id event) {
	const bool result = original > 1;
	(result ? positive : negative).fetch_add(1, std::memory_order_relaxed);
	if (Enough(Classic::Item(event)) != result) mismatch.fetch_add(1, std::memory_order_relaxed);
	return result;
}

// Both sites follow all cleanup and register pops. Two local words remain,
// with the event at ESP+4. The original 0x0067CD9B epilogue returns AL.
__declspec(naked) void ShortCount() {
	__asm {
		mov ecx, eax
		call Enough
		add esp, 8
		ret
	}
}

__declspec(naked) void ShadowCount() {
	__asm {
		mov edx, [esp + 4]
		call CompareCount
		add esp, 8
		ret
	}
}

void Step() {
	mainId.store(GetCurrentThreadId(), std::memory_order_relaxed);
	if (traceSources) SourcesStep();
	if (timing.order) {
		const auto end = Now();
		if (timing.start) {
			logger("JoinTimes %u %u %llu %llu %u %u %llu", timing.order, timing.serial, timing.start,
			       end, unsigned(timing.Fast()), timing.calls, timing.ticks);
		}
		timing.Start(end);
	}
	if (joinMode != Mode::Compare && countMode != Mode::Compare) return;
	const unsigned yes = positive.exchange(0), no = negative.exchange(0), bad = mismatch.exchange(0);
	if (yes || no || bad || stats.duplicate || stats.inserted || stats.fallback) {
		logger("CombatCompare dup=%u insert=%u fallback=%u wrong=%u yes=%u no=%u mismatch=%u",
		       stats.duplicate, stats.inserted, stats.fallback, stats.wrong, yes, no, bad);
		stats = {};
	}
}

bool Patch(Id site, Id target, UInt8 opcode) {
	UInt8 code[5] = {opcode};
	const Id rel = target - (site + sizeof(code));
	std::memcpy(code + 1, &rel, sizeof(rel));
	return SafeWrite(site, code, sizeof(code));
}

template <unsigned N>
bool Same(Id address, const UInt8 (&bytes)[N]) {
	return Verify(address, bytes, N);
}

bool CanJoin() {
	// Slot 12ce4840 vs MiddleHighProcess.cpp:2252, SpectatorPackage.cpp:660–710,
	// Actor.cpp:1079/1348/7771 and CombatController.cpp:1375. See actor-frame-map.md.
	return Same(joinSite, {0xE8,0x7B,0x0B,0x03,0}) &&
	       Same(add, {0x51,0x55,0x8B,0x6C,0x24,0x0C}) &&
	       Same(0x0067CE28, {0x8A,0x44,0x24,0x1C,0x3C,0xFF,0x89,0x2B,0xC7,0x43,8,0,0,0,0,0x74,0x0B,
	                          0x0F,0xBE,0xC0,0x89,0x43,8,0xE9,0x88,0,0,0}) &&
	       Same(0x0067CED6, {0xE8,0xD5,0xE7,0xFF,0xFF,0x85,0xC0,0x75,0x0F}) &&
	       Same(0x0067B6B0, {0x8B,0x11,0x56,0x57,0x33,0xC0}) &&
	       Same(0x005EA800, {0x83,0xEC,0x14,0x53,0x56,0x8B,0x74,0x24,0x20}) &&
	       Same(0x005E6190, {0x8B,0x41,0x58,0x85,0xC0,0x74,0x0D}) &&
	       Same(0x005E6C60, {0x56,0x8B,0xF1,0xE8,0x18,0x13,0xEF,0xFF}) &&
	       Same(0x00613670, {0x8B,0x49,0x40,0x32,0xC0});
}

bool TraceSites() {
	// Two target-add branches in the slot disassembly. Independently,
	// MiddleHighProcess.cpp:2253-2262 and the fallbacks in 0x64bbc0.c.
	return Same(0x0064C1B5, {0xE8,0xF6,0x0B,0x03,0}) && Same(0x0064C1FF, {0xE8,0xAC,0x0B,0x03,0}) &&
	       Patch(0x0064C1B5, reinterpret_cast<Id>(&ObserveAdd<ev::JoinSource::OtherTarget>), 0xE8) &&
	       Patch(0x0064C1FF, reinterpret_cast<Id>(&ObserveAdd<ev::JoinSource::NullEvent>), 0xE8);
}

bool CanCount() {
	// IsActorListEmpty inlined in IsEventStillActive. Independent source:
	// SpectatorPackage.cpp:92 and 169–205, BSSimpleList.inl:132.
	return Same(0x0067CC60, {0x83,0xEC,8,0x8B,0xC1,0x89,0x44,0x24,4,0x8B,0,0x85,0xC0}) &&
	       Same(0x0067CD73, {0x5F,0x5E,0x5D,0x5B,0x75,0x20,0x8B,0x44,0x24,4,0x8B,0,0x85,0xC0,0x74,0x16,
	                          0x33,0xC9,0x83,0x38,0,0x74,3,0x83,0xC1,1,0x8B,0x40,4,0x85,0xC0,0x75,0xF1,
	                          0x83,0xF9,1,0x77,0x0C,0x32,0xC0,0x83,0xC4,8,0xC3,0x8A,0xC1,0x83,0xC4,8,
	                          0xC3,0xB0,1,0x83,0xC4,8,0xC3});
}
}  // namespace

void InstallCombatEvents(const char* ini, LogFn log) {
	joinMode = ev::ModeFor(GetPrivateProfileIntA("Route", "CombatJoin", 0, ini));
	countMode = ev::ModeFor(GetPrivateProfileIntA("Route", "CombatActive", 0, ini));
	if (joinMode == Mode::Original && countMode == Mode::Original) return;
	logger = log;
	if (GetPrivateProfileIntA("Probe", "EventTrial", 0, ini) ||
	    GetPrivateProfileIntA("Probe", "CombatAllies", 0, ini) ||
	    (joinMode != Mode::Original && !CanJoin()) || (countMode != Mode::Original && !CanCount())) {
		log("CombatEvents refused (probe or incompatible code)");
		return;
	}
	if ((joinMode != Mode::Original || countMode == Mode::Compare) && !AddStepHook(Step, "combat events", log)) {
		log("CombatEvents refused (step hook)");
		return;
	}
	const unsigned order = GetPrivateProfileIntA("Probe", "CombatJoinTiming", 0, ini);
	if (joinMode == Mode::Live && (order == 1 || order == 2)) timing.order = order;
	auto join = timing.order ? &TimedJoin : &Join;
	if (joinMode == Mode::Live && !timing.order && GetPrivateProfileIntA("Probe", "CombatJoinSources", 0, ini) == 1) {
		traceSources = TraceSites();
		guards.enabled = traceSources && GetPrivateProfileIntA("Probe", "CombatGuardTrial", 0, ini) == 1 &&
		                 Same(0x006F7070, {0x33,0xC0,0xC3});
		if (guards.enabled) log("CombatGuardTrial ABBA");
		if (traceSources) join = &ObserveAdd<ev::JoinSource::Explicit>;
		log("CombatJoinSources targets=%u", unsigned(traceSources));
	}
	if (joinMode != Mode::Original && !Patch(joinSite, reinterpret_cast<Id>(join), 0xE8)) joinMode = Mode::Original;
	if (countMode == Mode::Live && !Patch(countLoop, reinterpret_cast<Id>(&ShortCount), 0xE9)) countMode = Mode::Original;
	if (countMode == Mode::Compare && !Patch(countCmp, reinterpret_cast<Id>(&ShadowCount), 0xE9)) countMode = Mode::Original;
	log("CombatEvents installed join=%u active=%u", unsigned(joinMode), unsigned(countMode));
}
}  // namespace obng::plugin
