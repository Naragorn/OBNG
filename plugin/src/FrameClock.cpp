#include "FrameClock.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

#include "FrameClockLogic.h"
#include "HangWatch.h"
#include "Memory.h"
#include "StepCallLogic.h"

namespace obng::plugin {
namespace {

namespace fc = frame_clock;
namespace sc = step_call;
using engine::time::TimeInfo;

constexpr double kTraceEveryMs = 10'000.0;

using UpdateFn = void(__thiscall*)(TimeInfo* self, UInt32 tick);

LogFn g_log = nullptr;
UInt32 g_update = engine::time::kTimeInfoUpdate;  // or the function another plugin has put in its place
std::int64_t g_ticksPerSecond = 0;
std::int64_t g_previous = 0;
bool g_havePrevious = false;
bool g_precise = false;
bool g_traced = false;
fc::Tick g_tick;
fc::Trace g_trace;

void Measure(UInt32 tick, std::int64_t ticks, float given) {
	g_trace.Add(tick, static_cast<double>(ticks) * 1000.0 / static_cast<double>(g_ticksPerSecond), given);
	if (g_trace.RealMs() < kTraceEveryMs) {
		return;
	}
	char line[900];
	g_trace.Line(line, sizeof(line));
	g_log("Frame clock: %s", line);
	g_trace.Clear();
}

// OBVR and Oblivion Frame Fixes hold the update's entry, behind this call, and
// put the same length there; the update runs through them as ever.
void __fastcall Update(TimeInfo* self, void*, UInt32 tick) {
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	reinterpret_cast<UpdateFn>(g_update)(self, g_precise ? g_tick.Next(tick, now.QuadPart, g_ticksPerSecond) : tick);
	const std::int64_t ticks = now.QuadPart - g_previous;
	if (g_precise && fc::Applies(*self, g_havePrevious)) {
		const float multiplier = *reinterpret_cast<const volatile float*>(static_cast<std::uintptr_t>(engine::time::kTimeMultiplierAddress));
		self->frameSeconds = engine::time::update::FrameSecondsFrom(fc::Milliseconds(ticks, g_ticksPerSecond), multiplier).scaled;
	}
	if (g_traced && g_havePrevious) {
		Measure(tick, ticks, self->frameSeconds);
	}
	g_previous = now.QuadPart;
	g_havePrevious = true;
}

}  // namespace

void InstallFrameClock(const char* iniPath, LogFn log) {
	if (iniPath == nullptr || g_log != nullptr) {
		return;
	}
	g_precise = GetPrivateProfileIntA("Display", "PreciseFrameClock", 1, iniPath) != 0;
	g_traced = GetPrivateProfileIntA("Probe", "FrameClockTrace", 0, iniPath) != 0;
	if (!g_precise && !g_traced) {
		return;
	}
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerSecond = frequency.QuadPart;
	UInt8 site[sc::kSize];
	std::memcpy(site, reinterpret_cast<const void*>(static_cast<std::uintptr_t>(fc::kSite)), sizeof(site));
	const sc::Found found = sc::Read(site, fc::kSite, engine::time::kTimeInfoUpdate);
	if (g_ticksPerSecond <= 0 || found.kind == sc::Kind::kNotACall || !IsExecutable(found.target)) {
		log("Display: PreciseFrameClock off, no call at %08X that OBNG knows", fc::kSite);
		return;
	}
	UInt8 patch[sc::kSize];
	sc::Write(patch, fc::kSite, static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&Update)));
	g_update = found.target;
	g_log = log;
	if (!SafeWrite(fc::kSite, patch, sizeof(patch))) {
		log("Display: PreciseFrameClock off, the call at %08X could not be written", fc::kSite);
		return;
	}
	if (found.kind == sc::Kind::kOthers) {
		char who[MAX_PATH + 16] = "code of no module";
		DescribeCodeAddress(found.target, who, sizeof(who));
		log("Display: another plugin was at the clock's call %08X first (%08X, %s); it is called on", fc::kSite, found.target, who);
	}
	log("Display: PreciseFrameClock %s%s", g_precise ? "on, the frame's length comes from the performance counter" : "off",
	    g_traced ? "; [Probe] FrameClockTrace writes a line every ten seconds" : "");
}

}  // namespace obng::plugin
