// Every flow of the hang watch's decision (src/engine/diagnostics/HangWatchLogic.h).

#include "Check.h"
#include "engine/diagnostics/HangWatchLogic.h"

using namespace obng::engine::diagnostics::hang_watch;

int main() {
	Section("Steps keep coming");
	State state;
	Check(!Decide(state, 0, 1000), "the first look starts the clock, no dump");
	Check(!Decide(state, 0, 1000 + kStallMs - 1), "no step yet, but not for long enough");
	Check(!Decide(state, 5, 1000 + kStallMs + 5000), "a step came: the clock starts again");
	Check(!Decide(state, 9, 1000 + 2 * kStallMs + 5000), "steps coming: never a dump");

	Section("Before the first step: the start is no stall");
	State start;
	Decide(start, 0, 0);
	Check(!Decide(start, 0, kStallMs) && !Decide(start, 0, 50 * kStallMs), "count 0 for however long: no dump");
	Check(start.dumps == 0, "none of the run's dumps is used up");
	Check(!Decide(start, 1, 50 * kStallMs + 1) && Decide(start, 1, 51 * kStallMs + 1), "after the first step a stall is one");

	Section("A stall");
	State stall;
	Decide(stall, 100, 0);
	Check(!Decide(stall, 100, kStallMs - 1), "one millisecond short: not yet");
	Check(Decide(stall, 100, kStallMs), "no step for the limit: the dump");
	Check(!Decide(stall, 100, kStallMs + 1000) && !Decide(stall, 100, 10 * kStallMs), "one dump a stall");
	Check(!Decide(stall, 101, 10 * kStallMs + 1), "a step ends the stall");
	Check(!Decide(stall, 101, 11 * kStallMs), "the next stall is timed from that step");
	Check(Decide(stall, 101, 11 * kStallMs + 1), "and gets its own dump");

	Section("A shorter limit, for checking the dump itself");
	State quick;
	Decide(quick, 100, 0, 1000);
	Check(!Decide(quick, 100, 999, 1000) && Decide(quick, 100, 1000, 1000), "the limit given counts");

	Section("At most three dumps a run");
	State many;
	std::uint64_t now = 0, steps = 0;
	unsigned dumps = 0;
	for (int i = 0; i < 6; ++i) {
		Decide(many, ++steps, now);
		now += kStallMs;
		dumps += Decide(many, steps, now) ? 1 : 0;
		now += 1;
	}
	Check(dumps == kMaxDumps && many.dumps == kMaxDumps, "the fourth stall and later are not written");

	Section("A stack word worth writing");
	Check(!InExeCode(0) && !InExeCode(0x00400FFF) && InExeCode(0x00401000) && InExeCode(0x005515E2) && InExeCode(0x00A27FFF) && !InExeCode(0x00A28000)
	          && !InExeCode(0x00B39C00),
	      "the game's code section, not its data");

	Section("The hitch watch: when the main thread is read");
	Check(!SampleNow(0, 50.0, 18, 0), "not before the first step");
	Check(!SampleNow(7, 50.0, 0, 0), "not with the threshold off");
	Check(!SampleNow(7, 17.9, 18, 0) && SampleNow(7, 18.0, 18, 0) && SampleNow(7, 300.0, 18, kHitchSamples - 1), "from the threshold on");
	Check(!SampleNow(7, 300.0, 18, kHitchSamples), "not once the step's samples are full");

	Section("The hitch watch: a stack word's first look");
	const std::uint32_t esp = 0x0018F000;
	Check(MayBeCode(0x005515E2, esp), "the game's code");
	Check(!MayBeCode(0, esp) && !MayBeCode(0x00001234, esp) && !MayBeCode(0x00A30000, esp), "small numbers and the game's data are not");
	Check(!MayBeCode(0x0018F123, esp) && !MayBeCode(0x00190000, esp), "the stack's own pointers are not");
	Check(MayBeCode(0x7BEF1234, esp) && MayBeCode(0x10012345, esp), "another module's address may be");
	const std::uint32_t highEsp = 0x7FFD0000;
	Check(!MayBeCode(0x7FFD1000, highEsp) && MayBeCode(0x7BEF1234, highEsp) && MayBeCode(0x00401000, highEsp), "a stack high in memory");
	return Failures();
}
