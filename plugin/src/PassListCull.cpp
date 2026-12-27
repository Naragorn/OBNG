#include "PassListCull.h"

#include <windows.h>

#include <intrin.h>

#include "EntryDetour.h"
#include "OcclusionCull.h"
#include "engine/render/PassListFilterLogic.h"

namespace obng::plugin {

namespace {

namespace filter = obng::engine::render::pass_list_filter;

// Read 2026-12-27 in the instructions and in tes4decomp ParallaxShader.cpp, which agree: thiscall(list, pass id), RET 8.
struct ListFunction {
	const char* name;
	UInt32 address;
	UInt8 bytes[7];  // push -1; push the frame's handler
	bool strips;
};
constexpr ListFunction kFunctions[] = {
    {"BSBatchRenderer::RenderShadowLightPassList 0x007F6FC0", 0x007F6FC0, {0x6A, 0xFF, 0x68, 0xC2, 0x01, 0x9D, 0x00}, true},
    {"BSBatchRenderer::RenderAlphaTestPassList 0x007F8DB0", 0x007F8DB0, {0x6A, 0xFF, 0x68, 0x80, 0x03, 0x9D, 0x00}, false},
    {"BSBatchRenderer::RenderTransformPassList 0x007F86C0", 0x007F86C0, {0x6A, 0xFF, 0x68, 0x2D, 0x03, 0x9D, 0x00}, false},
    {"BSBatchRenderer::RenderSpeedTreeBranchPassList 0x007F7EE0", 0x007F7EE0, {0x6A, 0xFF, 0x68, 0xB8, 0x02, 0x9D, 0x00}, true},
};
constexpr unsigned kCount = sizeof(kFunctions) / sizeof(kFunctions[0]);
constexpr UInt32 kRemoveAll = 0x007AA6C0;  // BSTPersistentList::RemoveAll: thiscall, RET

using ListFn = void(__fastcall*)(void* self, void* edx, UInt32 list, UInt32 pass);
using RemoveAllFn = void(__thiscall*)(UInt32 list);

struct GameMemory {
	std::uint32_t Read(std::uint32_t a) const { return *reinterpret_cast<const std::uint32_t*>(static_cast<std::uintptr_t>(a)); }
	void Write(std::uint32_t a, std::uint32_t v) const { *reinterpret_cast<std::uint32_t*>(static_cast<std::uintptr_t>(a)) = v; }
};

void* g_originals[kCount] = {};
LogFn g_log = nullptr;
bool g_installed = false;
bool g_alternate = false;
volatile LONG g_onNow = 1;
bool g_asked = false;  // a filtered list runs: its geometries have been asked about
struct FunctionStats {
	unsigned __int64 lists = 0, items = 0, hidden = 0, ticks = 0;
};
FunctionStats g_stats[kCount];
unsigned g_firstPass = 0;
unsigned __int64 g_summaryTsc = 0;
LARGE_INTEGER g_summaryQpc{};

void RunFiltered(unsigned i, void* self, void* edx, UInt32 list, UInt32 pass) {
	FunctionStats& stats = g_stats[i];
	const GameMemory memory;
	const filter::Taken hidden = filter::TakeOut(memory, list, [&](std::uint32_t item) {
		++stats.items;
		return OcclusionCullDraws(memory.Read(item), kFunctions[i].strips);  // the item's first field is its geometry
	});
	stats.hidden += hidden.count;
	if (memory.Read(list + filter::kListHead) != 0) {
		g_asked = true;
		reinterpret_cast<ListFn>(g_originals[i])(self, edx, list, pass);
		g_asked = false;
	} else {
		reinterpret_cast<RemoveAllFn>(static_cast<std::uintptr_t>(kRemoveAll))(list);  // what the function does at its end
	}
	filter::GiveBack(memory, list, hidden);
}

template <unsigned i>
void __fastcall List(void* self, void* edx, UInt32 list, UInt32 pass) {
	if (!OcclusionCullInEyePass()) {  // the water's and the shadows' lists: not filtered, not in the numbers either
		reinterpret_cast<ListFn>(g_originals[i])(self, edx, list, pass);
		return;
	}
	const unsigned __int64 t0 = __rdtsc();
	++g_stats[i].lists;
	if (g_onNow != 0) {
		RunFiltered(i, self, edx, list, pass);
	} else {
		reinterpret_cast<ListFn>(g_originals[i])(self, edx, list, pass);
	}
	g_stats[i].ticks += __rdtsc() - t0;
}
const void* const kDetours[kCount] = {reinterpret_cast<const void*>(&List<0>), reinterpret_cast<const void*>(&List<1>), reinterpret_cast<const void*>(&List<2>),
                                      reinterpret_cast<const void*>(&List<3>)};

}  // namespace

bool DirectDrawWanted(UInt32 geometry, bool strips) { return g_asked || OcclusionCullDraws(geometry, strips); }

void InstallPassListCull(const char* iniPath, LogFn log) {
	if (g_installed || GetPrivateProfileIntA("Route", "PassListCull", 0, iniPath) == 0) { return; }
	g_log = log;
	g_alternate = GetPrivateProfileIntA("Route", "PassListCullAlternate", 0, iniPath) != 0;
	for (unsigned i = 0; i < kCount; ++i) {
		const ListFunction& f = kFunctions[i];
		if (!InstallEntryDetour(f.name, f.address, f.bytes, sizeof(f.bytes), kDetours[i], &g_originals[i], log, DetourRole::Route)) { return; }
	}
	g_installed = true;
	g_summaryTsc = __rdtsc();
	QueryPerformanceCounter(&g_summaryQpc);
	log("Route: pass lists without the hidden geometries - on for %u functions%s", kCount, g_alternate ? "; alternating: only in every second summary window" : "");
}

void LogPassListCullSummary() {
	if (!g_installed) { return; }
	const unsigned passes = OcclusionCullEyePasses() - g_firstPass;
	g_firstPass += passes;
	const unsigned __int64 tsc = __rdtsc();
	LARGE_INTEGER qpc{}, frequency{};
	QueryPerformanceCounter(&qpc);
	QueryPerformanceFrequency(&frequency);
	const double ms = 1000.0 * static_cast<double>(qpc.QuadPart - g_summaryQpc.QuadPart) / static_cast<double>(frequency.QuadPart);
	const double perMs = ms > 0.0 ? static_cast<double>(tsc - g_summaryTsc) / ms : 0.0;
	g_summaryTsc = tsc, g_summaryQpc = qpc;
	const double p = passes != 0 ? static_cast<double>(passes) : 1.0;
	double each[kCount] = {}, all = 0.0;
	for (unsigned i = 0; i < kCount; ++i) {
		each[i] = perMs > 0.0 ? static_cast<double>(g_stats[i].ticks) / perMs / p : 0.0;
		all += each[i];
	}
	const auto& s = g_stats;
	g_log("Route: pass lists without the hidden geometries (%s in this window) - %u passes, %.3f ms a pass in the four; land %.3f ms, items %.0f, hidden %.0f; "
	      "billboards %.3f, %.0f, %.0f; leaves %.3f, %.0f, %.0f; branches %.3f, %.0f, %.0f",
	      g_onNow != 0 ? "on" : "off", passes, all, each[0], s[0].items / p, s[0].hidden / p, each[1], s[1].items / p, s[1].hidden / p, each[2], s[2].items / p,
	      s[2].hidden / p, each[3], s[3].items / p, s[3].hidden / p);
	for (FunctionStats& f : g_stats) { f = {}; }
	if (g_alternate) { InterlockedExchange(&g_onNow, g_onNow != 0 ? 0 : 1); }
}

}  // namespace obng::plugin
