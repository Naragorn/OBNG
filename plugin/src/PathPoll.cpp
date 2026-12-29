#include "PathPoll.h"

#include <atomic>
#include <windows.h>

#include "DeferredSleep.h"
#include "NativeCachePatch.h"
#include "PathBuilderPort.h"

namespace obng::plugin {
namespace {
namespace pb = path_builder;
namespace pp = engine::path_poll;
using H = pp::Handle;

LogFn g_log{};
std::atomic<UInt64> g_ready{}, g_ticks{}, g_max{};

struct MeasuredPort : pb::Port {
	void Update(H manager) const {
		LARGE_INTEGER begin, end;
		QueryPerformanceCounter(&begin);
		Port::Update(manager);
		QueryPerformanceCounter(&end);
		const auto ticks = static_cast<UInt64>(end.QuadPart - begin.QuadPart);
		g_ticks += ticks;
		for (auto peak = g_max.load(); ticks > peak && !g_max.compare_exchange_weak(peak, ticks);) {}
	}
};

template <bool Advance, bool Measure>
void __fastcall High(void* process, void*, H delta, H sleeping) {
	const H id = reinterpret_cast<H>(process);
	if constexpr (Measure) {
		MeasuredPort port;
		if (pp::HighThenPoll(port, id, delta, sleeping, Advance) != pp::Result::Skipped) ++g_ready;
	} else {
		pb::Port port;
		pp::HighThenPoll(port, id, delta, sleeping, Advance);
	}
}
}  // namespace

void InstallPathPoll(const char* iniPath, LogFn log) {
	if (!iniPath || !log) return;
	const auto mode = GetPrivateProfileIntA("Route", "PathPoll", 0, iniPath);
	if (!mode) return;
	if (mode > 2 || !ClearsDeferredSleep() || !pb::Compatible(Verify)) {
		log("PathPoll: expected mode 1/2, active DeferredSleep=2 and unmodified process and builder sites, off");
		return;
	}
	const bool measure = mode == 1 || GetPrivateProfileIntA("Probe", "PathQueue", 0, iniPath) == 1;
	auto* const turn = mode == 1 ? &High<false, true> : measure ? &High<true, true> : &High<true, false>;
	const native::Call calls[] = {{pb::kHighSite, pb::kHigh, reinterpret_cast<const void*>(turn)}};
	if (!native::InstallCalls(calls)) {
		log("PathPoll: high-list call declined, off");
		return;
	}
	if (measure) g_log = log;
	log("PathPoll: %s after 0x00678677", mode == 1 ? "counting ready work" : "one ready handoff");
}

void LogPathPollSummary() {
	if (g_log) g_log("PathPoll: %llu ready since start, %llu ticks max %llu", g_ready.load(), g_ticks.load(), g_max.load());
}

}  // namespace obng::plugin
