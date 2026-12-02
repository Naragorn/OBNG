// [Route] AlphaGeometryIndex: BSShaderAccumulator::RenderAlphaGeometry 0x007ACF40 rebuilt without its n x m search
// (AlphaGeometryIndexLogic.h; class A). Every step below is the instructions' own, read in 0x007ACF40 - 0x007AD1BD
// (objdump of the shipped Oblivion.exe, md5 cdd2f0c5...; tes4decomp's BSShaderAccumulator.cpp as the reading aid for
// the names).
#include "AlphaGeometryIndex.h"

#include <intrin.h>
#include <windows.h>

#include "AlphaGeometryIndexLogic.h"
#include "ShadowTimeInfo.h"

namespace obng::plugin {

namespace {

namespace ag = obng::plugin::alpha_geometry_index;

constexpr UInt32 kRenderAlphaGeometry = 0x007ACF40;
constexpr UInt8 kEntryBytes[] = {0x83, 0xEC, 0x0C, 0xA1, 0x28, 0xF9, 0xB3, 0x00};  // sub esp,0Ch; mov eax,[0x00B3F928]

constexpr UInt32 kRendererGlobal = 0x00B3F928;
constexpr UInt32 kRenderingAlphaByte = 0x00B42CDD;  // bRenderingAlpha, set to 1 at the start
constexpr UInt32 kRenderModeWord = 0x00B42EAC;      // usRenderMode
constexpr UInt32 kClockMs = 0x00B33EA0;             // TimeInfo's clock (a frame's mark)

// The accumulator (thiscall, ECX).
constexpr UInt32 kItemsList = 0x0C;          // m_kItems: allocator vtable +0x0C, head +0x10, tail +0x14, count +0x18
constexpr UInt32 kItemsToSort = 0x1C;        // m_kItemsToSortAndRender, a list object or null (same layout)
constexpr UInt32 kItemCount = 0x20;          // m_iNumItems
constexpr UInt32 kItems = 0x28;              // m_ppkItems
constexpr UInt32 kDepths = 0x2C;             // m_pfDepths
constexpr UInt32 kCurrentItem = 0x30;        // m_iCurrItem
constexpr UInt32 kFadeList = 0x4C;           // kFadeGroups: allocator vtable +0x4C, head +0x50, tail +0x54, count +0x58
constexpr UInt32 kParticleList = 0x21C0;     // kParticlePasses: head +0x21C4, count +0x21CC
constexpr UInt32 kRenderEffects = 0x21E3;    // bRenderEffects
constexpr UInt32 kFadeDepth = 0x14;          // a fade group's fDepth
constexpr UInt32 kFadeGroupVtable = 0x00A8CB28;  // written before the group is freed (the inlined destructor)
constexpr UInt32 kGeometryShader = 0xBC;
constexpr UInt32 kShaderVertexMap = 0x30, kShaderPixelMap = 0x2C;

// Engine calls.
using GroupPassListFn = void(__thiscall*)(UInt32 accumulator, UInt32 group, UInt32 one);    // 0x007ABAC0
using FreeFn = void(__cdecl*)(UInt32 object);                                               // 0x00401F20
using GetPropertyFn = UInt32(__thiscall*)(UInt32 object, UInt32 kind);                      // 0x00707530
using DrawPassFn = void(__thiscall*)(UInt32 accumulator, UInt32 pass, UInt32 passEnum);     // 0x007A9820
using RemovePosFn = void(__thiscall*)(UInt32 list, UInt32* position);                       // 0x007AA860
using EnableFn = void(__cdecl*)(UInt32 passEnum, UInt32 one);                               // 0x007D1320, 0x007FD260
using ThisFn = int(__thiscall*)(UInt32 self);
using ThisArgFn = void(__thiscall*)(UInt32 self, UInt32 argument);
using OriginalFn = void(__fastcall*)(UInt32 accumulator, UInt32 edx);

ag::Mode g_mode = ag::Mode::kOff;
UInt32 g_alternate = 0;  // 1 by summary window, 2 by frame
volatile bool g_originalNow = false;
OriginalFn g_original = nullptr;
ag::PassIndex g_index;
ag::Counts g_counts;
UInt32 g_lastClock = 0;
UInt32 g_frameClock = 0;
std::uint64_t g_frameNumber = 0;
LogFn g_log = nullptr;
unsigned __int64 g_summaryTsc = 0;
LARGE_INTEGER g_summaryQpc{};

UInt32 Dword(UInt32 a) { return *reinterpret_cast<volatile const UInt32*>(static_cast<std::uintptr_t>(a)); }
void SetDword(UInt32 a, UInt32 v) { *reinterpret_cast<volatile UInt32*>(static_cast<std::uintptr_t>(a)) = v; }
float Float(UInt32 a) { return *reinterpret_cast<volatile const float*>(static_cast<std::uintptr_t>(a)); }
UInt32 VirtualAt(UInt32 object, UInt32 offset) { return Dword(Dword(object) + offset); }

// A list's head taken off and its node given back to the list's allocator (inlined at 0x007ACFC3 and 0x007AD150).
void RemoveHead(UInt32 list) {
	const UInt32 node = Dword(list + 4);
	const UInt32 next = Dword(node);
	SetDword(list + 4, next);
	if (next != 0) {
		SetDword(next + 4, 0);
	} else {
		SetDword(list + 8, 0);
	}
	reinterpret_cast<ThisArgFn>(VirtualAt(list, 8))(list, node);
	SetDword(list + 0xC, Dword(list + 0xC) - 1);
}

UInt32 FadeHead(UInt32 acc) {
	return Dword(acc + kFadeList + 0xC) != 0 ? Dword(Dword(acc + kFadeList + 4) + 8) : 0;
}

// The original's search: from the list's head, the first node whose pass draws the item.
UInt32 Walk(UInt32 acc, UInt32 item) {
	for (UInt32 node = Dword(acc + kParticleList + 4); node != 0; node = Dword(node)) {
		++g_counts.walkSteps;
		const UInt32 pass = Dword(node + 8);
		if (pass != 0 && Dword(pass) == item) {
			return node;
		}
	}
	return 0;
}

// The node of the item's first pass: by the index, by the walk, or both (mode 1: the walk's is drawn).
UInt32 FindPass(UInt32 acc, UInt32 item, bool indexed, UInt32 expectedCount) {
	if (indexed && Dword(acc + kParticleList + 0xC) != expectedCount) {
		return 0xFFFFFFFFu;  // something else changed the list: the caller walks from here on
	}
	if (!indexed) {
		return Walk(acc, item);
	}
	const UInt32 taken = g_index.Take(item);
	if (g_mode == ag::Mode::kVerify) {
		const UInt32 walked = Walk(acc, item);
		g_counts.mismatches += walked != taken ? 1u : 0u;
		return walked;
	}
	return taken;
}

void DrawFirstPass(UInt32 acc, UInt32 node) {
	const UInt32 pass = Dword(node + 8);
	const UInt32 passEnum = *reinterpret_cast<volatile const UInt16*>(static_cast<std::uintptr_t>(pass + 4));
	const UInt32 shader = Dword(Dword(pass) + kGeometryShader);
	const int type = shader != 0 ? reinterpret_cast<ThisFn>(VirtualAt(shader, 0x1C))(shader) : 0;
	const ag::Constants constants = ag::ConstantsOf(shader != 0, type);
	if (constants != ag::Constants::kNone) {
		reinterpret_cast<EnableFn>(constants == ag::Constants::kShadowLight ? 0x007D1320u : 0x007FD260u)(passEnum, 1);
		const UInt32 vertexMap = Dword(shader + kShaderVertexMap);
		reinterpret_cast<ThisFn>(VirtualAt(vertexMap, 0x48))(vertexMap);
		const UInt32 pixelMap = Dword(shader + kShaderPixelMap);
		reinterpret_cast<ThisFn>(VirtualAt(pixelMap, 0x48))(pixelMap);
	}
	reinterpret_cast<DrawPassFn>(0x007A9820u)(acc, pass, passEnum);
	UInt32 position = node;
	reinterpret_cast<RemovePosFn>(0x007AA860u)(acc + kParticleList, &position);
	++g_counts.passesDrawn;
}

bool NextItem(UInt32 acc, UInt32* item) {
	const UInt32 current = Dword(acc + kCurrentItem);
	if (current == 0) {
		return false;
	}
	SetDword(acc + kCurrentItem, current - 1);
	*item = Dword(Dword(acc + kItems) + 4 * (current - 1));
	return *item != 0;
}

// The fade groups farther than the item, drawn and freed (0x007ACF94 - 0x007ACFFC).
void DrawFadesBefore(UInt32 acc, UInt32* fade) {
	while (*fade != 0 && ag::FadeGoesFirst(Float(*fade + kFadeDepth), Float(Dword(acc + kDepths) + 4 * Dword(acc + kCurrentItem)))) {
		reinterpret_cast<GroupPassListFn>(0x007ABAC0u)(acc, *fade, 1);
		SetDword(*fade, kFadeGroupVtable);
		reinterpret_cast<FreeFn>(0x00401F20u)(*fade);
		RemoveHead(acc + kFadeList);
		*fade = FadeHead(acc);
	}
}

// Builds the index; false when the list is too long (the walk then).
bool BuildIndex(UInt32 acc) {
	g_index.Clear();
	for (UInt32 node = Dword(acc + kParticleList + 4); node != 0; node = Dword(node)) {
		const UInt32 pass = Dword(node + 8);
		if (pass != 0 && !g_index.Add(node, Dword(pass))) {
			return false;
		}
	}
	return true;
}

void ClearItemLists(UInt32 acc) {
	const UInt32 toSort = Dword(acc + kItemsToSort);
	const UInt32 list = toSort != 0 ? toSort : acc + kItemsList;
	while (Dword(list + 0xC) != 0) {
		RemoveHead(list);
	}
}

void Rebuilt(UInt32 acc) {
	const UInt32 renderer = Dword(kRendererGlobal);
	SetDword(acc + kCurrentItem, Dword(acc + kItemCount));
	UInt32 item = 0;
	const bool any = NextItem(acc, &item);
	UInt32 fade = FadeHead(acc);
	*reinterpret_cast<volatile UInt8*>(static_cast<std::uintptr_t>(kRenderingAlphaByte)) = 1;
	const UInt32 listed = Dword(acc + kParticleList + 0xC);
	g_counts.listNodes += listed;
	bool indexed = any && BuildIndex(acc);
	g_counts.fallbacks += any && !indexed ? 1u : 0u;
	UInt32 expected = listed;
	for (bool more = any; more; more = NextItem(acc, &item)) {
		++g_counts.items;
		DrawFadesBefore(acc, &fade);
		const UInt32 property = reinterpret_cast<GetPropertyFn>(0x00707530u)(item, 4);
		const int type = property != 0 ? reinterpret_cast<ThisFn>(VirtualAt(property, 0x54))(property) : 0;
		const UInt16 renderMode = *reinterpret_cast<volatile const UInt16*>(static_cast<std::uintptr_t>(kRenderModeWord));
		const bool effects = *reinterpret_cast<volatile const UInt8*>(static_cast<std::uintptr_t>(acc + kRenderEffects)) != 0;
		g_counts.typeless += property != 0 && type == -1 ? 1u : 0u;
		const ag::ItemPath path = ag::PathOf(property != 0, effects, type, renderMode);
		if (path == ag::ItemPath::kImmediate) {
			reinterpret_cast<ThisArgFn>(VirtualAt(item, 0x84))(item, renderer);
			continue;
		}
		if (path == ag::ItemPath::kNothing) {
			continue;
		}
		UInt32 node = FindPass(acc, item, indexed, expected);
		if (node == 0xFFFFFFFFu) {
			indexed = false;
			++g_counts.fallbacks;
			node = Walk(acc, item);
		}
		if (node != 0) {
			DrawFirstPass(acc, node);
			--expected;
		}
	}
	ClearItemLists(acc);
}

void __fastcall Replacement(UInt32 acc, UInt32 /*edx*/) {
	const UInt32 clock = Dword(kClockMs);
	if (clock != g_lastClock) {
		g_lastClock = clock;
		++g_counts.frames;
	}
	++g_counts.calls;
	g_frameNumber += clock != g_frameClock ? 1u : 0u;
	g_frameClock = clock;
	const int k = ag::OriginalThisFrame(g_alternate, g_originalNow, g_frameNumber) ? 0 : 1;
	const UInt32 listed = Dword(acc + kParticleList + 0xC);
	const unsigned __int64 t0 = __rdtsc();
	if (k == 0) {
		g_original(acc, 0);
	} else {
		Rebuilt(acc);
	}
	const unsigned __int64 spent = __rdtsc() - t0;
	g_counts.ticks[k] += spent;
	++g_counts.timedCalls[k];
	if (listed > ag::kHeavyPasses) {
		g_counts.heavyTicks[k] += spent;
		++g_counts.heavyCalls[k];
	}
}

}  // namespace

void InstallAlphaGeometryIndex(const char* iniPath, LogFn log) {
	const UInt32 mode = GetPrivateProfileIntA("Route", "AlphaGeometryIndex", 0, iniPath);
	if (mode == 0 || mode > 2) {
		return;
	}
	g_mode = static_cast<ag::Mode>(mode);
	g_alternate = GetPrivateProfileIntA("Route", "AlphaGeometryIndexAlternate", 0, iniPath);
	g_log = log;
	if (!InstallEntryDetour("BSShaderAccumulator::RenderAlphaGeometry 0x007ACF40 (alpha geometry index)", kRenderAlphaGeometry, kEntryBytes,
	                        sizeof(kEntryBytes), reinterpret_cast<const void*>(&Replacement), reinterpret_cast<void**>(&g_original), log,
	                        DetourRole::Route)) {
		return;
	}
	g_summaryTsc = __rdtsc();
	QueryPerformanceCounter(&g_summaryQpc);
	log("Route: alpha geometry index (%s%s) - on: the blended geometry's particle passes found by an index instead of a walk of the list for every item",
	    g_mode == ag::Mode::kVerify ? "verify: both searches, the walk's pass drawn" : "indexed", g_alternate == 1 ? ", the original in every second window" : g_alternate == 2 ? ", the original in every second frame" : "");
}

void LogAlphaGeometryIndexSummary() {
	if (g_mode == ag::Mode::kOff || g_log == nullptr || g_original == nullptr) {
		return;
	}
	const unsigned __int64 tsc = __rdtsc();
	LARGE_INTEGER qpc{}, frequency{};
	QueryPerformanceCounter(&qpc);
	QueryPerformanceFrequency(&frequency);
	const double seconds = static_cast<double>(qpc.QuadPart - g_summaryQpc.QuadPart) / static_cast<double>(frequency.QuadPart);
	const double ticksPerMs = seconds > 0.0 ? static_cast<double>(tsc - g_summaryTsc) / (seconds * 1000.0) : 0.0;
	g_summaryTsc = tsc;
	g_summaryQpc = qpc;
	char line[700];
	ag::FormatSummary(g_counts, g_mode, g_alternate == 1 && g_originalNow, ticksPerMs, line, sizeof(line));  // read while the render thread counts: a call apart at worst
	g_counts = ag::Counts{};
	if (g_alternate == 1) {
		g_originalNow = !g_originalNow;
	}
	g_log("%s", line);
}

}  // namespace obng::plugin
