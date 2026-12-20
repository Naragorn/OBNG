// A gate at rest can start a sequence between two cell updates. Its first
// sound key belongs to a single time interval, even if the gate stays open.
#include "Check.h"
#include "engine/scene/ReferenceAnimRateLogic.h"

#include <memory>

using namespace obng::engine::scene::reference_anim_rate;

namespace {

void CheckGate(std::uint32_t every, std::uint32_t phase) {
	auto table = std::make_unique<Table>();
	Counts counts;
	const std::uint32_t gate = 0x3000 + 16 * phase;
	const bool atRest = NeedsSequenceUpdates(0, 2);  // Open and Close, neither active
	const bool playing = NeedsSequenceUpdates(8, 2);
	Check(table->Decide(gate, 1, every, counts) == Call::Run, "inspect the gate on arrival");
	table->Found(atRest, counts);

	for (std::uint32_t start : {2u, 105u, 209u, 312u}) {
		// The first update can see [0,0). The next sees [0,dt), the
		// only interval containing the Vilverin gate's key at about 10 us.
		for (std::uint32_t frame = start; frame <= start + 1; ++frame) {
			const Call call = table->Decide(gate, frame, every, counts);
			Check(call == Call::Run, "deliver the first two updates of each activation");
			if (call == Call::Run) {
				table->Found(playing, counts);
			}
		}
		if (table->Decide(gate, start + 99, every, counts) == Call::Run) {
			table->Found(atRest, counts);  // EndSequence clears the active bit again
		}
	}
	Check(counts.skipped == 0, "no lost intervals after an open or a close");
}

}  // namespace

int main() {
	Section("Controller managers with and without sequences");
	Check(!NeedsSequenceUpdates(0, 0) && !NeedsSequenceUpdates(0xF7, 0), "an empty inactive manager can rest");
	Check(NeedsSequenceUpdates(8, 0), "the game still needs to clear the active flag on an empty manager");
	Check(NeedsSequenceUpdates(0, 1), "one dormant sequence can start on the very next frame");

	Section("Open and close across all four player phases and at the longest interval");
	for (std::uint32_t phase = 0; phase < 4; ++phase) {
		CheckGate(4, phase);
	}
	CheckGate(64, 0);
	return Failures();
}
