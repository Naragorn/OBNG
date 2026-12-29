#include "PaletteRows.h"

#include <atomic>
#include <windows.h>
#include "Memory.h"
#include "PaletteRowsBridge.h"

namespace obng::plugin {
namespace {
namespace pb = palette_bridge;
namespace palette = engine::render::palette;
using Result = palette::Result;
using Frame = pb::port::Frame;
using Handle = palette::Handle;

LogFn g_log = nullptr;
bool g_shadow = false, g_alternate = false;
std::atomic<bool> g_on{true};
std::atomic<Handle> g_checked{}, g_bones{}, g_unsupported{}, g_exceptional{}, g_mismatches{};

void Count(Result result, Handle n) {
	switch (result) {
		case Result::Passed:
			g_checked.fetch_add(1,std::memory_order_relaxed);
			g_bones.fetch_add(n,std::memory_order_relaxed);
			break;
		case Result::Unsupported: g_unsupported.fetch_add(1,std::memory_order_relaxed); break;
		case Result::Exceptional: g_exceptional.fetch_add(1,std::memory_order_relaxed); break;
		case Result::Mismatch: g_mismatches.fetch_add(1,std::memory_order_relaxed); break;
	}
}

void __fastcall Compare(const Frame* f) {
	Count(pb::port::Run<true>(*f), f->count);
}

bool __fastcall Route(const Frame* f) {
	return pb::port::Run<false>(*f) == Result::Passed;
}

bool __fastcall Alternate(const Frame* f) {
	if (!g_on.load(std::memory_order_relaxed)) return false;
	const auto result = pb::port::Run<false>(*f);
	Count(result, f->count);
	return result == Result::Passed;
}

bool Install() {
	const pb::Plan plan{g_shadow};
	auto* bytes = static_cast<UInt8*>(VirtualAlloc(nullptr, plan.kStub, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
	if (!bytes) return false;
	const auto base = reinterpret_cast<Handle>(bytes);
	const auto target = g_shadow ? reinterpret_cast<Handle>(&Compare) :
	                    reinterpret_cast<Handle>(g_alternate ? &Alternate : &Route);
	DWORD prior;
	if (plan.Emit(bytes,plan.kStub,base,target) &&
	    VirtualProtect(bytes,plan.kStub,PAGE_EXECUTE_READ,&prior) &&
	    FlushInstructionCache(GetCurrentProcess(),bytes,plan.kStub) &&
	    plan.Apply(base,&SafeWrite)) return true;
	VirtualFree(bytes,0,MEM_RELEASE);
	return false;
}
}  // namespace

void InstallPaletteRows(const char* iniPath, LogFn log) {
	const auto mode = GetPrivateProfileIntA("Route","PaletteRows",0,iniPath);
	if (!mode || g_log) return;
	g_shadow = mode == 1;
	g_alternate = !g_shadow && GetPrivateProfileIntA("Route","PaletteRowsAlternate",0,iniPath) != 0;
	if (mode > 2 || !Install()) {
		log("PaletteRows: invalid mode, incompatible builder or install failed, off");
		return;
	}
	g_log = log;
	log("PaletteRows: palettized rows at 0x007655F0, %s",g_shadow ? "check" : g_alternate ? "alternating" : "on");
}

void LogPaletteRowsSummary() {
	if (!g_log || (!g_shadow && !g_alternate)) return;
	if (g_alternate) {
		LARGE_INTEGER tick;
		QueryPerformanceCounter(&tick);
		const bool wasOn = g_on.load(std::memory_order_relaxed);
		g_on.store(!wasOn,std::memory_order_relaxed);
		g_log("PaletteRows: %s until tick %lld",wasOn ? "on" : "off",tick.QuadPart);
	}
	g_log("PaletteRows: passed %u palettes %u bones, unsupported %u exceptional %u mismatches %u",
	      g_checked.load(),g_bones.load(),g_unsupported.load(),g_exceptional.load(),g_mismatches.load());
}
}  // namespace obng::plugin
