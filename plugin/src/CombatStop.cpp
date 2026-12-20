#include "DetectionProbe.h"

#include <windows.h>
#include <atomic>

#include "ClassicTeamPort.h"
#include "Memory.h"
#include "StepHooks.h"
#include "engine/world/CombatStop.h"

namespace obng::plugin {
namespace {
using allies::Id;
using engine::allies::Mode;
using engine::allies::Tick;
using Query = Id(__thiscall*)(Id, Id, Id);
constexpr Id getSite = 0x005F63BD, removeSite = 0x005F63FC, endSite = 0x005F641D;
engine::stop::Route<Id> route;
std::atomic<DWORD> mainId{};
LogFn logger;
Tick frequency;
unsigned serial{};

// Slot 12ce4840 vs Actor.cpp:3117,1348, CombatController.cpp:1711,
// CombatController.h:918,926 and PlayerCharacter.h:1587.
struct Port : allies::TeamPort {
	static bool Supported(Id actor) {
		const Id getter = Item(Item(actor) + 0x330);
		return getter == 0x005E6190 || (actor == Player() && getter == 0x006F7070);
	}
	static Id Controller(Id actor) {
		return reinterpret_cast<Id(__thiscall*)(Id)>(Item(Item(actor) + 0x330))(actor);
	}
	static Id Allies(Id controller) { return controller + 0x15C; }
	static void Remove(Id controller, Id owner) {
		reinterpret_cast<void(__thiscall*)(Id, Id)>(0x00615010)(controller, owner);
	}
	static Tick Now() {
		LARGE_INTEGER qpc;
		QueryPerformanceCounter(&qpc);
		return qpc.QuadPart;
	}
};

bool Main() { return GetCurrentThreadId() == mainId.load(std::memory_order_relaxed); }

Id __fastcall Collect(Id events, void*, Id owner, Id level) {
	auto original = [&] { return reinterpret_cast<Query>(0x0067C880)(events, owner, level); };
	if (!Main() || level != 4 || !events) return original();
	Port p;
	const Id result = route.Begin(p, p.Item(events), owner, original);
	if (route.mode == Mode::Compact) route.End(p);
	return result;
}

void __fastcall Observe(Id controller, void*, Id owner) {
	if (!Main()) return Port::Remove(controller, owner);
	Port p;
	route.Observe(p, controller, owner);
}

// Diagnostics only. The original lookup entry can also host CombatLookup.
Id __fastcall Finish(Id events, void*, Id kind, Id actor) {
	if (Main()) {
		Port p;
		route.End(p);
	}
	return reinterpret_cast<Query>(0x0067CF50)(events, kind, actor);
}

void Step() {
	mainId.store(GetCurrentThreadId(), std::memory_order_relaxed);
	if (route.mode == Mode::Compact) return;
	const auto t = Port::Now();
	route.Report(serial++, t / frequency * 1000000ULL + t % frequency * 1000000ULL / frequency, frequency, logger);
}

template<unsigned N>
bool Same(Id address, const UInt8 (&bytes)[N]) { return Verify(address, bytes, N); }

bool Supported() {
	return Same(0x005F63B5, {0x6A,4,0x56,0xB9,0xB0,0xBD,0xB3,0,0xE8,0xBE,0x64,8,0,
	                         0x8B,0xF8,0x85,0xFF,0x8B,0xEF,0x74,0x4B}) &&
	       Same(removeSite, {0xE8,0x0F,0xEC,1,0,0x85,0xFF,0x75,0xCB}) &&
	       Same(endSite, {0xE8,0x2E,0x6B,8,0}) &&
	       Same(0x0067C880, {0x83,0xEC,0x14,0x8B,0x44,0x24,0x1C}) &&
	       Same(0x005E6190, {0x8B,0x41,0x58,0x85,0xC0,0x74,0x0D}) &&
	       Same(0x006F7070, {0x33,0xC0,0xC3}) &&
	       Same(0x00615010, {0x8B,0x44,0x24,4,0x57,0x8B,0xF9,0x3B,0x47,0x3C,0x74,0x2D,
	                         0x56,0x8D,0xB7,0x5C,1,0,0,0x50,0x8B,0xCE,0xE8,0xF5,0x75,4,0}) &&
	       Same(0x00615043, {0x89,0x8F,0x78,1,0,0,0x5F,0xC2,4,0}) &&
	       Same(0x0065C620, {0x57,0x8B,0x7C,0x24,8,0x85,0xFF});
}

bool Call(Id site, Id target) {
	UInt8 bytes[5] = {0xE8};
	const Id rel = target - (site + sizeof(bytes));
	std::memcpy(bytes + 1, &rel, sizeof(rel));
	return SafeWrite(site, bytes, sizeof(bytes));
}
}  // namespace

void InstallCombatStop(const char* ini, LogFn log) {
	route.mode = engine::allies::Setting(GetPrivateProfileIntA("Route", "CombatStop", 0, ini));
	if (route.mode == Mode::Original) return;
	LARGE_INTEGER hz;
	if (GetPrivateProfileIntA("Probe", "CombatAllies", 0, ini) ||
	    !Supported() || !QueryPerformanceFrequency(&hz) || hz.QuadPart <= 0) {
		log("CombatStop refused (census, timer or conflicting patch)");
		return;
	}
	frequency = hz.QuadPart;
	logger = log;
	if (!AddStepHook(Step, "combat stop", log) ||
	    (route.mode != Mode::Compact && !Call(endSite, reinterpret_cast<Id>(&Finish))) ||
	    (route.mode == Mode::Check && !Call(removeSite, reinterpret_cast<Id>(&Observe))) ||
	    !Call(getSite, reinterpret_cast<Id>(&Collect))) {
		log("CombatStop unavailable");
		return;
	}
	log("CombatStop installed mode=%u", unsigned(route.mode));
}
}  // namespace obng::plugin
