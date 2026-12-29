#include "engine/diagnostics/PathQueueLogic.h"

#include <cstdio>

namespace {
using namespace obng::engine::path_queue;
int failed = 0;
constexpr Destination cell{1, 0, 0x80000000u, 3, 4};
constexpr Destination world{0, 1, 0x80000000u, 3, 4};

void Expect(bool ok, const char* message) {
	if (!ok) {
		std::printf("FAIL %s\n", message);
		++failed;
	}
}

void Polls() {
	Observer<> probe;
	probe.Cut(1);
	probe.Request(1, 7, cell, true, 10, 4);
	probe.Check(1, 7, false, true, 19, 3);
	auto a = probe.Cut(21);
	Expect(a.from == 1 && a.until == 21 && a.requests.calls == 1 && a.immediate == 1, "first window");
	Expect(a.pending == 1 && !a.success && !a.failure && !a.waitSuccess.calls, "pending ignores success value");
	probe.Request(1, 7, cell, false, 25, 2);
	probe.Check(1, 7, true, false, 30, 2);
	probe.Request(1, 7, cell, false, 50, 1);
	probe.Check(1, 7, true, true, 75, 4);
	probe.Request(1, 7, cell, false, 76, 1);
	auto b = probe.Cut(80);
	Expect(b.from == 21 && b.until == 80 && !b.pending && b.requests.calls == 3, "new window");
	Expect(b.sameWaiting == 1 && b.sameFailure == 1 && b.sameSuccess == 1 && !b.changed, "distinguish repeats");
	Expect(b.waitFailure.calls == 1 && b.waitFailure.ticks == 20 && b.failure == 1, "repeat keeps start");
	Expect(b.waitSuccess.calls == 1 && b.waitSuccess.ticks == 25 && b.success == 1, "fresh clock after failure");
	Expect(b.checks.calls == 2 && b.checks.ticks == 6 && b.checks.peak == 4, "check timer");
}

void Replacement() {
	Observer<> probe;
	probe.Request(1, 8, cell, false, 10, 1);
	probe.Request(1, 8, world, false, 20, 1);
	auto changed = world;
	changed.x = 0;
	probe.Request(1, 8, changed, false, 30, 1);
	probe.Check(1, 8, true, true, 29, 1);
	probe.Check(1, 8, true, true, 35, 1);
	probe.Check(1, 8, true, true, 36, 1);
	probe.Remove(1, 8, 2);
	probe.Request(1, 8, changed, false, 40, 1);
	probe.Remove(1, 8, 1);
	probe.Check(1, 8, true, true, 45, 1);
	auto a = probe.Cut(50);
	Expect(a.changed == 2 && !a.sameWaiting && !a.sameSuccess, "destination space and sign bits, actor reuse");
	Expect(a.cancelled == 1 && a.removes.calls == 2 && a.unmatched == 3, "cancel, removal and stale check");
	Expect(a.waitSuccess.calls == 1 && a.waitSuccess.ticks == 5, "no negative wait or duplicate answer");
}

void CapacityAndOwnership() {
	Observer<2, 2> probe;
	probe.Request(1, 5, cell, false, 1, 0);
	probe.Request(2, 5, world, false, 2, 0);
	probe.Request(3, 5, world, false, 3, 0);
	probe.Check(3, 5, true, true, 4, 0);
	probe.Check(2, 5, true, false, 5, 0);
	probe.Request(3, 5, world, false, 6, 0);
	probe.Check(1, 5, true, true, 7, 0);
	probe.Remove(1, 5, 0);
	probe.Check(3, 5, true, true, 8, 0);
	auto a = probe.Cut(9);
	Expect(a.lost == 2 && a.unmatched == 1, "reported full table and completed eviction");
	Expect(a.waitFailure.ticks == 3 && a.waitSuccess.ticks == 8, "protected pending requests across builders");
	probe.Request(1, 0, cell, false, 10, 1);
	probe.Request(0, 1, cell, false, 11, 1);
	probe.Request(1, 1, {}, false, 12, 1);
	Expect(probe.Cut(13).ignored == 3, "invalid actor, builder or space");
}

void Depth() {
	Observer<> probe;
	probe.Update(1, 2, true, 4);
	probe.Update(3, 0, false, 2);
	probe.Update(0, 0, false, 1);
	probe.Build(11);
	auto a = probe.Cut(20);
	Expect(a.updates.calls == 3 && a.updates.ticks == 7 && a.updates.peak == 4, "update timer");
	Expect(a.peakDepth == 3 && a.high == 4 && a.ordinary == 2, "depth includes current once");
	Expect(a.idleWithQueue == 1 && a.inFlight == 1 && a.inlineBuilds.peak == 11, "idle gap and synchronous work");
	probe.Update(UINT32_MAX, UINT32_MAX, false, 3);
	Expect(probe.Cut(30).peakDepth == Tick{UINT32_MAX} * 2, "keep full depth");
}
}  // namespace

int main() {
	Polls();
	Replacement();
	CapacityAndOwnership();
	Depth();
	std::puts(failed ? "PathQueueLogicTest: FAIL" : "PathQueueLogicTest: PASS");
	return failed != 0;
}
