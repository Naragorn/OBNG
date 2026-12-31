// Every flow of the hang watch's decision (src/engine/diagnostics/HangWatchLogic.h).

#include "Check.h"
#include "engine/diagnostics/HangWatchLogic.h"

using namespace obng::engine::diagnostics::hang_watch;

namespace {

// A stall of `lengthMs` at `place`, looked at every second as the watch does; what was written for it, and when.
struct Told {
	Entry entry = Entry::None;
	unsigned entries = 0;
	std::uint64_t atMs = 0;
	bool wentOn = false;
};

struct Game {
	State state;
	std::uint64_t now = 0, steps = 0;

	Told Stall(Place place, std::uint64_t lengthMs) {
		Told told;
		See(state, ++steps, now);
		for (std::uint64_t at = 1000; at <= lengthMs; at += 1000) {
			if (See(state, steps, now + at) != Seen::Stands) {
				continue;
			}
			const Entry entry = Take(state, now + at, place);
			if (entry != Entry::None) {
				told.entry = entry;
				told.atMs = at;
				++told.entries;
			}
		}
		now += lengthMs + 500;
		told.wentOn = See(state, ++steps, now) == Seen::WentOn;
		return told;
	}
};

bool Written(const Told& told, Entry entry, std::uint64_t atMs) {
	return told.entry == entry && told.entries == 1 && told.atMs == atMs && told.wentOn;
}

bool Silent(const Told& told) {
	return told.entry == Entry::None && told.entries == 0 && !told.wentOn;
}

}  // namespace

int main() {
	Section("Steps keep coming");
	State state;
	Check(See(state, 0, 1000) == Seen::Fine, "the first look starts the clock");
	Check(See(state, 0, 1000 + kStallMs - 1) == Seen::Fine, "no step yet, but not for long enough");
	Check(See(state, 5, 1000 + kStallMs + 5000) == Seen::Fine, "a step came: the clock starts again");
	Check(See(state, 9, 1000 + 2 * kStallMs + 5000) == Seen::Fine, "steps coming: never a stall");

	Section("Before the first step: the start is no stall");
	State start;
	See(start, 0, 0);
	Check(See(start, 0, kStallMs) == Seen::Fine && See(start, 0, 50 * kStallMs) == Seen::Fine, "count 0 for however long");
	Check(See(start, 1, 50 * kStallMs + 1) == Seen::Fine && See(start, 1, 51 * kStallMs + 1) == Seen::Stands, "after the first step a stall is one");

	Section("A freeze");
	State stall;
	See(stall, 100, 0);
	Check(See(stall, 100, kStallMs - 1) == Seen::Fine, "one millisecond short: not yet");
	Check(See(stall, 100, kStallMs) == Seen::Stands && Take(stall, kStallMs, Place::Playing) == Entry::Freeze, "no step for the limit: the entry");
	Check(See(stall, 100, kStallMs + 1000) == Seen::Fine && See(stall, 100, 10 * kStallMs) == Seen::Fine, "one entry a stall");
	Check(See(stall, 101, 10 * kStallMs + 1) == Seen::WentOn && stall.lastedMs == 10 * kStallMs + 1, "a step ends it, and says how long it was");
	Check(See(stall, 102, 10 * kStallMs + 2) == Seen::Fine, "said once");
	Check(See(stall, 102, 11 * kStallMs + 1) == Seen::Fine && See(stall, 102, 11 * kStallMs + 2) == Seen::Stands, "the next stall is timed from that step");

	Section("A shorter limit, for checking the watch itself");
	State quick;
	See(quick, 100, 0, 1000);
	Check(See(quick, 100, 999, 1000) == Seen::Fine && See(quick, 100, 1000, 1000) == Seen::Stands, "the limit given counts");

	Section("At most three freezes a run");
	Game many;
	for (unsigned i = 0; i < kMaxDumps; ++i) {
		Check(Written(many.Stall(Place::Playing, 12000), Entry::Freeze, 10000), "a freeze with an entry left is written after ten seconds");
	}
	Check(Silent(many.Stall(Place::Playing, 12000)) && Silent(many.Stall(Place::Playing, 90000)), "the fourth and later are not, however long");
	Check(Written(many.Stall(Place::Loading, 12000), Entry::Load, 10000), "the loads' entries are still there");

	Section("Loading screens leave the freezes their entries (a player's log of 2026-12-22)");
	Game loads;
	for (unsigned i = 0; i < kMaxDumps; ++i) {
		Check(Written(loads.Stall(Place::Loading, 14000), Entry::Load, 10000), "a slow load with an entry left is written after ten seconds");
	}
	Check(Silent(loads.Stall(Place::Loading, 14000)) && Silent(loads.Stall(Place::Loading, 59000)), "the next slow loads are not");
	for (unsigned i = 0; i < kMaxDumps; ++i) {
		Check(Written(loads.Stall(Place::Playing, 12000), Entry::Freeze, 10000), "all three freezes after them are");
	}

	Section("A loading screen that hangs is written after three slow ones too");
	for (unsigned i = 0; i < kMaxDumps; ++i) {
		Check(Written(loads.Stall(Place::Loading, 75000), Entry::Load, 60000), "after a minute");
	}
	Check(Silent(loads.Stall(Place::Loading, 300000)), "at most three of them");
	Game longFirst;
	Check(Written(longFirst.Stall(Place::Loading, 300000), Entry::Load, 10000), "a hang with entries left does not wait the minute, and has one entry");

	Section("The game behind another window");
	Game away;
	Check(Silent(away.Stall(Place::Paused, 3600000)), "an hour in another program: nothing");
	Check(away.state.freezes == 0 && away.state.loads == 0, "and none of the entries used up");
	Check(Written(away.Stall(Place::Playing, 12000), Entry::Freeze, 10000), "a freeze afterwards is written");
	State back;
	See(back, 7, 0);
	Check(See(back, 7, 30000) == Seen::Stands && Take(back, 30000, Place::Paused) == Entry::None, "paused at the look");
	Check(See(back, 7, 39999) == Seen::Fine && See(back, 7, 40000) == Seen::Stands && Take(back, 40000, Place::Playing) == Entry::Freeze,
	      "frozen on the way back, before a step: timed from the last look at the pause");

	Section("Where the game stands");
	Check(PlaceOf(false, false) == Place::Playing && PlaceOf(false, true) == Place::Loading, "in play, in a loading screen");
	Check(PlaceOf(true, false) == Place::Paused && PlaceOf(true, true) == Place::Paused, "paused, with the loading menu still up too");

	Section("The main loop's pause on the stack");
	const std::uint32_t paused[] = {0x7B012345, 0x0018FDC0, kPauseReturn, kPauseMs, 0x00000001};
	const std::uint32_t inStep[] = {0x7B012345, 0x0040D8A0, kPauseReturn, 0x0040F275, 0x00000001};
	const std::uint32_t deviceLost[] = {0x7B012345, 0x0018FDC0, 0x0040F268, kPauseMs};
	Check(InLoopPause(paused, 5), "the return address of the loop's Sleep with its 50");
	Check(!InLoopPause(inStep, 5), "inside an update step the 50 is written over");
	Check(!InLoopPause(deviceLost, 4), "the wait for a lost graphics device is not the pause");
	Check(!InLoopPause(paused, 3) && !InLoopPause(paused, 0), "never past the words read");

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
