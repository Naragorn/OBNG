// The kept cells of [Route] LightAttachSpread (src/engine/world/LightAttachSpreadLogic.h).
#include "Check.h"
#include "engine/world/LightAttachSpreadLogic.h"

using namespace obng::engine::world::light_attach_spread;

int main() {
	Section("The row");
	Queue q;
	Kept k;
	Check(!q.Next(k) && q.Waiting() == 0, "empty: nothing to take");
	Check(q.Keep({0x100, 1, 9}) && q.Keep({0x200, 2, 9}) && q.Keep({0x300, 3, 9}) && q.Waiting() == 3, "three cells kept");
	Check(q.Keep({0x200, 22, 9}) && q.Waiting() == 3, "a cell kept already keeps its place");
	Check(q.Next(k) && k.cell == 0x100 && k.formId == 1, "the oldest first");
	Check(q.Remove(0x300) && !q.Remove(0x300) && q.Waiting() == 1, "a detached cell is taken out, once");
	Check(q.Next(k) && k.cell == 0x200 && k.formId == 22 && q.Waiting() == 0, "the one kept again has the newer form id");
	bool room = true;
	for (std::uint32_t i = 0; i < kMostKept; ++i) {
		room = room && q.Keep({0x1000 + i, i, 9});
	}
	Check(room && !q.Keep({0x9000, 1, 9}) && q.Keep({0x1000, 5, 9}), "full: a new cell has no room, a kept one is still found");
	Check(q.Remove(0x1000 + 5) && q.Keep({0x9000, 1, 9}), "a place freed is given again");
	std::uint32_t last = 0, taken = 0;
	bool order = true;
	while (q.Next(k)) {
		order = order && (taken == 0 || k.cell > last || k.cell == 0x9000);
		last = k.cell;
		++taken;
	}
	Check(order && taken == kMostKept && k.cell == 0x9000, "all taken in the order kept, the late one last");

	Section("When they may run");
	Check(!MayRun(0, false, 0) && !MayRun(1, false, 0) && MayRun(2, false, 0), "not in the move's frame nor the one after");
	Check(!MayRun(5, true, 0) && !MayRun(5, true, kMostFramesWaitingForMove - 1), "not while a move is near");
	Check(MayRun(5, true, kMostFramesWaitingForMove), "...but not for ever");
	Check(StateAttachingOrAttached(5) && StateAttachingOrAttached(6) && !StateAttachingOrAttached(4) && !StateAttachingOrAttached(3)
	          && !StateAttachingOrAttached(0),
	      "the states of a cell in the grid");
	return Failures();
}
