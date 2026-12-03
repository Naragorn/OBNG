// [Route] FadeNodeExtraData: see FadeNodeExtraData.h and src/engine/scene/ExtraDataFindLogic.h.
#include "FadeNodeExtraData.h"

#include <windows.h>

#include <cstring>

#include "Memory.h"
#include "StepHooks.h"
#include "Types.h"
#include "engine/scene/ExtraDataFindLogic.h"

namespace obng::plugin {

namespace {

namespace ed = obng::engine::scene::extra_data_find;

// Read 2026-12-03 in the instructions (objdump of Oblivion.exe 1.2.0.416; the ranges in ExtraDataFindLogic.h):
constexpr UInt32 kGetExtraData = 0x006FF9C0;  // NiObjectNET::GetExtraData(key): thiscall, ret 4
constexpr UInt32 kSite = 0x004A0B65;          // its call in BSFadeNode::OnVisible 0x004A0920, after push 0x00A3FA90 ("MAL"); mov ecx,esi
constexpr UInt8 kSiteBytes[] = {0xE8, 0x56, 0xEE, 0x25, 0x00};
constexpr UInt32 kLockOwner = 0x00B3F678;     // the lock's owner thread id, 0 none (0x006FF9EB, 0x006FFA68)
constexpr UInt32 kObjectEntries = 0x10, kObjectCount = 0x14, kEntryName = 0x08;

using GetExtraDataFn = UInt32(__fastcall*)(void* object, void* edx, const char* key);

ed::Mode g_mode = ed::Mode::Off;
ed::Counts g_counts;      // totals; the cull walk's thread writes them
ed::Counts g_lastCounts;  // the summary's thread: the totals at its last line
UInt64 g_frames = 0, g_lastFrames = 0;
LogFn g_log = nullptr;
LONG g_mismatchLines = 0;

template <class T>
T At(UInt32 address) {
	return *reinterpret_cast<const volatile T*>(static_cast<std::uintptr_t>(address));
}

struct GamePort {
	UInt32 Count(UInt32 object) { return At<UInt16>(object + kObjectCount); }
	UInt32 Entry(UInt32 object, UInt32 index) { return At<UInt32>(At<UInt32>(object + kObjectEntries) + 4 * index); }
	const char* Name(UInt32 entry) { return reinterpret_cast<const char*>(static_cast<std::uintptr_t>(At<UInt32>(entry + kEntryName))); }
};

UInt32 __fastcall Lookup(void* object, void* /*edx*/, const char* key) {
	GamePort port;
	const UInt32 self = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(object));
	++g_counts.calls;
	if (g_mode == ed::Mode::On) {
		const UInt32 entry = ed::Find(port, self, key);
		g_counts.found += entry != 0 ? 1u : 0u;
		return entry;
	}
	g_counts.lockHeldBeside += ed::HeldBeside(At<UInt32>(kLockOwner), GetCurrentThreadId()) ? 1u : 0u;
	const UInt32 mine = ed::Find(port, self, key);
	const UInt32 entry = reinterpret_cast<GetExtraDataFn>(static_cast<std::uintptr_t>(kGetExtraData))(object, nullptr, key);
	g_counts.found += entry != 0 ? 1u : 0u;
	if (mine != entry) {
		++g_counts.mismatches;
		if (InterlockedIncrement(&g_mismatchLines) <= 10) {
			g_log("Route: fade node extra data (verify) - MISMATCH: object %08X, the route found %08X, the game %08X", self, mine, entry);
		}
	}
	return entry;
}

void BeforeStep() {
	++g_frames;
}

}  // namespace

void InstallFadeNodeExtraData(const char* iniPath, LogFn log) {
	const ed::Mode mode = ed::ModeOf(static_cast<int>(GetPrivateProfileIntA("Route", "FadeNodeExtraData", 0, iniPath)));
	if (mode == ed::Mode::Off || g_mode != ed::Mode::Off) {
		return;
	}
	g_log = log;
	if (!Verify(kSite, kSiteBytes, sizeof(kSiteBytes))) {
		char have[32];
		DescribeBytes(kSite, have, sizeof(have));
		log("Route: fade node extra data - the call at %08X reads %s, not the game's own bytes; the lookup stays as it is", kSite, have);
		return;
	}
	UInt8 patch[5] = {0xE8, 0, 0, 0, 0};
	const UInt32 rel = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&Lookup)) - (kSite + 5);
	std::memcpy(patch + 1, &rel, 4);
	g_mode = mode;  // before the patch: the route reads it
	if (!SafeWrite(kSite, patch, sizeof(patch))) {
		g_mode = ed::Mode::Off;
		log("Route: fade node extra data - the call at %08X could not be patched", kSite);
		return;
	}
	AddStepHook(&BeforeStep, "the fade node extra data's frame count", log);
	if (mode == ed::Mode::Verify) {
		log("Route: fade node extra data (verify) - the game's own lookup of \"MAL\" runs; the search without the lock is compared with it");
	} else {
		log("Route: fade node extra data (on) - a fade node's \"MAL\" is looked up without the extra data's global lock");
	}
}

void LogFadeNodeExtraDataSummary() {
	if (g_mode == ed::Mode::Off || g_log == nullptr) {
		return;
	}
	char line[300];
	const ed::Counts now = g_counts;  // read beside the walk's thread: a frame apart at worst
	const UInt64 frames = g_frames;
	ed::FormatSummary(ed::Window(now, g_lastCounts), g_mode, frames - g_lastFrames, line, sizeof(line));
	g_lastCounts = now;
	g_lastFrames = frames;
	g_log("%s", line);
}

}  // namespace obng::plugin
