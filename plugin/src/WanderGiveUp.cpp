#include "WanderGiveUp.h"

#include <intrin.h>
#include <windows.h>

#include "Memory.h"
#include "StepHooks.h"
#include "Types.h"
#include "WanderGiveUpLogic.h"

namespace obng::plugin {

namespace {

namespace wg = obng::plugin::wander_give_up;

// Read 2026-11-30 with dumpbin. HighProcess's vtable is 0x00A71814 (its RTTI locator 0x00AC39B4 names
// .?AVHighProcess@@; the constructors 0x00628EE0 / 0x00634A30 write it - tes4decomp HighProcess.cpp; OBVR's
// GameAddresses.h has the same table from the RTTI). Its slot +0x3DC at 0x00A71BF0 holds SetupPathFinding 0x0064CD60
// (MiddleHighProcess's own, `ret 18h` at 0x0064CDA8 and 0x0064CFAB: this in ECX, the actor, the point's three floats,
// the cell and the worldspace on the stack). MiddleHighProcess's table 0x00A72684 has the same function at 0x00A72A60;
// it is left alone - the wander is the high process's.
constexpr UInt32 kSlot = 0x00A71BF0;
constexpr UInt32 kOriginal = 0x0064CD60;
// The furniture branch of the wander 0x006384B0: `mov ecx,esi; call edx; test al,al; je 006397A8`.
constexpr UInt32 kCallSite = 0x006388CE;
constexpr UInt8 kCallBytes[] = {0x8B, 0xCE, 0xFF, 0xD2, 0x84, 0xC0, 0x0F, 0x84, 0xCE, 0x0E, 0x00, 0x00};
constexpr UInt32 kReturn = 0x006388D2;

// The process's fields (MiddleHighProcess, tes4decomp MiddleHighProcess.h; each read in the bytes): the sit state
// +0x11D (0x0064B090), the chosen furniture +0x120 and its marker index +0x124 (0x00654D00's last writes), the chosen
// marker +0x128: its position (3 floats, `lea ebx,[esi+128h]` at 0x00638866), its heading +0x134 (a word, 0x006FAEE0
// writes [ecx+0Ch]) and its number +0x136 (0x00638904).
constexpr UInt32 kSitState = 0x11D;
constexpr UInt32 kFurniture = 0x120;
constexpr UInt32 kFurnitureIndex = 0x124;
constexpr UInt32 kMarkerPosition = 0x128;
constexpr UInt32 kMarkerHeading = 0x134;
constexpr UInt32 kMarkerNumber = 0x136;
constexpr UInt32 kZeroPoint = 0x00B3F9A8;  // NiPoint3::ZERO, the three dwords 0x0063890B..0x0063891F copy
constexpr UInt32 kFormId = 0x0C;
constexpr UInt32 kRefBase = 0x1C;

using SetupFn = bool(__fastcall*)(void* process, void* edx, void* actor, float x, float y, float z, void* cell, void* world);

wg::State g_state;
wg::SiteCounts g_sites;
wg::SiteCounts g_lastSites;
wg::PointCounts g_points;
wg::PointCounts g_lastPoints;
constexpr UInt32 kRefPosition = 0x2C;  // TESObjectREFR posX/Y/Z: xOBSE GameObjects.h and OBVR GameAddresses.h kReferenceNodeOffset
wg::Counts g_last;
LogFn g_log = nullptr;
bool g_installed = false;
volatile LONG g_frames = 0;
LONG g_lastFrames = 0;

UInt32 Dword(UInt32 address) { return *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(address)); }
UInt8 Byte(UInt32 address) { return *reinterpret_cast<const UInt8*>(static_cast<std::uintptr_t>(address)); }

void BeforeStep() { InterlockedIncrement(&g_frames); }

// What the game's own reset of a choice (0x006388F1..0x00638935, when the actor cannot sit) leaves behind, for an
// actor whose sit state is already 0: the marker's heading 0 (SetHeading(0.0f) stores the word 0), its number 0, its
// position NiPoint3::ZERO, then SetSitSleepState(actor, 0, null, 0x7F) - of which only the furniture and its index
// change here. The rest of that call (0x00654D00) is left out on purpose: the physics count moves only when the state
// goes to or from sitting / sleeping, two bones are shown that a standing actor shows, and SetLooking clamps the
// actor's pitch it already has (derived from tes4decomp's SetSitSleepState and MobileObject::SetLooking 0x0065A650).
void DropChoice(UInt32 process) {
	auto* position = reinterpret_cast<UInt32*>(static_cast<std::uintptr_t>(process + kMarkerPosition));
	position[0] = Dword(kZeroPoint);
	position[1] = Dword(kZeroPoint + 4);
	position[2] = Dword(kZeroPoint + 8);
	*reinterpret_cast<UInt16*>(static_cast<std::uintptr_t>(process + kMarkerHeading)) = 0;
	*reinterpret_cast<UInt8*>(static_cast<std::uintptr_t>(process + kMarkerNumber)) = 0;
	*reinterpret_cast<UInt32*>(static_cast<std::uintptr_t>(process + kFurniture)) = 0;
	*reinterpret_cast<UInt8*>(static_cast<std::uintptr_t>(process + kFurnitureIndex)) = 0x7F;
}

void LogActor(const wg::Outcome& outcome, UInt32 actor, UInt32 furniture) {
	const UInt32 base = actor != 0 ? Dword(actor + kRefBase) : 0;
	char line[300];
	wg::FormatActor(outcome.verdict, actor != 0 ? Dword(actor + kFormId) : 0, base != 0 ? Dword(base + kFormId) : 0, Dword(furniture + kFormId),
	                outcome.ms, outcome.count, line, sizeof(line));
	g_log("%s", line);
}

bool __fastcall Setup(void* process, void* /*edx*/, void* actor, float x, float y, float z, void* cell, void* world) {
	const auto from = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(_ReturnAddress()));
	const bool atBranch = from == kReturn;
	const bool ok = reinterpret_cast<SetupFn>(static_cast<std::uintptr_t>(kOriginal))(process, nullptr, actor, x, y, z, cell, world);
	const std::size_t site = wg::SiteOf(from);
	if (site < wg::kSiteCount) {
		++g_sites.calls[site];
		g_sites.falses[site] += ok ? 0 : 1;
		if (site == 4 && ok && actor != nullptr) {
			const auto a = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(actor));
			const float* at = reinterpret_cast<const float*>(static_cast<std::uintptr_t>(a + kRefPosition));
			const UInt32 base = Dword(a + kRefBase);
			wg::NotePoint(g_points, at[0] - x, at[1] - y, at[2] - z, Dword(a + kFormId), base != 0 ? Dword(base + kFormId) : 0);
		}
	}
	if (!atBranch) {
		return ok;
	}
	const auto p = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(process));
	const UInt32 furniture = Dword(p + kFurniture);
	const bool clearable = furniture != 0 && Byte(p + kSitState) == 0;
	const wg::Outcome outcome = g_state.Returned(p, furniture, ok, clearable, GetTickCount());  // ~16 ms steps: plenty for 3 s
	if (outcome.verdict == wg::Verdict::kNone) {
		return ok;
	}
	LogActor(outcome, static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(actor)), furniture);
	if (outcome.verdict == wg::Verdict::kGiveUp) {
		DropChoice(p);
	}
	return ok;  // false: the wander returns as before; the next frame finds no choice and wanders anew
}

}  // namespace

void InstallWanderGiveUp(const char* iniPath, LogFn log) {
	const wg::Rule rule = iniPath != nullptr ? wg::RuleFromIni(static_cast<int>(GetPrivateProfileIntA("Route", "WanderGiveUp", 0, iniPath))) : wg::Rule::kOff;
	if (g_installed || rule == wg::Rule::kOff) {
		return;
	}
	const UInt32 expected = kOriginal;
	if (!Verify(kSlot, reinterpret_cast<const UInt8*>(&expected), sizeof(expected)) || !Verify(kCallSite, kCallBytes, sizeof(kCallBytes))) {
		char slot[32];
		char site[32];
		DescribeBytes(kSlot, slot, sizeof(slot));
		DescribeBytes(kCallSite, site, sizeof(site));
		log("Route wander give-up: the slot at %08X reads %s and the call at %08X %s, not the game's own; the wander stays as it is", kSlot, slot,
		    kCallSite, site);
		return;
	}
	g_state.Set(rule);
	g_log = log;
	const auto hook = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&Setup));
	if (!SafeWrite(kSlot, &hook, sizeof(hook))) {
		log("Route wander give-up: the slot at %08X could not be written; the wander stays as it is", kSlot);
		return;
	}
	g_installed = true;
	AddStepHook(&BeforeStep, "the wander give-up's frame count", log);
	log("Route wander give-up: on (%s, the limit %.1f s) - HighProcess's path setup, slot %08X, acting at the furniture branch %08X", wg::RuleName(rule),
	    static_cast<double>(wg::kLimitMs) / 1000.0, kSlot, kReturn);
}

void LogWanderGiveUpSummary() {
	if (!g_installed || g_log == nullptr) {
		return;
	}
	const wg::Counts now = g_state.Total();  // read while the game's thread counts: a window may be a call apart
	const LONG frames = g_frames;
	const DWORD ms = GetTickCount();
	char line[400];
	wg::FormatSummary(wg::Window(now, g_last), g_state.Now(), static_cast<std::uint32_t>(frames - g_lastFrames), g_state.StuckNow(ms),
	                  g_state.LongestNowMs(ms), line, sizeof(line));
	char sites[400];
	wg::FormatSites(g_sites, g_lastSites, static_cast<std::uint32_t>(frames - g_lastFrames), sites, sizeof(sites));
	g_lastSites = g_sites;
	char points[300];
	wg::FormatPoint(g_points, g_lastPoints, points, sizeof(points));
	g_lastPoints = g_points;
	g_last = now;
	g_lastFrames = frames;
	g_state.NextWindow();
	g_log("%s", line);
	g_log("%s", sites);
	g_log("%s", points);
}

}  // namespace obng::plugin
