// In play or in a load, by the update steps' rhythm (src/engine/loading/PlayGateLogic.h).
#include "Check.h"
#include "engine/loading/PlayGateLogic.h"

using namespace obng::engine::loading::play_gate;

int main() {
	Section("Play begins after two seconds of steps in rhythm");
	Gate gate;
	Check(!gate.InPlay(0.0), "nothing seen: not play");
	double ms = 1000.0;
	for (std::uint32_t i = 0; i < kStepsToPlay; ++i, ms += 11.1) {
		gate.Step(ms);
	}
	Check(!gate.InPlay(ms), "the first step counts none: one short");
	gate.Step(ms);
	Check(gate.InPlay(ms + 5.0), "enough steps: play");

	Section("A long step is a load");
	Check(gate.InPlay(ms + kLongestStepMs) && !gate.InPlay(ms + kLongestStepMs + 1.0), "the running step grown long: not play");
	gate.Step(ms + 4000.0);
	Check(!gate.InPlay(ms + 4001.0), "the step after a load starts the count again");
	ms += 4000.0;
	for (std::uint32_t i = 0; i < kStepsToPlay; ++i) {
		ms += 22.2;
		gate.Step(ms);
	}
	Check(gate.InPlay(ms + 30.0), "play again after as many steps, long frames of play among them");
	gate.Step(ms - 50.0);
	Check(!gate.InPlay(ms), "a clock that ran backwards: the count starts again");
	return Failures();
}
