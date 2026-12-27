#include "TreeUpdateTurns.h"

#include <windows.h>

#include <intrin.h>

#include <cstring>
#include <memory>

#include "EntryDetour.h"
#include "StepHooks.h"
#include "engine/scene/ReferenceAnimRateLogic.h"
#include "engine/scene/TreeUpdateTurnsLogic.h"

namespace obng::plugin {

namespace {

namespace turns = obng::engine::scene::tree_update_turns;

// Read 2026-12-27 in the instructions and in tes4decomp BSTreeNode.cpp / GlobalFunc.cpp, which agree.
constexpr UInt32 kPass = 0x00563F20;         // thiscall(time), RET 4; the tree node's slot in the update passes only
constexpr UInt8 kPassBytes[] = {0x80, 0x3D, 0xE8, 0x25, 0xB1, 0x00, 0x00};  // cmp byte ptr [00B125E8h],0
constexpr UInt32 kWorldCamera = 0x00B39E00;  // the camera the pass tests against
constexpr UInt32 kPlanes = 0x00B34398;       // its six planes, made by 0x0047F7B0 at the first test of a frame
constexpr UInt32 kPlanesTime = 0x00B069C4;   // the clock they were made at
constexpr UInt32 kClockMs = 0x00B33EA0;      // TimeInfo's clockMs (knowledge/frame-clock.md)
constexpr UInt32 kWorldBound = 0x20;         // NiAVObject: the bound, centre and radius
constexpr UInt32 kWorldTranslation = 0x88;
constexpr UInt32 kNextLeafTest = 0xEC;       // BSTreeNode: the time of the next leaf test

using PassFn = void(__fastcall*)(UInt32 self, void* edx, float time);

void* g_original = nullptr;
LogFn g_log = nullptr;
std::unique_ptr<turns::Turns> g_turns;
turns::Counts g_counts;
obng::engine::scene::reference_anim_rate::Clock g_clock;
UInt32 g_every = 1;
volatile DWORD g_thread = 0;  // the main thread, noted at each update step: the only one that leaves trees out (the first caller is a loader)
bool g_alternate = false;
volatile LONG g_onNow = 1;
unsigned __int64 g_calls = 0, g_ticks = 0, g_summaryTsc = 0;
unsigned __int64 g_firstFrame = 0;
struct Seen {  // the trees in the frustum, a frame of this window
	unsigned now = 0, least = ~0u, most = 0;
	void EndFrame() {
		if (now != 0) { least = now < least ? now : least, most = now > most ? now : most; }
		now = 0;
	}
};
Seen g_seen;
LARGE_INTEGER g_summaryQpc{};

template <typename T>
T ReadAt(UInt32 address) {
	T value;
	std::memcpy(&value, reinterpret_cast<const void*>(static_cast<std::uintptr_t>(address)), sizeof(value));
	return value;
}

// Whether this frame's pass over the tree can be left out.
bool LeftOut(UInt32 tree, float time) {
	const UInt32 clock = ReadAt<UInt32>(kClockMs), camera = ReadAt<UInt32>(kWorldCamera);
	const auto before = g_clock.frame;
	g_clock.See(clock);
	if (g_clock.frame != before) { g_seen.EndFrame(); }
	if (!(time > 0.0f) || camera == 0 || ReadAt<UInt32>(kPlanesTime) != clock) { return false; }  // the game makes the planes at its first test
	const auto& planes = *reinterpret_cast<const turns::Plane(*)[6]>(static_cast<std::uintptr_t>(kPlanes));
	if (!turns::InFrustum(planes, ReadAt<turns::Sphere>(tree + kWorldBound))) {
		++g_counts.outside;
		return true;
	}
	++g_seen.now;
	return g_turns->Decide(tree, ReadAt<turns::Place>(tree + kWorldTranslation), ReadAt<turns::Place>(camera + kWorldTranslation),
	                       turns::LeafTestDue(ReadAt<float>(tree + kNextLeafTest), time), g_clock.frame, g_every, g_counts) == turns::Why::Rest;
}

void NoteThread() { g_thread = GetCurrentThreadId(); }

void __fastcall Pass(UInt32 self, void* edx, float time) {
	if (GetCurrentThreadId() != g_thread) {
		reinterpret_cast<PassFn>(g_original)(self, edx, time);
		return;
	}
	const unsigned __int64 t0 = __rdtsc();
	++g_calls;
	if (g_onNow == 0 || !LeftOut(self, time)) { reinterpret_cast<PassFn>(g_original)(self, edx, time); }
	g_ticks += __rdtsc() - t0;
}

}  // namespace

void InstallTreeUpdateTurns(const char* iniPath, LogFn log) {
	if (g_original != nullptr) { return; }
	const UINT every = GetPrivateProfileIntA("Route", "TreeUpdateEvery", 1, iniPath);
	if (every <= 1) { return; }
	g_log = log;
	g_every = every > 16 ? 16 : every;
	g_alternate = GetPrivateProfileIntA("Route", "TreeUpdateAlternate", 0, iniPath) != 0;
	g_turns = std::make_unique<turns::Turns>();
	if (!AddStepHook(&NoteThread, "trees' update by turns: the main thread", log)) { return; }
	if (!InstallEntryDetour("BSTreeNode::UpdateSelectedDownwardPass 0x00563F20", kPass, kPassBytes, sizeof(kPassBytes), reinterpret_cast<const void*>(&Pass),
	                        &g_original, log, DetourRole::Route)) {
		return;
	}
	g_summaryTsc = __rdtsc();
	QueryPerformanceCounter(&g_summaryQpc);
	log("Route: trees' update by turns - a tree in the frustum in one frame of %u%s", g_every, g_alternate ? "; alternating: only in every second summary window" : "");
}

void LogTreeUpdateTurnsSummary() {
	if (g_original == nullptr) { return; }
	const turns::Counts c = g_counts;
	g_counts = {};
	const unsigned __int64 ticks = g_ticks, calls = g_calls, tsc = __rdtsc(), frames = g_clock.frame - g_firstFrame;
	g_ticks = 0, g_calls = 0, g_firstFrame = g_clock.frame;
	LARGE_INTEGER qpc{}, frequency{};
	QueryPerformanceCounter(&qpc);
	QueryPerformanceFrequency(&frequency);
	const double ms = 1000.0 * static_cast<double>(qpc.QuadPart - g_summaryQpc.QuadPart) / static_cast<double>(frequency.QuadPart);
	const double perMs = ms > 0.0 ? static_cast<double>(tsc - g_summaryTsc) / ms : 0.0;
	g_summaryTsc = tsc, g_summaryQpc = qpc;
	g_log("Route: trees' update by turns (every %u., %s in this window) - %llu trees, %.3f ms in all, %.3f us a tree; outside the frustum %llu; left out %llu; "
	      "updated %llu on their turn, %llu after a turn missed, %llu for the camera, %llu for their leaves, %llu new, %llu without a place; %llu frames, %u to %u trees in the frustum",
	      g_every, g_onNow != 0 ? "on" : "off", calls, perMs > 0.0 ? static_cast<double>(ticks) / perMs : 0.0,
	      perMs > 0.0 && calls != 0 ? 1000.0 * static_cast<double>(ticks) / perMs / static_cast<double>(calls) : 0.0, c.outside, c.rest, c.turn, c.entered,
	      c.moved, c.leaves, c.fresh, c.noRoom, frames, g_seen.most != 0 ? g_seen.least : 0, g_seen.most);
	g_seen = {};
	if (g_alternate) { InterlockedExchange(&g_onNow, g_onNow != 0 ? 0 : 1); }
}

}  // namespace obng::plugin
