#include "PathQueueProbe.h"

#include <atomic>
#include <cstddef>
#include <cstring>
#include <windows.h>

#include "Memory.h"
#include "StepHooks.h"
#include "engine/diagnostics/PathQueueLogic.h"

namespace obng::plugin {
namespace {
namespace pq = engine::path_queue;
using pq::Handle;
using pq::Tick;
static_assert(sizeof(void*) == sizeof(Handle));

// 1.2.416 instructions and PathBuilder.cpp PC1.2.1. The actor is the
// first stack argument of the request, poll and removal. Ret 1C / 8 / 4.
constexpr UInt32 kRequest = 0x006836E0, kCheck = 0x00682820, kRemove = 0x006826D0;
constexpr UInt32 kBuild = 0x00682450, kUpdate = 0x00683420;
constexpr UInt8 kRequestEntry[] = {0x6A, 0xFF, 0x68, 0x5B, 0xFB, 0x9A, 0};
constexpr UInt8 kCheckEntry[] = {0x53, 0x55, 0x57, 0x8B, 0x7C, 0x24, 0x10};
constexpr UInt8 kRemoveEntry[] = {0x53, 0x8B, 0x5C, 0x24, 0x08};
constexpr UInt8 kBuildEntry[] = {0x6A, 0xFF, 0x68, 0xDB, 0xFA, 0x9A, 0};
constexpr UInt8 kUpdateEntry[] = {0x56, 0x8B, 0xF1, 0xB9, 0, 0xC0, 0xB3, 0};
constexpr UInt8 kCurrentTest[] = {0x83, 0x7E, 0x40, 0};

// 0x00682ACA sums these two counts. PathBuilder.h has maps at +10/+20
// and a current path at +40, also tested at 0x0068342D. Never follow it.
struct Queues {
	UInt8 prefix[0x1C];
	Handle high, pad[3], regular, skip[4], current;
};
static_assert(offsetof(Queues, high) == 0x1C && offsetof(Queues, regular) == 0x2C);
static_assert(offsetof(Queues, current) == 0x40 && sizeof(Queues) == 0x44);

using RequestFn = void(__thiscall*)(void*, Handle, Handle, Handle, Handle, Handle, Handle, Handle);
using CheckFn = bool(__thiscall*)(void*, Handle, UInt8*);
using ActorFn = void(__thiscall*)(void*, Handle);
using UpdateFn = void(__thiscall*)(void*);
RequestFn g_request{};
CheckFn g_check{};
ActorFn g_remove{}, g_build{};
UpdateFn g_update{};
LogFn g_log{};
std::atomic<DWORD> g_main{};
std::atomic<Tick> g_other{}, g_workers{}, g_elapsed{}, g_longest{};

pq::Observer<> g_tracker;
enum class State { Start, Requested, Ready, Reading };
std::atomic<State> g_state{State::Start};
pq::Window g_window;
pq::Time g_background;
Tick g_elsewhere{};

Tick Now() {
	LARGE_INTEGER value;
	QueryPerformanceCounter(&value);
	return static_cast<Tick>(value.QuadPart);
}

bool Main() { return GetCurrentThreadId() == g_main.load(std::memory_order_relaxed); }

void BeforeStep() {
	// A single producer. Publish at most one snapshot per summary request.
	const auto thread = GetCurrentThreadId();
	DWORD owner = g_main.load(std::memory_order_relaxed);
	if (!owner) {
		if (!g_main.compare_exchange_strong(owner, thread)) return;
		g_tracker.Cut(Now());
		return;
	}
	if (thread != owner || g_state.load(std::memory_order_acquire) != State::Requested) return;
	g_window = g_tracker.Cut(Now());
	g_background = {g_workers.load(), g_elapsed.load(), g_longest.load()};
	g_elsewhere = g_other.load();
	g_state.store(State::Ready, std::memory_order_release);
}

void __fastcall Request(void* self, void*, Handle actor, Handle cell, Handle world,
                        Handle x, Handle y, Handle z, Handle immediate) {
	const auto start = Now();
	g_request(self, actor, cell, world, x, y, z, immediate);
	if (!Main()) { ++g_other; return; }
	g_tracker.Request(reinterpret_cast<Handle>(self), actor, {cell, world, x, y, z},
	                  (immediate & 0xFFu) != 0, start, Now() - start);
}

bool __fastcall Check(void* self, void*, Handle actor, UInt8* success) {
	const auto start = Now();
	const bool ready = g_check(self, actor, success);
	// The output is unset until the completed map supplied a result (0x006828C3).
	if (Main()) {
		const auto end = Now();
		g_tracker.Check(reinterpret_cast<Handle>(self), actor, ready, ready && success && *success, end, end - start);
	} else ++g_other;
	return ready;
}

void __fastcall Remove(void* self, void*, Handle actor) {
	const auto start = Now();
	g_remove(self, actor);
	if (Main()) g_tracker.Remove(reinterpret_cast<Handle>(self), actor, Now() - start);
	else ++g_other;
}

void __fastcall Build(void* self, void*, Handle path) {
	const auto start = Now();
	g_build(self, path);
	const auto elapsed = Now() - start;
	if (Main()) {
		g_tracker.Build(elapsed);
		return;
	}
	++g_workers;
	g_elapsed += elapsed;
	for (Tick peak = g_longest.load(); peak < elapsed && !g_longest.compare_exchange_weak(peak, elapsed);) {}
}

void __fastcall Update(void* self, void*) {
	const auto start = Now();
	g_update(self);
	if (!Main()) { ++g_other; return; }
	const auto elapsed = Now() - start;
	const auto* const base = static_cast<const UInt8*>(self);
	Handle high, regular, current;
	std::memcpy(&high, base + offsetof(Queues, high), sizeof(high));
	std::memcpy(&regular, base + offsetof(Queues, regular), sizeof(regular));
	std::memcpy(&current, base + offsetof(Queues, current), sizeof(current));
	g_tracker.Update(high, regular, current != 0, elapsed);
}

template <std::size_t N, class Fn, class Call>
bool Hook(UInt32 address, const UInt8 (&entry)[N], const char* name, Fn probe, Call& original, LogFn log) {
	return InstallEntryDetour(name, address, entry, N, reinterpret_cast<const void*>(probe),
	                          reinterpret_cast<void**>(&original), log);
}
}  // namespace

void InstallPathQueueProbe(const char* iniPath, LogFn log) {
	if (!iniPath || !log || GetPrivateProfileIntA("Probe", "PathQueue", 0, iniPath) != 1) return;
	if (!Verify(kRequest, kRequestEntry, sizeof(kRequestEntry)) || !Verify(kCheck, kCheckEntry, sizeof(kCheckEntry)) ||
	    !Verify(kRemove, kRemoveEntry, sizeof(kRemoveEntry)) || !Verify(kBuild, kBuildEntry, sizeof(kBuildEntry)) ||
	    !Verify(kUpdate, kUpdateEntry, sizeof(kUpdateEntry)) || !Verify(kUpdate + 13, kCurrentTest, sizeof(kCurrentTest))) {
		log("PathQueue: changed path builder, off");
		return;
	}
	if (!AddStepHook(&BeforeStep, "path queue observation", log) ||
	    !Hook(kRequest, kRequestEntry, "PathBuilder::BuildPathForActor 0x006836E0", &Request, g_request, log) ||
	    !Hook(kCheck, kCheckEntry, "PathBuilder::CheckPathForActor 0x00682820", &Check, g_check, log) ||
	    !Hook(kRemove, kRemoveEntry, "PathBuilder::RemovePathForActor 0x006826D0", &Remove, g_remove, log) ||
	    !Hook(kBuild, kBuildEntry, "PathBuilder::BuildThePath 0x00682450", &Build, g_build, log) ||
	    !Hook(kUpdate, kUpdateEntry, "PathBuilder::UpdateBackgroundPathing 0x00683420", &Update, g_update, log)) {
		log("PathQueue: incomplete installation, earlier probes may remain, no results");
		return;
	}
	LARGE_INTEGER rate;
	QueryPerformanceFrequency(&rate);
	g_log = log;
	log("PathQueue: enabled at %lld ticks per second", rate.QuadPart);
}

void LogPathQueueSummary() {
	if (!g_log) return;
	State expected = State::Ready;
	if (!g_state.compare_exchange_strong(expected, State::Reading, std::memory_order_acquire)) {
		if (expected == State::Start) g_state.compare_exchange_strong(expected, State::Requested);
		return;
	}
	const auto w = g_window;
	const auto worker = g_background;
	const auto other = g_elsewhere;
	g_state.store(State::Requested, std::memory_order_release);
	g_log("PathQueue: %llu..%llu requests %llu immediate %llu ignored %llu repeatWaiting %llu repeatSuccess %llu repeatFailure %llu changed %llu",
	      w.from, w.until, w.requests.calls, w.immediate, w.ignored, w.sameWaiting, w.sameSuccess, w.sameFailure, w.changed);
	g_log("PathQueue: pending %llu success %llu failure %llu cancelled %llu unmatched %llu lost %llu",
	      w.pending, w.success, w.failure, w.cancelled, w.unmatched, w.lost);
	g_log("PathQueue: samples %llu sumHigh %llu sumRegular %llu maxDepth %llu inFlight %llu idleWithQueue %llu",
	      w.updates.calls, w.high, w.ordinary, w.peakDepth, w.inFlight, w.idleWithQueue);
	const auto time = [](const char* name, pq::Time measured) {
		g_log("PathQueue: %s %llu calls %llu ticks max %llu", name, measured.calls, measured.ticks, measured.peak);
	};
	time("request", w.requests);
	time("check", w.checks);
	time("remove", w.removes);
	time("update", w.updates);
	time("inline", w.inlineBuilds);
	time("toSuccess", w.waitSuccess);
	time("toFailure", w.waitFailure);
	g_log("PathQueue: offThreadTotals %llu builds %llu ticks max %llu other %llu",
	      worker.calls, worker.ticks, worker.peak, other);
}

}  // namespace obng::plugin
