#include "FrameLimit.h"

#include <windows.h>
#include <timeapi.h>

#include <cstdint>

#include "FrameLimitLogic.h"
#include "StepHooks.h"

#pragma comment(lib, "winmm.lib")  // timeBeginPeriod, for Windows without the high-resolution timer

namespace obng::plugin {
namespace {

namespace fl = frame_limit;

constexpr DWORD kHighResolutionTimer = 0x00000002;  // CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, Windows 10 1803 and later
constexpr std::int64_t kTimerUnitsPerSecond = 10'000'000;

LogFn g_log = nullptr;
HANDLE g_timer = nullptr;
std::int64_t g_ticksPerSecond = 0;
std::int64_t g_margin = 0;
std::int64_t g_nextLook = 0;
fl::Beat g_beat;
bool g_headset = false;
bool g_headsetSaid = false;

std::int64_t Now() {
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	return now.QuadPart;
}

void SleepFor(std::int64_t ticks) {
	if (g_timer != nullptr) {
		LARGE_INTEGER due;
		due.QuadPart = -(ticks * kTimerUnitsPerSecond / g_ticksPerSecond);
		if (due.QuadPart != 0 && SetWaitableTimer(g_timer, &due, 0, nullptr, nullptr, FALSE)) {
			WaitForSingleObject(g_timer, INFINITE);
		}
		return;
	}
	const DWORD ms = static_cast<DWORD>(ticks * 1000 / g_ticksPerSecond);
	if (ms != 0) {
		Sleep(ms);
	}
}

// OBVR loads OpenVR when it starts the headset and frees it when there is none
// (read in its OpenVRBackend.cpp). Looked at once a second.
bool HeadsetInUse(std::int64_t now) {
	if (now >= g_nextLook) {
		g_nextLook = now + g_ticksPerSecond;
		g_headset = GetModuleHandleA("openvr_api.dll") != nullptr;
		if (g_headset && !g_headsetSaid) {
			g_headsetSaid = true;
			g_log("Display: FrameLimit stands aside, a headset is in use");
		}
	}
	return g_headset;
}

void Wait() {
	std::int64_t now = Now();
	if (HeadsetInUse(now)) {
		g_beat.Reset();
		return;
	}
	const std::int64_t begin = g_beat.Begin(now);
	const std::int64_t sleep = fl::SleepTicks(begin - now, g_margin);
	if (sleep != 0) {
		SleepFor(sleep);
		now = Now();
	}
	while (now < begin) {
		YieldProcessor();
		now = Now();
	}
}

}  // namespace

void InstallFrameLimit(const char* iniPath, LogFn log) {
	if (iniPath == nullptr || g_log != nullptr) {
		return;
	}
	char text[64] = {};
	GetPrivateProfileStringA("Display", "FrameLimit", "0", text, sizeof(text), iniPath);
	const fl::Setting setting = fl::Parse(text);
	if (setting.kind == fl::Kind::kOff) {
		return;
	}
	if (setting.kind == fl::Kind::kNotALimit) {
		log("Display: FrameLimit off, \"%s\" is not a number from %.0f to %.0f", text, fl::kLowest, fl::kHighest);
		return;
	}
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerSecond = frequency.QuadPart;
	g_beat = fl::Beat(fl::Period(g_ticksPerSecond, setting.framesPerSecond));
	g_log = log;
	if (!SetStepPacer(&Wait, "the frame limit", log)) {
		log("Display: FrameLimit off, no place at the update step");
		return;
	}
	g_timer = CreateWaitableTimerExW(nullptr, nullptr, kHighResolutionTimer, TIMER_ALL_ACCESS);
	if (g_timer == nullptr) {
		timeBeginPeriod(1);  // Sleep then wakes within about 2 ms
	}
	g_margin = g_ticksPerSecond / (g_timer != nullptr ? 1000 : 500);
	log("Display: FrameLimit, at most %.4g frames a second (%s)", setting.framesPerSecond, g_timer != nullptr ? "high-resolution timer" : "Sleep");
}

}  // namespace obng::plugin
