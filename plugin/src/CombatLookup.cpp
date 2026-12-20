#include "DetectionProbe.h"

#include <windows.h>
#include "CombatEventPort.h"
#include "Memory.h"
#include "StepHooks.h"
#include "engine/world/CombatFallback.h"

namespace obng::plugin {
namespace {
namespace lk = engine::lookup;
using combat::Id;
using Tick = unsigned long long;
thread_local lk::Route<Id> route;
thread_local lk::Fallbacks failures;
using Why = lk::Reason;
unsigned setting;
LogFn logger;
void* query;
Tick frequency;

// Slot 12ce4840 vs Actor.cpp:1172,1324, IsFleeing, MiddleHighProcess.cpp:562,
// Character.cpp:332, Actor.h:1470. See combat-events.md for the two vtable checks.
struct Classic : combat::Classic {
	static Id Actor(Id node) {
		const Id m = Item(node);
		return m ? Item(m) : 0;
	}
	static unsigned Type(Id package) { return package ? Item(package + 0x20) & 255 : 0; }
	static unsigned Form(Id actor) { return Item(actor + 0x0C); }
	static Why CombatState(Id actor) {
		const Id table = Item(actor);
		const Id horse = Item(table + 0x380);
		if (Item(table + 0x334) != 0x005E6110 || (horse != 0x0060E350 && horse != 0x006F7070)) return Why::CombatMethod;
		const Id process = Item(actor + 0x58);
		const auto type = process ? Type(Item(process + 8)) : 0;
		return type == 12 || type == 13 ? Why::Clear : Why::NotFighting;
	}
	static Why MemberState(Id actor) {
		if (actor != Item(0x00B333C4)) {
			if (Item(Item(actor) + 0x198) != 0x005E33B0) return Why::LifeMethod;
			if (Item(actor + 8) & 0x820) return Why::Flagged;
			const Id life = Item(actor + 0xB0);
			if (life == 1 || life == 2 || life == 6) return Why::Dead;
		}
		const Id process = Item(actor + 0x58);
		if (!process) return Why::Clear;
		if (Item(Item(process) + 0x184) != 0x0064B040) return Why::PackageMethod;
		const Id once = Item(process + 0xC0);
		return Type(once ? once : Item(process + 8)) == 16 ? Why::Flee : Why::Clear;
	}
	static bool Fighting(Id actor) { return CombatState(actor) == Why::Clear; }
	static bool Stable(Id actor) { return MemberState(actor) == Why::Clear; }
	// Only after MemberState identified a running flee package. At 0x0067CCC5
	// a zero flag skips the pursuit and distance calls (FleePackage.h:95).
	static bool FlightPending(Id actor) {
		if (actor == Item(0x00B333C4)) return false;
		const Id process = Item(actor + 0x58);
		if (!process || Item(Item(process) + 0x184) != 0x0064B040) return false;
		const Id once = Item(process + 0xC0);
		const Id package = once ? once : Item(process + 8);
		return Type(package) == 16 && !*reinterpret_cast<const UInt8*>(package + 0x50);
	}
};

Tick Now() {
	LARGE_INTEGER q;
	QueryPerformanceCounter(&q);
	return q.QuadPart;
}

Id __fastcall Query(Id self, void*, Id kind, Id actor) {
	const bool timed = route.Timed() && kind == 12;
	const Tick start = timed ? Now() : 0;
	route.Begin(kind == 12 ? actor : 0);
	const Id list = reinterpret_cast<Id(__thiscall*)(Id, Id, Id)>(query)(self, kind, actor);
	route.End();
	if (timed) route.frame.ticks += Now() - start;
	return list;
}

lk::Decision __fastcall Visit(Id event, Id actor) {
	Classic p;
	auto original = [&] { return reinterpret_cast<bool(__thiscall*)(Id)>(0x0067CC60)(event); };
	auto match = [&] {
		for (Id n = p.Item(event); n && p.Item(n); n = p.Next(n))
			if (p.Actor(n) == actor) return true;
		return false;
	};
	if (route.mode >= 6 && route.Fast())
		return lk::Diagnose<Classic, true>(route, failures, p.Item(event), p.Item(event + 12) == 12, original, match);
	if (route.mode >= 5)
		return lk::Diagnose<Classic>(route, failures, p.Item(event), p.Item(event + 12) == 12, original, match);
	return route.Visit(p, p.Item(event), p.Item(event + 12) == 12, original, match);
}

// The jump at 0x0067CFC7 replaces one call. ECX = current event. The
// nonvolatile registers, ESP, AddHead, removal and loop stay with the game.
static_assert(unsigned(lk::Decision::Inactive) == 0 && unsigned(lk::Decision::Active) == 1 &&
              unsigned(lk::Decision::Hit) == 2 && unsigned(lk::Decision::Miss) == 3);
__declspec(naked) void Dispatch() {
	__asm {
		mov edx, [esp + 0x1C]
		call Visit
		mov edx, 0x0067CFCC
		cmp eax, 2
		jb resume
		mov edx, 0x0067D01C
		je resume
		mov edx, 0x0067D026
	resume:
		jmp edx
	}
}

void Step() {
	route.mode = setting;  // All other threads keep the original path.
	if (setting < 2) return;
	const auto& f = route.frame;
	logger("EventLookup %u %u %llu %u %u %u %u %u %u %llu", setting, route.serial, Now() * 1000000 / frequency,
	       unsigned(route.Fast()), f.queries, f.events, f.hits, f.misses, f.wrong, f.ticks * 1000000000 / frequency);
	if (setting >= 5) {
		if (failures.later || failures.pending)
			logger("EventExtended %u %u %u", route.serial, failures.later, failures.pending);
		failures.Report([](const char* reason, const lk::Fallbacks::Row& r) {
			logger("EventReject %u %s %u %u %08X %u", route.serial, reason, r.count, r.first, r.form, r.same);
		});
		failures = {};
	}
	++route.serial;
	route.frame = {};
}

template<unsigned N>
bool Same(Id address, const UInt8 (&bytes)[N]) {
	return Verify(address, bytes, N);
}

bool Supported() {
	return Same(0x0067CFC7, {0xE8,0x94,0xFC,0xFF,0xFF,0x84,0xC0,0x75,0x26}) &&
	       Same(0x0067CFF6, {0x8B,0x44,0x24,0x18,0x3B,0x46,0x0C,0x75,0x27}) &&
	       Same(0x0067D01C, {0x8B,0x4C,0x24,0x10,0x56,0xE8,0x8A,0x9C,0xDC,0xFF,0x85,0xFF,0x75,0x86}) &&
	       Same(0x0067CC60, {0x83,0xEC,8,0x8B,0xC1}) &&
	       Same(0x005E33B0, {0x80,0x7C,0x24,4,0,0x8B,0x81,0xB0,0,0,0}) &&
	       Same(0x005E6110, {0x56,0x8B,0xF1,0x83,0x7E,0x58,0}) &&
	       Same(0x005E6CD0, {0x56,0x8B,0xF1,0x83,0x7E,0x58,0}) &&
	       Same(0x0064B040, {0x8B,0x81,0xC0,0,0,0,0x85,0xC0,0x75,3,0x8B,0x41,8,0xC3}) &&
	       Same(0x0060E350, {0x8B,0x81,0xD4,0,0,0,0xC3}) && Same(0x006F7070, {0x33,0xC0,0xC3});
}
}  // namespace

void InstallCombatLookup(const char* ini, LogFn log) {
	setting = GetPrivateProfileIntA("Route", "CombatLookup", 0, ini);
	if (!setting || setting > 8) return;
	LARGE_INTEGER freq;
	if (GetPrivateProfileIntA("Probe", "EventTrial", 0, ini) ||
	    GetPrivateProfileIntA("Probe", "CombatAllies", 0, ini) ||
	    !Supported() || (setting >= 6 && !Same(0x0067CCC5, {0x38,0x58,0x50,0x74,0x23})) ||
	    !QueryPerformanceFrequency(&freq) || freq.QuadPart <= 0) {
		log("CombatLookup refused (probe, timer or incompatible code)");
		return;
	}
	logger = log;
	frequency = freq.QuadPart;
	constexpr UInt8 entry[]{0x51,0x80,0x3D,0xB8,0x33,0xB3,0,0};
	constexpr Id site = 0x0067CFC7;
	UInt8 code[5]{0xE9};
	const Id rel = reinterpret_cast<Id>(&Dispatch) - (site + 5);
	std::memcpy(code + 1, &rel, sizeof(rel));
	if (!InstallEntryDetour("Combat lookup", 0x0067CF50, entry, sizeof(entry), reinterpret_cast<const void*>(&Query), &query, log) ||
	    !SafeWrite(site, code, sizeof(code)) || !AddStepHook(Step, "combat lookup", log)) {
		log("CombatLookup unavailable");
		return;
	}
	log("CombatLookup installed mode=%u", setting);
}
}  // namespace obng::plugin
