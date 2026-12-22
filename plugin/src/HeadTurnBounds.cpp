#include "HeadTurnBounds.h"

#include <windows.h>

#include "engine/scene/HeadTurnBoundsLogic.h"
#include "engine/scene/SceneUpdate.h"

namespace obng::plugin {

namespace {

namespace ht = obng::engine::scene::head_turn;
namespace su = obng::engine::scene::scene_update;
namespace eng = obng::engine::scene::scene_update::engine;

// Read 2026-12-22 in Oblivion.exe 1.2.0.416 (objdump): BSBipNode::UpdateNodeButSkip 0x0047CA90, __thiscall(node; float
// time, bool controllers, NiNode* skip), RET 0Ch: `push esi; push edi; mov edi,ecx; xor esi,esi`. Its loop ends at the
// word +0xB8, a slot is read when it is below the word +0xB6. Named by tes4decomp (BSBipNode.cpp:358).
constexpr UInt32 kUpdateNodeButSkip = 0x0047CA90;
constexpr UInt8 kUpdateNodeButSkipBytes[] = {0x56, 0x57, 0x8B, 0xF9, 0x33, 0xF6};
constexpr UInt32 kUsedOffset = 0xB8;

using ButSkipFn = void(__thiscall*)(void* node, float time, UInt32 controllers, void* skip);

LogFn g_log = nullptr;
int g_setting = 0;
void* g_original = nullptr;
volatile DWORD g_runThread = 0;  // the thread inside a flat skeleton run, 0: none
volatile UInt32 g_runRoot = 0;   // that run's root
double g_ticksPerMs = 1.0;
volatile LONG64 g_calls = 0, g_updated = 0, g_passes = 0, g_ticks = 0;

struct EnginePort {
	std::uint32_t Used(ht::Handle node) const { return eng::Word(node, kUsedOffset); }
	std::uint32_t Slots(ht::Handle node) const { return eng::Word(node, eng::kChildSlotsOffset); }
	ht::Handle Child(ht::Handle node, std::uint32_t i) const { return eng::Dword(eng::Dword(node, eng::kChildrenOffset), 4 * i); }
	ht::Handle Parent(ht::Handle h) const { return eng::Dword(h, eng::kParentOffset); }
	bool PlainNode(ht::Handle h) const { return eng::Tree{}.KindOf(h) == su::Kind::Node; }
	void UpdateDownward(ht::Handle h, float time, bool controllers) const {
		reinterpret_cast<eng::UpdateDownwardFn>(eng::Slot(h, eng::kSlotUpdateDownwardPass))(eng::Pointer(h), time, controllers ? 1 : 0);
	}
	void UpdateUpward(ht::Handle node) const {
		reinterpret_cast<eng::NoArgFn>(eng::Slot(node, eng::kSlotUpdateUpwardPass))(eng::Pointer(node));
	}
};

void __fastcall Replacement(void* self, void* /*edx*/, float time, UInt32 controllers, void* skip) {
	LARGE_INTEGER start;
	QueryPerformanceCounter(&start);
	if (g_setting == 1) {
		EnginePort port;
		const UInt32 root = g_runThread == GetCurrentThreadId() ? g_runRoot : 0;
		const ht::Work work = ht::UpdateButSkip(port, static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(self)),
		                                        static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(skip)), time, (controllers & 0xFF) != 0, root);
		InterlockedAdd64(&g_updated, work.updated);
		InterlockedAdd64(&g_passes, work.passes);
	} else {
		reinterpret_cast<ButSkipFn>(g_original)(self, time, controllers, skip);
	}
	LARGE_INTEGER end;
	QueryPerformanceCounter(&end);
	InterlockedAdd64(&g_ticks, end.QuadPart - start.QuadPart);
	InterlockedIncrement64(&g_calls);
}

}  // namespace

SkeletonRunMark::SkeletonRunMark(std::uint32_t root) {
	g_runRoot = root;
	g_runThread = GetCurrentThreadId();
}

SkeletonRunMark::~SkeletonRunMark() {
	g_runThread = 0;
	g_runRoot = 0;
}

void InstallHeadTurnBounds(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	const int setting = GetPrivateProfileIntA("Route", "HeadTurnBounds", 0, iniPath);
	if (setting != 1 && setting != 2) {
		return;
	}
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	g_log = log;
	g_setting = setting;
	if (!InstallEntryDetour("BSBipNode::UpdateNodeButSkip 0x0047CA90 (head turn bounds)", kUpdateNodeButSkip, kUpdateNodeButSkipBytes,
	                        sizeof(kUpdateNodeButSkipBytes), reinterpret_cast<const void*>(&Replacement), &g_original, log,
	                        setting == 1 ? DetourRole::Route : DetourRole::Shadow)) {
		g_setting = 0;
		return;
	}
	log("Route: head turn bounds - %s", setting == 1 ? "on: turning a head works out the bounds above it at most once" : "timed only, nothing changed");
}

void LogHeadTurnBoundsSummary() {
	if (g_setting == 0 || g_log == nullptr) {
		return;
	}
	const LONG64 calls = InterlockedExchange64(&g_calls, 0), updated = InterlockedExchange64(&g_updated, 0);
	const LONG64 passes = InterlockedExchange64(&g_passes, 0), ticks = InterlockedExchange64(&g_ticks, 0);
	if (calls == 0) {
		return;
	}
	const double ms = static_cast<double>(ticks) / g_ticksPerMs;
	if (g_setting == 1) {
		g_log("Route: head turn bounds - %lld turns in %.2f ms (%.2f us each); %lld parts updated, %lld upward passes run", calls, ms,
		      ms * 1000.0 / static_cast<double>(calls), updated, passes);
	} else {
		g_log("Route: head turn bounds (timed only) - %lld turns in %.2f ms (%.2f us each)", calls, ms, ms * 1000.0 / static_cast<double>(calls));
	}
}

}  // namespace obng::plugin
