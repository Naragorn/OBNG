// [Route] CellEvictSplit (plugin/src/CellEvictSplitLogic.h): the modes from the INI, which references count as actors
// to split, the split's steps under the per-step budget (the refusal under two actors, the step limit, the budget's
// edge, a single long actor), the eviction's parts, the totals, the lookup watch over frames, the callers' table, the
// kept evictions and the log lines.

#include "CellEvictSplitLogic.h"
#include "Check.h"

#include <cstring>
#include <string>

namespace ces = obng::plugin::cell_evict_split;

namespace {

bool Has(const char* text, const char* part) {
	return std::strstr(text, part) != nullptr;
}

ces::Eviction MakeEviction(std::int32_t x, std::int32_t y, std::uint32_t unloadUs, std::uint32_t actors, std::uint32_t actorsUs, ces::Plan plan) {
	ces::Eviction e;
	e.x = x;
	e.y = y;
	e.unloadUs = unloadUs;
	e.tempUs = 100;
	e.loopUs = actorsUs + 900;
	e.processUs = 400;
	e.actors = actors;
	e.actorsUs = actorsUs;
	e.longestActorUs = actors != 0 ? actorsUs / actors + 50 : 0;
	e.plan = plan;
	return e;
}

void Modes() {
	Section("The modes from the INI");
	Check(ces::ModeOf(0) == ces::Mode::kOff && ces::ModeOf(-1) == ces::Mode::kOff && ces::ModeOf(4) == ces::Mode::kOff, "0, -1, 4: off");
	Check(ces::ModeOf(1) == ces::Mode::kObserve, "1: observe");
	Check(ces::ModeOf(2) == ces::Mode::kSplit, "2: the split");
	Check(ces::ModeOf(3) == ces::Mode::kSplitAll, "3: the split of every reference");
	Check(std::string(ces::ModeName(ces::Mode::kOff)) == "off" && std::string(ces::ModeName(ces::Mode::kObserve)) == "observe" &&
	          std::string(ces::ModeName(ces::Mode::kSplit)) == "split",
	      "the names");

	Section("Which eviction the split takes over");
	ces::Arrival a{true, true, 11, 2, 0};
	Check(ces::TakeOver(a), "the main thread's, an exterior cell, a step just before, two actors with 3D, room");
	a.eligibleActors = 1;
	Check(!ces::TakeOver(a), "one actor: the game's own");
	a = ces::Arrival{false, true, 11, 5, 0};
	Check(!ces::TakeOver(a), "another thread's");
	a = ces::Arrival{true, false, 11, 5, 0};
	Check(!ces::TakeOver(a), "an interior");
	a = ces::Arrival{true, true, ces::kStepGapMs, 5, 0};
	Check(!ces::TakeOver(a), "no update step for a while (a loading screen)");
	a = ces::Arrival{true, true, 11, 5, ces::kMaxHeld};
	Check(!ces::TakeOver(a), "the list is full");
	a.held = ces::kMaxHeld - 1;
	Check(ces::TakeOver(a), "the last place");

	Section("A step's budget and a held cell's end");
	Check(ces::MayStartActor(0) && ces::MayStartActor(ces::kStepBudgetUs - 1) && !ces::MayStartActor(ces::kStepBudgetUs), "an actor starts only under the budget");
	Check(ces::FinishNow(0, 1), "no actor with 3D left: the game's unload");
	Check(!ces::FinishNow(3, 1) && !ces::FinishNow(1, ces::kMaxSteps - 2), "actors left and frames left: hold");
	Check(ces::FinishNow(3, ces::kMaxSteps - 1), "the last frame takes what is left");

	Section("The split's summary line");
	ces::SplitCounts counts;
	counts.evictions = 100;
	counts.taken = 9;
	counts.atOnce = 3;
	counts.steps = 14;
	counts.actorsAhead = 41;
	counts.longestStepUs = 4560;
	counts.longestFinalUs = 2130;
	counts.ends[static_cast<int>(ces::End::kDone)] = 8;
	counts.ends[static_cast<int>(ces::End::kLookup)] = 1;
	counts.ends[static_cast<int>(ces::End::kSave)] = 3;
	counts.otherThreadLookups = 2;
	char text[600];
	ces::FormatSplitRun(counts, 0, text, sizeof(text));
	Check(std::strstr(text, "100 evictions: 9 held over frames, 3 let go of at once") != nullptr, "the evictions");
	Check(std::strstr(text, "14 later steps, 41 references let go of ahead, the longest step 4.56 ms, the longest final unload 2.13 ms") != nullptr, "the steps");
	Check(std::strstr(text, "ended: 8 done, 0 at the step limit, 1 by a lookup of the place, 0 before another unload, 3 before a save; 2 lookups on "
	                        "other threads; 0 held now") != nullptr,
	      "the ends");
	Check(ces::kMinActors == 2 && ces::kStepBudgetUs == 3000 && ces::kMaxSteps == 12 && ces::kMaxActors == 64, "two actors, 3 ms a step, 12 steps, 64 actors kept");
}

void Saves() {
	Section("A save finishes the held cells first");
	Check(ces::FinishBeforeSave(true, 1) && ces::FinishBeforeSave(true, ces::kMaxHeld), "a cell held: finished before the save");
	Check(!ces::FinishBeforeSave(true, 0), "nothing held: the save as it is");
	Check(!ces::FinishBeforeSave(false, 1), "another thread never touches the main thread's cells");
}

void Actors() {
	Section("Which references count as actors to split");
	Check(ces::IsActor(0x32) && ces::IsActor(0x33), "characters (0x32) and creatures (0x33) are actors");
	Check(!ces::IsActor(0x31) && !ces::IsActor(0) && !ces::IsActor(0x34), "placed references and anything else are not");
	Check(ces::Eligible(0x32, false, true) && ces::Eligible(0x33, false, true), "an actor with 3D, not the player: eligible");
	Check(!ces::Eligible(0x32, true, true), "the player never");
	Check(!ces::Eligible(0x33, false, false), "an actor without 3D: nothing to split");
	Check(!ces::Eligible(0x31, false, true), "a placed reference stays in the unload's own walk");
	Check(ces::Eligible(0x1C, false, true, true) && !ces::Eligible(0x1C, false, true), "a placed object: only with mode 3");
	Check(!ces::Eligible(0x1C, false, false, true) && !ces::Eligible(0x32, true, true, true), "mode 3 too: nothing without 3D, not the player");
}

void PlanRefusals() {
	Section("The split refused: fewer than two actors, or no costs");
	{
		const ces::Plan p = ces::PlanSplit(nullptr, 0, 1500);
		Check(!p.split && p.steps == 1 && p.longestStepUs == 1500 && p.finalUs == 1500, "no actor: the stock unload in one step");
	}
	{
		const std::uint32_t one[] = {4000};
		const ces::Plan p = ces::PlanSplit(one, 1, 1000);
		Check(!p.split && p.steps == 1 && p.longestStepUs == 5000 && p.finalUs == 5000, "one actor: the stock unload, its actor inside");
	}
	{
		const ces::Plan p = ces::PlanSplit(nullptr, 3, 700);
		Check(!p.split && p.steps == 1 && p.longestStepUs == 700, "no cost array: treated as no actor");
	}
}

void PlanSteps() {
	Section("The split's steps under the budget");
	{
		const std::uint32_t two[] = {500, 600};
		const ces::Plan p = ces::PlanSplit(two, 2, 1000);
		Check(p.split && p.steps == 2 && p.longestStepUs == 1100 && p.finalUs == 1000, "two cheap actors in one step, then the rest");
	}
	{
		std::uint32_t ten[10];
		for (std::uint32_t& us : ten) {
			us = 1720;
		}
		const ces::Plan p = ces::PlanSplit(ten, 10, 2700);
		Check(p.split && p.steps == 6 && p.longestStepUs == 3440 && p.finalUs == 2700, "ten actors of 1.72 ms (ORPF's cell): five steps of two, then the rest");
	}
	{
		const std::uint32_t longFirst[] = {5300, 400, 400};
		const ces::Plan p = ces::PlanSplit(longFirst, 3, 800);
		Check(p.split && p.steps == 3 && p.longestStepUs == 5300 && p.finalUs == 800, "a 5.3 ms actor is a step alone; it cannot be cut");
	}
	{
		const std::uint32_t edge[] = {2999, 10, 3000, 1};
		const ces::Plan p = ces::PlanSplit(edge, 4, 0);
		Check(p.split && p.steps == 4 && p.longestStepUs == 3009 && p.finalUs == 0, "under the budget the next actor starts; at the budget it does not");
	}
}

void PlanLimit() {
	Section("The step limit: what is left goes with the rest");
	std::uint32_t many[20];
	for (std::uint32_t& us : many) {
		us = 3000;
	}
	const ces::Plan p = ces::PlanSplit(many, 20, 500);
	Check(p.split && p.steps == ces::kMaxSteps, "never more than 12 steps");
	Check(p.finalUs == 500 + 9 * 3000 && p.longestStepUs == p.finalUs, "11 actor steps, the nine left in the last step with the rest");
}

void Parts() {
	Section("The eviction's parts");
	Check(ces::Less(5, 3) == 2 && ces::Less(3, 5) == 0 && ces::Less(4, 4) == 0, "a difference never below 0");
	ces::Eviction e;
	e.unloadUs = 10000;
	e.tempUs = 100;
	e.loopUs = 8000;
	e.processUs = 500;
	Check(ces::OtherUs(e) == 1400, "the rest: the unload less the temp effects, the loop and the process change");
	e.loopUs = 12000;
	Check(ces::OtherUs(e) == 0, "parts timed longer than the whole: 0, not a wrap");
}

void TotalsFlow() {
	Section("The totals of a window");
	ces::Totals t;
	const ces::Plan split{true, 6, 3440, 2700};
	const ces::Plan stock{false, 1, 3000, 3000};
	ces::Add(t, MakeEviction(3, -7, 20000, 10, 17200, split));
	ces::Add(t, MakeEviction(4, -7, 3000, 1, 1500, stock));
	Check(t.evictions == 2 && t.unloadUs == 23000 && t.longestUnloadUs == 20000, "two evictions, 23 ms, the longest 20 ms");
	Check(t.actors == 11 && t.actorsUs == 18700 && t.longestActorUs == 1770, "11 actors, 18.7 ms, the longest 1.77 ms");
	Check(t.tempUs == 200 && t.loopUs == 18100 + 2400 && t.processUs == 800, "the parts summed");
	Check(t.splits == 1 && t.splitStockUs == 20000 && t.longestSplitStockUs == 20000, "one would split: its stock unload kept apart");
	Check(t.splitSteps == 6 && t.mostSteps == 6 && t.longestStepUs == 3440, "its steps and its longest step");
	Check(t.otherLoops == 0 && t.otherLoopsUs == 0, "no reference loop outside an eviction counted by Add");
}

void WatchFlow() {
	Section("The lookup watch over frames");
	ces::Watch w;
	Check(w.Active() == 0 && !w.Match(1, 0, 0), "empty: nothing matches");
	w.Add(0xAA, 3, -7, 0);
	w.Add(0, 3, -7, 4);
	Check(w.Active() == 0, "no frames or no worldspace: nothing watched");
	w.Add(0xAA, 3, -7, 2);
	Check(w.Active() == 1 && w.Match(0xAA, 3, -7), "a split cell's place is watched");
	Check(!w.Match(0xBB, 3, -7) && !w.Match(0xAA, -7, 3) && !w.Match(0xAA, 3, 7), "another worldspace or place does not match");
	w.Tick();
	Check(w.Match(0xAA, 3, -7), "still inside its frames after one tick");
	w.Tick();
	Check(!w.Match(0xAA, 3, -7) && w.Active() == 0, "gone after its frames");
	for (std::int32_t i = 0; i < static_cast<std::int32_t>(ces::kWatchSlots); ++i) {
		w.Add(0xAA, i, 0, 5 + static_cast<std::uint32_t>(i));
	}
	Check(w.Active() == ces::kWatchSlots, "every slot taken");
	w.Add(0xAA, 99, 0, 3);
	Check(w.Match(0xAA, 99, 0) && !w.Match(0xAA, 0, 0) && w.Match(0xAA, 1, 0), "full: the slot closest to its end is given up");
}

void CallersFlow() {
	Section("The callers' table");
	ces::Callers c;
	c.Note(0x004BE0A9);
	c.Note(0x004BE0A9);
	c.Note(0x004F164A);
	Check(c.Total() == 3 && c.address[0] == 0x004BE0A9 && c.count[0] == 2 && c.address[1] == 0x004F164A && c.count[1] == 1, "counted by return address");
	for (std::uint32_t i = 0; i < ces::kCallerSlots + 2; ++i) {
		c.Note(0x00500000 + i);
	}
	Check(c.other == 4 && c.Total() == 3 + ces::kCallerSlots + 2, "a full table counts the rest as others");
}

void RecentFlow() {
	Section("The evictions kept for the summary");
	ces::Recent r;
	r.Keep(MakeEviction(1, 1, 3000, 1, 1500, ces::Plan{false, 1, 3000, 3000}));
	Check(r.count == 0 && r.dropped == 0, "one that would not split is not kept");
	for (std::uint32_t i = 0; i < ces::kRecent + 3; ++i) {
		r.Keep(MakeEviction(static_cast<std::int32_t>(i), 0, 9000, 4, 6000, ces::Plan{true, 3, 3100, 1500}));
	}
	Check(r.count == ces::kRecent && r.dropped == 3 && r.kept[0].x == 0 && r.kept[ces::kRecent - 1].x == static_cast<std::int32_t>(ces::kRecent) - 1,
	      "the first eight kept, three dropped");
}

void Lines() {
	Section("The log lines");
	char line[512];
	ces::Totals none;
	ces::FormatUnloads(none, line, sizeof(line));
	Check(Has(line, "no eviction") && Has(line, "0 reference loops outside an eviction"), "no eviction in the window");
	ces::FormatSplits(none, line, sizeof(line));
	Check(Has(line, "none would split"), "nothing would split");
	ces::Totals t;
	ces::Add(t, MakeEviction(3, -7, 20000, 10, 17200, ces::Plan{true, 6, 3440, 2700}));
	t.otherLoops = 2;
	t.otherLoopsUs = 1500;
	ces::FormatUnloads(t, line, sizeof(line));
	Check(Has(line, "1 evictions") && Has(line, "20.00 ms in all, the longest 20.00 ms") && Has(line, "its 10 actors 17.20") &&
	          Has(line, "the rest 1.40") && Has(line, "2 reference loops outside an eviction, 1.50 ms"),
	      "the unloads' line");
	ces::FormatSplits(t, line, sizeof(line));
	Check(Has(line, "1 of them would split") && Has(line, "6 steps in all, the most 6, the longest step 3.44 ms") && Has(line, "3.0 ms a step"),
	      "the splits' line");
	ces::Callers c;
	ces::FormatLookups(c, 0, 0, line, sizeof(line));
	Check(Has(line, "none"), "no lookup of a split cell's place");
	c.Note(0x004BE0A9);
	c.Note(0x004BE0A9);
	ces::FormatLookups(c, 1, 0x004BDF6B, line, sizeof(line));
	Check(Has(line, "2 on the main thread") && Has(line, "004BE0A9 2") && Has(line, "1 on other threads (the last from 004BDF6B)"), "the lookups' line");
	ces::FormatEviction(MakeEviction(3, -7, 20000, 10, 17200, ces::Plan{true, 6, 3440, 2700}), line, sizeof(line));
	Check(Has(line, "cell (3, -7): 20.00 ms") && Has(line, "10 actors 17.20") && Has(line, "split: 6 steps, the longest 3.44 ms"), "one eviction, split");
	ces::FormatEviction(MakeEviction(4, -7, 3000, 1, 1500, ces::Plan{false, 1, 3000, 3000}), line, sizeof(line));
	Check(Has(line, "cell (4, -7): 3.00 ms") && Has(line, "not split"), "one eviction, not split");
}

}  // namespace

int main() {
	Modes();
	Saves();
	Actors();
	PlanRefusals();
	PlanSteps();
	PlanLimit();
	Parts();
	TotalsFlow();
	WatchFlow();
	CallersFlow();
	RecentFlow();
	Lines();
	return Failures();
}
