#include "DetectionProbe.h"

#include <windows.h>
#include <intrin.h>
#include <atomic>
#include <cstring>

#include "CombatActorPort.h"
#include "CombatTrace.h"
#include "Memory.h"
#include "StepHooks.h"
#include "engine/diagnostics/AllyCensus.h"
#include "engine/diagnostics/CombatOrigins.h"

namespace obng::plugin {
namespace {
namespace a = obng::engine::allies;
using Id = a::Id;
static_assert(sizeof(void*) == sizeof(Id));

// Slot 12ce4840, objdump and tes4decomp SpectatorPackage.cpp:660,864,
// SpectatorPackage.h:19,79,128 and CombatController.cpp:1692,6106. See actor-frame-map.md.
void *team, *ally, *join, *query;
namespace origins = engine::origins;
origins::Stats combatSeeds, detectSeeds;
bool tracePairs{};
LogFn logger;
std::atomic<DWORD> mainId{0};
std::atomic<unsigned> skipped{0};
a::Census census;
a::Memberships membership;
struct Joins {
	unsigned fromCombat{}, fromDetection{}, fanout{}, changed{}, fallback{}, other{};
};
struct Interval {
	unsigned steps{}, passes{}, checks{}, accepted{}, repeats{}, repeatAccepted{}, lost{}, others{};
	Joins joins;
	a::Counts peak;
	a::Snapshot events;
	unsigned long long peakEnd{};
};
Interval stats;

Id Word(Id address) {
	Id value;
	std::memcpy(&value, reinterpret_cast<const void*>(address), sizeof(value));
	return value;
}

Id Head(Id object) {
	Id list = Word(object);
	return list ? Word(list) : 0;
}

bool Main() {
	if (mainId.load(std::memory_order_relaxed) == GetCurrentThreadId()) return true;
	skipped.fetch_add(1, std::memory_order_relaxed);
	return false;
}

// Target query at 0x0064C14A, global list at 0x00B3BDB0 (MiddleHighProcess.cpp:2243,
// SpectatorPackage.cpp:755). Limit the extra list walk to creation of a new pair.
struct Events {
	static Id Item(Id n) { return Word(n); }
	static Id Next(Id n) { return Word(n + 4); }
	static Id Members(Id e) { return Word(e); }
	static Id Actor(Id m) { return Word(m); }
	static bool Combat(Id e) { return Word(e + 12) == 12; }
};

Id __fastcall Query(Id self, void*, Id kind, Id actor) {
	const Id ret = reinterpret_cast<Id>(_ReturnAddress());
	const Id list = reinterpret_cast<Id(__thiscall*)(Id, Id, Id)>(query)(self, kind, actor);
	if (ret == 0x0064C14F && kind == 12 && Main()) {
		Events p;
		combatSeeds.Target(p, list, actor == Word(0x00B333C4));
	}
	return list;
}

void Seed(origins::Stats& stats, Id event, Id first, Id second) {
	Events p;
	if (!first || Head(event) == first) { ++stats.lost; return; }
	const auto prior = stats.oldFirst;
	const Id entrant = Word(first);
	stats.Seed(p, Word(0x00B3BDB0), event, entrant, second, Word(0x00B333C4));
	if (tracePairs) {
		const auto a = ReadClassicActor(entrant, Word);
		const auto b = ReadClassicActor(second, Word);
		logger("CombatSeed %s %08X %08X %08X %08X %u", &stats == &combatSeeds ? "combat" : "detect",
		       a.ref, a.base, b.ref, b.base, stats.oldFirst - prior);
		TraceCombatSeed(entrant, second);
	}
}

// One snapshot per active step, immediately before the first periodic collection.
void Snapshot(Id self) {
	membership.Begin();
	auto& s = membership.summary;
	for (Id list = Word(self); list && Word(list); list = Word(list + 4)) {
		const Id event = Word(list);
		membership.Event(Word(event + 12));
		if (s.events > 4096) {
			++s.lost;
			return;
		}
		for (Id node = Word(event); node && Word(node); node = Word(node + 4)) {
			if (s.members >= 262144) {
				++s.lost;
				return;
			}
			membership.Member(Word(Word(node)));
		}
	}
}

Id __fastcall Team(Id self, void*, Id actor, Id type) {
	const bool periodic = reinterpret_cast<Id>(_ReturnAddress()) == 0x00624328 && Main();
	if (periodic && !census.step.passes) Snapshot(self);
	const auto result = reinterpret_cast<Id(__thiscall*)(Id, Id, Id)>(team)(self, actor, type);
	if (periodic) census.Start();
	return result;
}

bool __fastcall Ally(Id self, void*, Id actor) {
	const auto pc = reinterpret_cast<Id>(_ReturnAddress());
	const bool result = reinterpret_cast<bool(__thiscall*)(Id, Id)>(ally)(self, actor);
	if (Main()) {
		if (pc == 0x00624343) census.Check(actor, result);
		else ++stats.others;
	}
	return result;
}

void __fastcall Join(Id self, void*, Id actor, Id side, Id teamNumber) {
	const auto pc = reinterpret_cast<Id>(_ReturnAddress());
	const bool observe = Main();
	const Id before = observe ? Head(self) : 0;
	reinterpret_cast<void(__thiscall*)(Id, Id, Id, Id)>(join)(self, actor, side, teamNumber);
	if (!observe) return;
	auto& j = stats.joins;
	switch (pc) {
		case 0x0064C294: ++j.fromCombat; break;
		case 0x00641484: ++j.fromDetection; break;
		case 0x0064C235:
			++j.fanout;
			j.changed += Head(self) != before;
			break;
		case 0x0064C1BA:
		case 0x0064C204: ++j.fallback; break;
		case 0x0064C2A4: Seed(combatSeeds, self, before, actor); break;
		case 0x00641494: Seed(detectSeeds, self, before, actor); break;
		default: ++j.other;
	}
}

void Report(unsigned long long start, unsigned long long end) {
	const auto& p = stats.peak;
	const auto& s = stats.events;
	const auto& j = stats.joins;
	logger("AllyCensus %llu %llu steps=%u passes=%u checks=%u accepted=%u repeats=%u repeatAccepted=%u "
	       "peakEnd=%llu peak=%u collections=%u added=%u duplicate=%u longest=%u events=%u combat=%u "
	       "members=%u actors=%u within=%u maxEvents=%u newCombat=%u newDetect=%u fanout=%u changed=%u "
	       "fallback=%u other=%u lost=%u skipped=%u",
	       start, end, stats.steps, stats.passes, stats.checks, stats.accepted, stats.repeats, stats.repeatAccepted,
	       stats.peakEnd, p.checks, p.passes, p.accepted, p.repeated, p.maxList, s.events, s.combat, s.members,
	       s.distinct, s.within, s.maxEvents, j.fromCombat, j.fromDetection, j.fanout, j.changed, j.fallback,
	       j.other + stats.others, stats.lost, skipped.exchange(0));
}

void Step() {
	LARGE_INTEGER qpc;
	QueryPerformanceCounter(&qpc);
	const auto now = static_cast<unsigned long long>(qpc.QuadPart);
	origins::Report(logger, "combat", now, combatSeeds);
	origins::Report(logger, "detect", now, detectSeeds);
	combatSeeds = {};
	detectSeeds = {};
	static unsigned long long start = 0;
	static LARGE_INTEGER freq{};
	if (!start) {
		QueryPerformanceFrequency(&freq);
		mainId.store(GetCurrentThreadId(), std::memory_order_relaxed);
		start = now;
		return;
	}
	const auto& c = census.step;
	++stats.steps;
	stats.checks += c.checks;
	stats.accepted += c.accepted;
	stats.repeats += c.repeated;
	stats.repeatAccepted += c.repeatAccepted;
	stats.passes += c.passes;
	stats.lost += c.lost + (c.passes ? membership.summary.lost : 0);
	if (c.checks > stats.peak.checks) {
		stats.peak = c;
		stats.events = membership.summary;
		stats.peakEnd = now;
	}
	census.Next();
	if (now - start >= static_cast<unsigned long long>(freq.QuadPart)) {
		Report(start, now);
		start = now;
		stats = {};
	}
}
}  // namespace

void InstallAllyProbe(const char* iniPath, LogFn log) {
	if (GetPrivateProfileIntA("Probe", "CombatAllies", 0, iniPath) != 1) return;
	tracePairs = GetPrivateProfileIntA("Probe", "CombatActors", 0, iniPath) == 1;
	logger = log;
	constexpr UInt8 a[] = {0x83, 0xEC, 0x14, 0x8B, 0x44, 0x24, 0x1C};
	constexpr UInt8 b[] = {0x56, 0x57, 0x8B, 0x7C, 0x24, 0x0C};
	constexpr UInt8 c[] = {0x51, 0x55, 0x8B, 0x6C, 0x24, 0x0C};
	constexpr UInt8 d[] = {0x51, 0x80, 0x3D, 0xB8, 0x33, 0xB3, 0x00, 0x00};
	if (!Verify(0x0067CF50, d, sizeof(d)) ||
	    !Verify(0x0067C880, a, sizeof(a)) || !Verify(0x00614F80, b, sizeof(b)) || !Verify(0x0067CDB0, c, sizeof(c)) ||
	    !InstallEntryDetour("Combat event query", 0x0067CF50, d, sizeof(d), reinterpret_cast<const void*>(&Query), &query, log) ||
	    !InstallEntryDetour("GetActorsOnTeam", 0x0067C880, a, sizeof(a), reinterpret_cast<const void*>(&Team), &team, log) ||
	    !InstallEntryDetour("CheckAddAlly", 0x00614F80, b, sizeof(b), reinterpret_cast<const void*>(&Ally), &ally, log) ||
	    !InstallEntryDetour("AddActorToEvent", 0x0067CDB0, c, sizeof(c), reinterpret_cast<const void*>(&Join), &join, log) ||
	    !AddStepHook(Step, "ally census", log)) {
		log("AllyCensus unavailable");
		return;
	}
	if (tracePairs) InstallCombatTrace(iniPath, log);
}
}  // namespace obng::plugin
