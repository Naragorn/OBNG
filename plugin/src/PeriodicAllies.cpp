#include "DetectionProbe.h"

#include <windows.h>
#include <atomic>
#include <cstring>

#include "Memory.h"
#include "StepHooks.h"
#include "engine/world/PeriodicRoute.h"

namespace obng::plugin {
namespace {
namespace pa = obng::engine::allies;
using Id = std::uint32_t;
using Team = Id(__thiscall*)(Id, Id, Id);
constexpr Id site = 0x00624323, original = 0x0067C880;
pa::Route<Id> route;
std::atomic<DWORD> mainId{0};
LogFn logger;
pa::Tick frequency;

// Slot 12ce4840 disassembly 0x0067C880..0x0067CB4B. Independent layouts in
// SpectatorPackage.h, MobileObject.h, Actor.h and BaseProcess.h. See actor-frame-map.md.
struct Node { Id item, next; };
struct Member { Id actor; UInt8 side; UInt8 padding[3]; int team; };
static_assert(sizeof(Node) == 8 && offsetof(Node, next) == 4 && sizeof(Id) == sizeof(void*));
static_assert(sizeof(Member) == 12 && offsetof(Member, side) == 4 && offsetof(Member, team) == 8);

struct Classic {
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

	// The caller destroys the ordinary temporary list. Allocate only surviving nodes.
	// FormHeap_Allocate / Free verified with xOBSE GameAPI.cpp:111–112 and the slot EXE.
	static bool Prepend(Id& result, Id m) {
		const Id address = reinterpret_cast<Id(__cdecl*)(Id)>(0x00401F00)(sizeof(Node));
		if (!address) return false;
		const Node node{m, result};
		std::memcpy(reinterpret_cast<void*>(address), &node, sizeof(node));
		result = address;
		return true;
	}
	static void Free(Id result) {
		while (result) {
			const Id next = Next(result);
			reinterpret_cast<void(__cdecl*)(Id)>(0x00401F20)(result);
			result = next;
		}
	}
	static pa::Tick Now() {
		LARGE_INTEGER qpc;
		QueryPerformanceCounter(&qpc);
		return static_cast<pa::Tick>(qpc.QuadPart) * 1000000ULL / frequency;
	}
};

Id __fastcall Collect(Id self, void*, Id owner, Id level) {
	auto fallback = [&] { return reinterpret_cast<Team>(original)(self, owner, level); };
	if (level || !self || GetCurrentThreadId() != mainId.load(std::memory_order_relaxed)) return fallback();
	Classic port;
	return route.Get(port, port.Item(self), owner, fallback);
}

void Step() {
	mainId.store(GetCurrentThreadId(), std::memory_order_relaxed);
	if (route.mode != pa::Mode::Compact) {
		route.Step(Classic::Now(), [](const char* text) { logger("%s", text); });
	}
}
}  // namespace

void InstallPeriodicAllies(const char* iniPath, LogFn log) {
	route.mode = pa::Setting(GetPrivateProfileIntA("Route", "PeriodicAllies", 0, iniPath));
	if (route.mode == pa::Mode::Original) return;
	LARGE_INTEGER freq;
	constexpr UInt8 call[] = {0xE8, 0x58, 0x85, 0x05, 0};
	constexpr UInt8 get[] = {0x83, 0xEC, 0x14, 0x8B, 0x44, 0x24, 0x1C};
	constexpr UInt8 use[] = {0xE8, 0x3D, 0x0C, 0xFF, 0xFF, 0x84, 0xC0, 0x74, 0x2E};
	constexpr UInt8 add[] = {0x56, 0x57, 0x8B, 0x7C, 0x24, 0x0C};
	if (GetPrivateProfileIntA("Probe", "CombatAllies", 0, iniPath) || !QueryPerformanceFrequency(&freq) ||
	    freq.QuadPart <= 0 || !Verify(site, call, sizeof(call)) || !Verify(original, get, sizeof(get)) ||
	    !Verify(0x0062433E, use, sizeof(use)) || !Verify(0x00614F80, add, sizeof(add))) {
		log("PeriodicAllies refused (probe, timer or conflicting patch)");
		return;
	}
	logger = log;
	frequency = freq.QuadPart;
	UInt8 patch[5] = {0xE8};
	const Id rel = reinterpret_cast<Id>(&Collect) - (site + 5);
	std::memcpy(patch + 1, &rel, sizeof(rel));
	if (!AddStepHook(Step, "periodic allies", log) || !SafeWrite(site, patch, sizeof(patch))) {
		log("PeriodicAllies unavailable");
		return;
	}
	log("PeriodicAllies mode=%u at %08X", static_cast<unsigned>(route.mode), site);
}
}  // namespace obng::plugin
