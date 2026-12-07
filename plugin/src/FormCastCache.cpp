#include "FormCastCache.h"

#include <windows.h>

#include <atomic>
#include <cstdint>

#include "FormCastCacheLogic.h"
#include "StartupModeLogic.h"

namespace obng::plugin {

namespace {

namespace fcc = obng::plugin::form_cast_cache;
namespace sm = obng::plugin::startup_mode;

// FormComponentCollection::InitFormComponentArray(TESForm*) 0x00466E80: thiscall, ECX = the collection (26 pointers,
// 0x68 bytes), one stack argument (ret 4 by the callee's convention; the decompile 0x466e80.c: _memset(ECX,0,0x68),
// slot 0 = the form, slots 1..25 = FUN_009832e6 = __RTDynamicCast(form, 0, TESForm's type descriptor, the target's,
// 0)); tes4decomp FormComponentCollection.cpp "FUNCTION PC1.2.1 0x00466E80". Entry bytes read 2026-12-07 in the
// original exe (md5 cdd2f0c5): push ebx; push esi; push edi; push 68h; mov edi,ecx.
constexpr UInt32 kInit = 0x00466E80;
constexpr UInt8 kInitBytes[] = {0x53, 0x56, 0x57, 0x6A, 0x68, 0x8B, 0xF9};
// The RTTI the cast reads (MSVC, 32-bit): the complete object locator at [vtable - 4] (signature 0 at +0), its class
// hierarchy descriptor's address at +0x10, the descriptor's attributes at +4.
constexpr UInt32 kLocatorOffsetInVtable = 4;
constexpr UInt32 kLocatorHierarchy = 0x10;
constexpr UInt32 kHierarchyAttributes = 4;

using InitFn = void(__fastcall*)(void* collection, void* edx, UInt32 form);

InitFn g_original = nullptr;
LogFn g_log = nullptr;
sm::Mode g_mode = sm::Mode::Off;
double g_ticksPerMs = 0.0;
UInt32 g_imageLow = 0;
UInt32 g_imageHigh = 0;
fcc::Table g_table;
std::atomic<std::uint64_t> g_calls{0}, g_cached{0}, g_learned{0}, g_unusable{0}, g_compared{0}, g_mismatches{0}, g_ticks{0}, g_longest{0};

UInt32 Read32(UInt32 address) {
	return *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(address));
}

// Whether the casts of a form with this vtable may be kept: the vtable, its locator and the locator's hierarchy
// descriptor are the game's own, and the descriptor says no class in the hierarchy is a virtual base.
bool Usable(UInt32 vtable) {
	if (!fcc::InImage(vtable, g_imageLow + kLocatorOffsetInVtable, g_imageHigh)) {
		return false;
	}
	const UInt32 locator = Read32(vtable - kLocatorOffsetInVtable);
	if (!fcc::InImage(locator, g_imageLow, g_imageHigh) || Read32(locator) != 0) {
		return false;
	}
	const UInt32 hierarchy = Read32(locator + kLocatorHierarchy);
	return fcc::InImage(hierarchy, g_imageLow, g_imageHigh) && fcc::Cacheable(Read32(hierarchy + kHierarchyAttributes));
}

void Record(std::uint64_t ticks) {
	g_ticks.fetch_add(ticks, std::memory_order_relaxed);
	std::uint64_t seen = g_longest.load(std::memory_order_relaxed);
	while (ticks > seen && !g_longest.compare_exchange_weak(seen, ticks, std::memory_order_relaxed)) {
	}
}

void __fastcall Replacement(void* self, void* edx, UInt32 form) {
	LARGE_INTEGER from;
	LARGE_INTEGER to;
	QueryPerformanceCounter(&from);
	g_calls.fetch_add(1, std::memory_order_relaxed);
	auto* const out = static_cast<UInt32*>(self);
	const UInt32 vtable = form != 0 ? Read32(form) : 0;
	const fcc::Shape* shape = vtable != 0 ? g_table.Find(vtable) : nullptr;
	const bool usable = shape == nullptr && vtable != 0 && sm::RunsRebuilt(g_mode) && Usable(vtable);
	const fcc::Route route = fcc::Choose(g_mode, form == 0, shape != nullptr, usable);
	if (route == fcc::Route::Cache) {
		fcc::Fill(*shape, form, out);
		g_cached.fetch_add(1, std::memory_order_relaxed);
	} else {
		UInt32 mine[fcc::kSlots];
		if (route == fcc::Route::Check) {
			fcc::Fill(*shape, form, mine);
		}
		g_original(self, edx, form);
		if (route == fcc::Route::Check) {
			g_cached.fetch_add(1, std::memory_order_relaxed);
			g_compared.fetch_add(1, std::memory_order_relaxed);
			if (fcc::FirstDifference(mine, out) != fcc::kSlots) {
				g_mismatches.fetch_add(1, std::memory_order_relaxed);
			}
		} else if (route == fcc::Route::OriginalAndLearn) {
			// The game's own casts of the first form of this vtable are what the others get, as offsets from the form.
			if (g_table.Insert(vtable, fcc::ShapeOf(form, out))) {
				g_learned.fetch_add(1, std::memory_order_relaxed);
			} else {
				g_unusable.fetch_add(1, std::memory_order_relaxed);  // the table is full
			}
		} else if (sm::RunsRebuilt(g_mode)) {
			g_unusable.fetch_add(1, std::memory_order_relaxed);  // a null form, or a vtable that may not be kept
		}
	}
	QueryPerformanceCounter(&to);
	Record(static_cast<std::uint64_t>(to.QuadPart - from.QuadPart));
}

}  // namespace

void InstallFormCastCache(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	const sm::Mode mode = sm::ModeOf(static_cast<int>(GetPrivateProfileIntA("Route", "FormCastCache", 0, iniPath)));
	if (mode == sm::Mode::Off) {
		return;  // no patch: the game's casts
	}
	// The exe's image, for the check that a vtable and its RTTI are the game's own.
	const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(GetModuleHandleA(nullptr));
	const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(reinterpret_cast<const UInt8*>(dos) + dos->e_lfanew);
	g_imageLow = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(dos));
	g_imageHigh = g_imageLow + nt->OptionalHeader.SizeOfImage;
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	g_log = log;
	g_mode = mode;
	void* original = nullptr;
	if (!InstallEntryDetour("the form component array 0x00466E80", kInit, kInitBytes, sizeof(kInitBytes), reinterpret_cast<const void*>(&Replacement),
	                        &original, log, DetourRole::Route)) {
		g_mode = sm::Mode::Off;
		return;
	}
	g_original = reinterpret_cast<InitFn>(original);
	log("Route: form cast cache (%s) - a form's 25 component casts are %s", sm::Name(mode),
	    mode == sm::Mode::Observe ? "made by the game, counted and timed"
	    : mode == sm::Mode::On    ? "kept per vtable after the first form of it, the others filled from them"
	                              : "made by the game, and the kept ones compared with them");
}

void LogFormCastCacheSummary() {
	if (g_mode == sm::Mode::Off || g_log == nullptr || g_calls.load(std::memory_order_relaxed) == 0) {
		return;
	}
	fcc::Counts c;
	c.calls = g_calls.load(std::memory_order_relaxed);
	c.cached = g_cached.load(std::memory_order_relaxed);
	c.learned = g_learned.load(std::memory_order_relaxed);
	c.unusable = g_unusable.load(std::memory_order_relaxed);
	c.compared = g_compared.load(std::memory_order_relaxed);
	c.mismatches = g_mismatches.load(std::memory_order_relaxed);
	c.ticks = g_ticks.load(std::memory_order_relaxed);
	c.longest = g_longest.load(std::memory_order_relaxed);
	char line[500];
	fcc::FormatSummary(c, sm::Name(g_mode), g_ticksPerMs, line, sizeof(line));
	g_log("%s", line);
}

}  // namespace obng::plugin
