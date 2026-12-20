#include "DetectionProbe.h"

#include <windows.h>
#include <intrin.h>
#include <atomic>
#include <cstring>
#include <new>

#include "StepHooks.h"
#include "engine/diagnostics/DetectionLookup.h"

namespace obng::plugin {
namespace {

namespace d = obng::engine::detection;
// Steam EXE objdump 0x00631C50..0x00631C7B and tes4decomp HighProcess.cpp:504,
// HighProcess.h pDetectedActorList, BaseProcess.h DetectionState. __thiscall, RET 4.
constexpr UInt32 kLookup = 0x00631C50;
constexpr UInt8 kEntry[] = {0x8B, 0x89, 0x8C, 0x01, 0x00, 0x00};
constexpr UInt32 kList = 0x18C;
using Original = UInt32(__thiscall*)(void*, UInt32);
static_assert(sizeof(void*) == sizeof(UInt32));

void* g_original = nullptr;
LogFn g_log = nullptr;
d::Intervals<UInt32>* g_probe = nullptr;
std::atomic<DWORD> g_main{0};
std::atomic<unsigned> g_skipped{0};
unsigned long long g_frequency = 0;

UInt32 Word(UInt32 address) {
	UInt32 value;
	std::memcpy(&value, reinterpret_cast<const void*>(address), sizeof(value));
	return value;
}

d::Node<UInt32> ReadNode(UInt32 address) {
	const UInt32 state = Word(address);
	return {state, state ? Word(state) : 0, state ? Word(address + 4) : 0};
}

UInt32 __fastcall Lookup(void* owner, void*, UInt32 target) {
	const auto pc = reinterpret_cast<UInt32>(_ReturnAddress());
	const UInt32 result = reinterpret_cast<Original>(g_original)(owner, target);
	if (GetCurrentThreadId() == g_main.load(std::memory_order_relaxed)) {
		const UInt32 process = reinterpret_cast<UInt32>(owner);
		const auto walk = d::Walk(Word(process + kList), target, ReadNode);
		g_probe->Record(pc, process, target, walk, result);
	} else {
		g_skipped.fetch_add(1, std::memory_order_relaxed);
	}
	return result;
}

void BeginStep() {
	if (!g_original) {
		return;
	}
	g_main.store(GetCurrentThreadId(), std::memory_order_relaxed);
	LARGE_INTEGER ticks;
	QueryPerformanceCounter(&ticks);
	g_probe->Begin(ticks.QuadPart * 1000ULL / g_frequency, [](auto start, auto end, auto steps, auto pc, const auto& c) {
		d::Report(g_log, start, end, steps, pc, c, g_skipped.load(std::memory_order_relaxed));
	});
}

}  // namespace

void InstallDetectionProbe(const char* iniPath, LogFn log) {
	if (GetPrivateProfileIntA("Probe", "DetectionLookup", 0, iniPath) != 1) {
		InstallDetectionCache(iniPath, log);
		return;
	}
	if (g_probe) {
		return;
	}
	LARGE_INTEGER freq;
	if (!QueryPerformanceFrequency(&freq) || freq.QuadPart <= 0) {
		log("DetectionLookup unavailable: no performance counter");
		return;
	}
	g_frequency = freq.QuadPart;
	g_log = log;
	g_probe = new (std::nothrow) d::Intervals<UInt32>();
	if (!g_probe) {
		log("DetectionLookup unavailable: no storage");
		return;
	}
	if (!AddStepHook(BeginStep, "detection lookup census", log) ||
	    !InstallEntryDetour("HighProcess::GetDetectionState (census)", kLookup, kEntry, sizeof(kEntry),
	                        reinterpret_cast<const void*>(&Lookup), &g_original, log, DetourRole::Shadow)) {
		log("DetectionLookup unavailable: step hook or lookup entry refused");
	}
}

}  // namespace obng::plugin
