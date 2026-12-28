#include "SelectedPrefetch.h"

#include <atomic>
#include <cstring>
#include <windows.h>
#include <xmmintrin.h>

#include "Memory.h"
#include "engine/scene/SceneUpdate.h"
#include "engine/scene/SelectedPrefetchLogic.h"

namespace obng::plugin {
namespace {

namespace hints = obng::engine::scene::selected_prefetch;
namespace eng = obng::engine::scene::scene_update::engine;
static_assert(eng::kChildrenOffset == 0xb0 && eng::kChildSlotsOffset == 0xb6);
static_assert(eng::kFlagsOffset == 0x18 && eng::kBoundRadiusOffset == 0x2c);
static_assert(sizeof(hints::Handle) == 4);

// 1.2.0416, 0x0070A190 in the NiNode vtable (+0x64), NiNode.cpp.
// At 0x0070A1D7 the zero-child exit is behind us, EDI holds the node,
// EBX the starting index 0. Replace the short jump and padding up to
// 0x0070A1E0. EAX, ECX, EDX and flags are dead. The back edge at
// 0x0070A266 still goes straight to the original live array load.
constexpr UInt32 kStart = 0x0070A1D7;
constexpr UInt32 kMethod = 0x0070A190;
static_assert(kStart + 9 == 0x0070A1E0);

LogFn g_log{};
bool g_check{}, g_alternate{};
UInt32 g_limit{};
std::atomic<bool> g_on{true};
std::atomic<UInt32> g_nodes{}, g_slots{}, g_changed{};

struct View {
	template<class T>
	static T Load(UInt32 address) {
		return *reinterpret_cast<const volatile T*>(static_cast<std::uintptr_t>(address));
	}
	hints::Slots Children(UInt32 node) const {
		return {Load<UInt32>(node + eng::kChildrenOffset), Load<UInt16>(node + eng::kChildSlotsOffset)};
	}
	UInt32 Child(UInt32 data, UInt32 index) const { return Load<UInt32>(data + 4 * index); }
	void Ask(UInt32 h) const {
		_mm_prefetch(reinterpret_cast<const char*>(static_cast<std::uintptr_t>(h + eng::kFlagsOffset)), _MM_HINT_T0);
		_mm_prefetch(reinterpret_cast<const char*>(static_cast<std::uintptr_t>(h + eng::kBoundRadiusOffset + 3)), _MM_HINT_T0);
	}
};

void __fastcall Hint(UInt32 node) {
	if (!g_on.load(std::memory_order_relaxed)) return;
	View view;
	if (!g_check) {
		hints::Warm<false>(view, node, g_limit);
		return;
	}
	const auto check = hints::Warm<true>(view, node, g_limit);
	++g_nodes;
	g_slots += check.slots;
	if (check.changes) {
		g_changed += check.changes;
		g_on.store(false, std::memory_order_relaxed);
	}
}

bool Original() {
	constexpr UInt8 entry[]{0xd9,0x44,0x24,0x04,0x53,0x57,0x8b,0xf9,0x0f,0xb6,0x47,0x18};
	constexpr UInt8 first[]{
		0xd9,0xee,0x33,0xdb,0x66,0x39,0x9f,0xb6,0,0,0,0xd9,0x5f,0x2c,0x0f,0x86,0x97,0,0,0,0x56,
		0xeb,0x07,0x8d,0xa4,0x24,0,0,0,0,0x8b,0x8f,0xb0,0,0,0,0x8b,0x34,0x99,0x85,0xf6,0x74,0x6d};
	constexpr UInt8 next[]{0x0f,0xb7,0x87,0xb6,0,0,0,0x83,0xc3,1,0x3b,0xd8,0x0f,0x82,0x74,0xff,0xff,0xff};
	return View::Load<UInt32>(eng::kNiNodeVtable + eng::kSlotUpdateSelectedDownwardPass) == kMethod &&
	       Verify(kMethod, entry, sizeof(entry)) && Verify(kStart - 21, first, sizeof(first)) &&
	       Verify(0x0070A25A, next, sizeof(next));
}

}  // namespace

void InstallSelectedPrefetch(const char* iniPath, LogFn log) {
	const auto mode = GetPrivateProfileIntA("Route", "SelectedPrefetch", 0, iniPath);
	if (!mode || g_log) return;
	g_limit = GetPrivateProfileIntA("Route", "SelectedPrefetchLimit", 256, iniPath);
	if (!hints::Allowed(mode, g_limit) || !Original()) {
		log("SelectedPrefetch: off, invalid setting or changed selected pass");
		return;
	}
	g_check = mode == 1;
	g_alternate = !g_check && GetPrivateProfileIntA("Route", "SelectedPrefetchAlternate", 0, iniPath) != 0;
	UInt8 patch[]{0x8b,0xcf,0xe8,0,0,0,0,0x90,0x90};  // mov ecx,edi / call Hint
	const UInt32 relative = reinterpret_cast<UInt32>(&Hint) - (kStart + 7);
	std::memcpy(patch + 3, &relative, sizeof(relative));
	if (!SafeWrite(kStart, patch, sizeof(patch))) {
		log("SelectedPrefetch: off, could not patch the loop entry");
		return;
	}
	g_log = log;
	log("SelectedPrefetch: %s up to %u slots per node", g_check ? "check" : g_alternate ? "alternating" : "on", g_limit);
}

void LogSelectedPrefetchSummary() {
	if (!g_log) return;
	if (g_check) {
		g_log("SelectedPrefetch: checked %u nodes, %u slots, %u changed", g_nodes.load(), g_slots.load(), g_changed.load());
	}
	if (g_alternate) {
		LARGE_INTEGER tick;
		QueryPerformanceCounter(&tick);
		const bool wasOn = g_on.load(std::memory_order_relaxed);
		g_on.store(!wasOn, std::memory_order_relaxed);
		g_log("SelectedPrefetch: %s until tick %lld", wasOn ? "on" : "off", tick.QuadPart);
	}
}

}  // namespace obng::plugin
