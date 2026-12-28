#include "DecalTriangle.h"

#include <windows.h>
#include <atomic>

#include "Memory.h"
#include "engine/render/DecalTriangle.h"

namespace obng::plugin {
namespace {
namespace d = engine::render::decal;
namespace eng = d::engine;

// Both callers test AL. The original pops six dwords, interprets
// only the low byte of the strip argument and never reads the owner.
using Original = UInt8(__thiscall*)(void*, UInt32, std::int32_t, UInt32, UInt32, UInt32, UInt32);
Original g_original = nullptr;
LogFn g_log = nullptr;
bool g_check = false;
bool g_alternate = false;
std::atomic<bool> g_on{true};
std::atomic<UInt32> g_checked{}, g_different{}, g_kept{};

template <bool Check, bool Alternate>
UInt8 __fastcall Classify(void* owner, void*, UInt32 index, std::int32_t base, UInt32 strip,
                          UInt32 indices, UInt32 coordinates, UInt32 map) {
	if constexpr (Alternate) {
		if (!g_on.load(std::memory_order_relaxed)) {
			return g_original(owner, index, base, strip, indices, coordinates, map);
		}
	}
	const eng::Input input{indices, coordinates, map};
	const bool result = d::Triangle(input, index, base, (strip & 255) != 0);
	if constexpr (Check) {
		const UInt8 original = g_original(owner, index, base, strip, indices, coordinates, map);
		g_checked.fetch_add(1, std::memory_order_relaxed);
		if (result) g_kept.fetch_add(1, std::memory_order_relaxed);
		if (result != original) g_different.fetch_add(1, std::memory_order_relaxed);
		return original;
	}
	return result;
}

bool OriginalSites() {
	// InitializeUsingADG and InitializeUsingData. The latter supplies
	// a vertex map. Also refuse edits to the threshold or stack cleanup.
	constexpr UInt8 adg[]{0xe8,0x96,0xe8,0xff,0xff,0x84,0xc0};
	constexpr UInt8 data[]{0xe8,0xfd,0xd7,0xff,0xff,0x84,0xc0};
	constexpr UInt8 plane[]{0x00,0x00,0x00,0xa0,0x99,0x99,0xb9,0x3f};
	constexpr UInt8 end[]{0x83,0xc4,0x10,0xc2,0x18,0x00};
	const auto* bytes = reinterpret_cast<const UInt8*>(static_cast<std::uintptr_t>(eng::kAddress));
	return eng::OriginalBody(bytes) &&
	       Verify(0x0056E2D5, adg, sizeof(adg)) && Verify(0x0056F36E, data, sizeof(data)) &&
	       Verify(0x00A2FC80, plane, sizeof(plane)) && Verify(0x0056CCCC, end, sizeof(end));
}
}  // namespace

void InstallDecalTriangle(const char* iniPath, LogFn log) {
	if (g_original) return;
	const auto mode = GetPrivateProfileIntA("Route", "DecalTriangle", 0, iniPath);
	if (mode == 0) return;
	if (mode > 2 || !OriginalSites()) {
		log("DecalTriangle: invalid mode or change to 0x0056CB70, callers or threshold, off");
		return;
	}
	g_check = mode == 1;
	g_alternate = !g_check && GetPrivateProfileIntA("Route", "DecalTriangleAlternate", 0, iniPath) == 1;
	const auto hook = g_check ? &Classify<true, false> :
	                  g_alternate ? &Classify<false, true> : &Classify<false, false>;
	if (InstallEntryDetour("BSTempEffectGeometryDecal::ShouldAddTriangle 0x0056CB70", eng::kAddress,
	                       eng::kEntry, sizeof(eng::kEntry), reinterpret_cast<const void*>(hook),
	                       reinterpret_cast<void**>(&g_original), log, g_check ? DetourRole::Shadow : DetourRole::Route)) {
		g_log = log;
	}
}

void LogDecalTriangleSummary() {
	if (!g_log) return;
	if (g_check) {
		g_log("DecalTriangle: checked %u, kept %u, mismatches %u", g_checked.load(), g_kept.load(), g_different.load());
	}
	if (g_alternate) {
		LARGE_INTEGER tick;
		QueryPerformanceCounter(&tick);
		const bool on = g_on.load(std::memory_order_relaxed);
		g_on.store(!on, std::memory_order_relaxed);
		g_log("DecalTriangle: %s until tick %lld", on ? "on" : "off", tick.QuadPart);
	}
}

}  // namespace obng::plugin
