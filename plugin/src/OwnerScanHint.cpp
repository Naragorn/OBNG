#include "OwnerScanHint.h"

#include <windows.h>

#include <cstdint>
#include <cstring>
#include <mutex>

#include "Memory.h"
#include "OwnerScanHintLogic.h"

namespace obng::plugin {

namespace {

namespace osh = obng::plugin::owner_scan_hint;
namespace sm = obng::plugin::startup_mode;

// TESTopic::GetOwnerTopic(info) 0x0052F690: cdecl, one argument, ends with a plain ret (read in the bytes of the
// original exe 2026-12-07; tes4decomp TESTopic.cpp "FUNCTION PC1.2.1 0x0052F690"). The one caller that is routed:
// TESTopicInfo::ClearData 0x00530DB0 (tes4decomp TESTopicInfo.cpp:515), its call at 0x00530DEC, followed by
// add esp,4; test eax,eax (read: E8 9F E8 FF FF 83 C4 04 85 C0).
constexpr UInt32 kGetOwnerTopic = 0x0052F690;
constexpr UInt32 kClearDataSite = 0x00530DEC;
// The game's per-topic test, TESTopic::GetInfoByID 0x0052F5D0: thiscall (topic; id, reverse), ret 8 (read: ret 8 at
// 0x0052F644; tes4decomp TESTopic.cpp "FUNCTION PC1.2.1 0x0052F5D0"). GetOwnerTopic calls it with the info's form id
// ([info + 0xC], read: mov eax,[ebx+0Ch] at 0x0052F6A8) and 0.
constexpr UInt32 kGetInfoByID = 0x0052F5D0;
constexpr UInt32 kInfoFormId = 0x0C;
// The data handler instance at [0x00B33A98]; its bLoadingFiles byte at +0xCD7 (tes4decomp TESDataHandler.h "CD7";
// read: mov byte [esi+0xCD7],1 at 0x0044F72C and ,0 at 0x0044F785, both inside Load 0x0044F3D0).
constexpr UInt32 kDataHandlerPointer = 0x00B33A98;
constexpr UInt32 kLoadingFilesOffset = 0xCD7;

using WalkFn = UInt32(__cdecl*)(UInt32 info);
using HoldsFn = UInt32(__fastcall*)(UInt32 topic, void* edx, UInt32 formId, UInt32 reverse);

sm::Mode g_mode = sm::Mode::Off;
LogFn g_log = nullptr;
double g_ticksPerMs = 0.0;
std::mutex g_lock;
osh::State g_state;

bool LoadingFiles() {
	const UInt32 handler = *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(kDataHandlerPointer));
	return handler != 0 && *reinterpret_cast<const UInt8*>(static_cast<std::uintptr_t>(handler + kLoadingFilesOffset)) != 0;
}

UInt32 FormIdOf(UInt32 info) {
	return *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(info + kInfoFormId));
}

UInt32 __cdecl Replacement(UInt32 info) {
	const bool loading = LoadingFiles();
	LARGE_INTEGER from;
	LARGE_INTEGER to;
	QueryPerformanceCounter(&from);
	const auto walk = [](UInt32 i) { return reinterpret_cast<WalkFn>(static_cast<std::uintptr_t>(kGetOwnerTopic))(i); };
	const auto holds = [](UInt32 topic, UInt32 i) {
		return reinterpret_cast<HoldsFn>(static_cast<std::uintptr_t>(kGetInfoByID))(topic, nullptr, FormIdOf(i), 0) == i;
	};
	std::lock_guard<std::mutex> guard(g_lock);
	const UInt32 answer = osh::Answer(g_state, g_mode, loading, info, holds, walk);
	QueryPerformanceCounter(&to);
	const std::uint64_t ticks = static_cast<std::uint64_t>(to.QuadPart - from.QuadPart);
	g_state.counts.ticks += ticks;
	g_state.counts.longest = ticks > g_state.counts.longest ? ticks : g_state.counts.longest;
	return answer;
}

}  // namespace

void InstallOwnerScanHint(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	const sm::Mode mode = sm::ModeOf(static_cast<int>(GetPrivateProfileIntA("Route", "OwnerScanHint", 0, iniPath)));
	if (mode == sm::Mode::Off) {
		return;  // no patch: the game's walk
	}
	UInt8 expected[10] = {0xE8, 0, 0, 0, 0, 0x83, 0xC4, 0x04, 0x85, 0xC0}, patch[5] = {0xE8};
	const UInt32 toOriginal = kGetOwnerTopic - (kClearDataSite + 5);
	const UInt32 toRoute = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&Replacement)) - (kClearDataSite + 5);
	std::memcpy(expected + 1, &toOriginal, 4);
	std::memcpy(patch + 1, &toRoute, 4);
	if (!Verify(kClearDataSite, expected, sizeof(expected))) {
		log("Route: owner scan hint - the call at %08X is not the game's own; not routed", kClearDataSite);
		return;
	}
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	g_mode = mode;
	g_log = log;
	if (!SafeWrite(kClearDataSite, patch, sizeof(patch))) {
		g_mode = sm::Mode::Off;
		log("Route: owner scan hint - the call at %08X could not be written; not routed", kClearDataSite);
		return;
	}
	log("Route: owner scan hint (%s) - the topic of an info, asked by TESTopicInfo::ClearData while the files load, is %s", sm::Name(mode),
	    mode == sm::Mode::Observe ? "found by the game's walk, counted and timed"
	    : mode == sm::Mode::On    ? "looked for first in the topic the last call found"
	                              : "found by the game's walk, the last topic's answer compared with it");
}

void LogOwnerScanHintSummary() {
	if (g_mode == sm::Mode::Off || g_log == nullptr) {
		return;
	}
	osh::Counts c;
	{
		std::lock_guard<std::mutex> guard(g_lock);
		c = g_state.counts;
	}
	if (c.calls == 0 && c.outside == 0) {
		return;
	}
	char line[500];
	osh::FormatSummary(c, sm::Name(g_mode), g_ticksPerMs, line, sizeof(line));
	g_log("%s", line);
}

}  // namespace obng::plugin
