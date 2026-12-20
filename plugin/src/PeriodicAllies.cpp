#include "DetectionProbe.h"

#include <windows.h>
#include <atomic>
#include <cstring>

#include "ClassicTeamPort.h"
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

using allies::Node;

struct Classic : allies::TeamPort {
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
