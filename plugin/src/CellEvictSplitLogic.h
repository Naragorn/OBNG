#pragma once
// [Route] CellEvictSplit: the decisions over plain values for the cell buffer's eviction split over frames (the prior
// art: OblivionPerfFix's CellEvictSplit, knowledge/remastered-perf-fix-prior-art.md item 8). The plugin's
// CellEvictSplit.cpp is the caller; knowledge/background-loading.md ("CellEvictSplit", 2026-12-07) has the reading.
//
// The engine (read 2026-12-07 in the bytes of Oblivion.exe 1.2.416 and in tes4decomp): a background cell task's end
// pushes the loaded cell into the exterior buffer, TES::AddToExteriorBuffer 0x0043FED0; the cell shifted out of the
// last slot is unloaded at 0x0043FF68 by TESDataHandler::UnloadCell 0x00447BA0, in this order:
//   ProcessLists::RemoveTempEffectsForCell 0x0067A8C0 (the cell's temporary effects - decals, hit shaders - dropped);
//   state +0x26 = 1 (unloading); TESObjectCELL::ClearReference3D 0x004CB4D0 (under the cell lock 0x00B35C80, every
//   reference but the player: vtable +0x150 Set3D(null)); unless the data is being cleared, ChangeProcessLevel
//   0x004CB010 (the cell's actors to the process level they should now have - lower, or deleted); the path grid,
//   the land, the cell's 3D; for an exterior TESWorldSpace::UnLoadCell 0x004F1840 (the cell form deleted unless its
//   last file is a plugin). Nearly all of its 6 - 26 ms is the actors' Set3D(null) (0.66 ms on average, up to 5.3).
//
// The split this logic plans: the unload's head (temp effects, state 1) at the eviction, the actors' Set3D(null) a
// few a frame in the list's order under the cell lock - a step starts the next actor only while it has used less than
// kStepBudgetUs - then the game's whole unload, which finds the actors without 3D. In state 1 Set3D(null) skips the
// hit effects and the arrows (0x004E12F9) and nothing sees the cell as loaded, so no actor's 3D is made again.
//
// Built 2026-12-08 (mode 2). Between frames the cell is out of the buffer but still in the worldspace's map, and two
// things stock never has across a frame are not settled by reading:
//   B1 - about 30 functions find a cell by its place (TESWorldSpace::GetCellFromCellCoord 0x004EFE80), some of them
//        where the game never unloads (an actor's move 0x004DD4B0, the reference walk 0x004F0750, path grids); finishing
//        the split there is an unload inside an AI update, not finishing it hands them a half-unloaded cell;
//   B2 - the cell's actors stay in their process lists (left only by 0x004CB010, after the loop) while the AI updates
//        them with their cell in state 1.
// The observe mode measures B1 (which callers look a split cell's place up within its frames, on which thread) and
// what the split would gain (the game's unload by part and by actor, and the split's planned steps): measured
// 2026-12-08 on the flight from Kvatch to Anvil, no lookup at all in about 100 evictions, the longest unload 14.6 ms.
// The split answers B1 by finishing a held cell at once - the game's whole unload - when the main thread looks its
// place up, and before any unload that is not an eviction (a load, a door, the buffers freed). A save finishes every
// held cell before it starts (TESSaveLoadGame::SaveGame 0x00465130, since 2026-12-30): the save itself looks up the
// place of a moved reference (CheckNewReference 0x004535A0) while it holds that reference's pointer, so a cell finished
// at that lookup took the reference away under the save. B2 it leaves to the
// game: an actor the AI lowers or deletes meanwhile is simply gone from the cell's list at the next step, which walks
// the list anew each time and keeps no pointer to a reference across frames.
//
//   0 off: nothing patched.
//   1 observe: the eviction's unload timed by part and by actor, the split planned and the lookups watched; the game
//     does exactly what it does without OBNG.
//   2 split: an eviction on the main thread of an exterior cell with kMinActors or more actors with 3D runs the
//     unload's head, lets go of actors while the frame's budget lasts, and holds the cell; each later update step lets
//     go of more, and the step that finds none left (or the kMaxSteps'th) runs the game's whole unload.
//
// Class B (another order of the same calls over frames); the observe mode is class A (the same calls in the same
// order). 64-bit clean: plain values only.

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace obng::plugin::cell_evict_split {

//   3 split all: the same with every reference that has 3D, not the actors alone. Measured 2027-01-01 (the flight over
//     Open Bravil, Steam Deck): with the actors gone ahead the game's own unload of a town's cell was still 17.6 ms, a
//     thousand placed objects taken out of the scene's lights one after the other.
enum class Mode : std::uint8_t { kOff, kObserve, kSplit, kSplitAll };

constexpr Mode ModeOf(int value) {
	return value == 1 ? Mode::kObserve : value == 2 ? Mode::kSplit : value == 3 ? Mode::kSplitAll : Mode::kOff;
}

constexpr const char* ModeName(Mode mode) {
	return mode == Mode::kObserve ? "observe" : mode == Mode::kSplit ? "split" : mode == Mode::kSplitAll ? "split all" : "off";
}

// TESForm's type byte (+4) of characters and creatures (measured 2026-11-20, [Probe] UnloadRefs: 0x32 51 a ride at
// 0.66 ms, the longest 4.7; 0x33 50 at 0.57, the longest 5.3; placed references 0x31 14 us each).
constexpr std::uint32_t kCharacter = 0x32;
constexpr std::uint32_t kCreature = 0x33;

// The prior art's gate (ORPF measured): under two actors with 3D the stock unload.
constexpr std::uint32_t kMinActors = 2;

// A step starts the next actor only while it has used less than this. Chosen from the room before OBVR's late pose
// wait (measured 2026-11-20, background-loading.md: about 8.7 ms at 75 Hz beyond a normal frame's update, derived 6.5
// at 90 Hz) less the pump's one costly task end a frame under TaskEndBudget=1 (a character's end 4 - 5 ms): a typical
// step of 3 - 3.7 ms leaves the end its room at 90 Hz; one actor started just under the budget can still run 5.3 ms
// (8.3 in all) - an actor's Set3D(null) cannot be cut. ORPF stops its steps after 3 ms too.
constexpr std::uint32_t kStepBudgetUs = 3000;

// At most this many frames for one cell, the last step included; what is left then goes with the last step.
constexpr std::uint32_t kMaxSteps = 12;

// How many steps in a row may stand still because the grid's move is near (its frame is full already).
constexpr std::uint32_t kMostStepsStood = 45;

// Actors kept per eviction for the plan; more go with the rest (planned as not split).
constexpr std::uint32_t kMaxActors = 64;

// Cells held at once; an eviction beyond that is the game's own.
constexpr std::uint32_t kMaxHeld = 8;

// No update step for this long: a loading screen or a pause - the eviction is the game's own, nothing is held.
constexpr std::uint32_t kStepGapMs = 100;

// What an eviction looks like when the split decides about it.
struct Arrival {
	bool mainThread = false;
	bool exterior = false;
	std::uint32_t msSinceStep = 0;
	std::uint32_t eligibleActors = 0;
	std::uint32_t held = 0;
};

constexpr bool TakeOver(const Arrival& a) {
	return a.mainThread && a.exterior && a.msSinceStep < kStepGapMs && a.eligibleActors >= kMinActors && a.held < kMaxHeld;
}

// Whether a step may start the next actor: only while the frame has used less than its budget on the split.
constexpr bool MayStartActor(std::uint32_t frameUsedUs) {
	return frameUsedUs < kStepBudgetUs;
}

// Whether a held cell gets the game's whole unload now: no actor with 3D is left, or it has had its frames.
constexpr bool FinishNow(std::uint32_t eligibleLeft, std::uint32_t stepsTaken) {
	return eligibleLeft == 0 || stepsTaken + 1 >= kMaxSteps;
}

// Why a held cell was finished.
enum class End : std::uint8_t { kDone, kMaxSteps, kLookup, kOtherUnload, kSave, kCount };

// Whether a save that begins now has held cells to finish first. Only the main thread holds and finishes cells.
constexpr bool FinishBeforeSave(bool mainThread, std::uint32_t held) {
	return mainThread && held != 0;
}

struct SplitCounts {
	std::uint32_t evictions = 0;      // seen by the split (main thread or not)
	std::uint32_t taken = 0;          // held over frames
	std::uint32_t atOnce = 0;         // every actor let go of in the eviction's own frame: the game's unload right away
	std::uint32_t steps = 0;          // later steps that let go of actors
	std::uint32_t actorsAhead = 0;    // actors let go of by the split
	std::uint32_t longestStepUs = 0;  // a step's actors, or the eviction's own frame's part
	std::uint32_t longestFinalUs = 0; // the game's whole unload of a held cell
	std::uint32_t ends[static_cast<int>(End::kCount)] = {};
	std::uint32_t otherThreadLookups = 0;
};

inline int FormatSplitRun(const SplitCounts& c, std::uint32_t holding, char* out, std::size_t size) {
	return std::snprintf(out, size,
	                     "Route: cell evict split (split) - %u evictions: %u held over frames, %u let go of at once, the rest the game's own; %u later "
	                     "steps, %u references let go of ahead, the longest step %.2f ms, the longest final unload %.2f ms; ended: %u done, %u at the step "
	                     "limit, %u by a lookup of the place, %u before another unload, %u before a save; %u lookups on other threads; %u held now",
	                     c.evictions, c.taken, c.atOnce, c.steps, c.actorsAhead, static_cast<double>(c.longestStepUs) / 1000.0,
	                     static_cast<double>(c.longestFinalUs) / 1000.0, c.ends[0], c.ends[1], c.ends[2], c.ends[3], c.ends[4], c.otherThreadLookups, holding);
}

constexpr bool IsActor(std::uint32_t formType) {
	return formType == kCharacter || formType == kCreature;
}

// An actor the split would let go of ahead: it has 3D and is not the player (the unload's walk skips the player).
// With `all` (mode 3) every reference with 3D.
constexpr bool Eligible(std::uint32_t formType, bool isPlayer, bool has3D, bool all = false) {
	return (all || IsActor(formType)) && !isPlayer && has3D;
}

struct Plan {
	bool split = false;
	std::uint32_t steps = 0;          // frames, the last step (the game's whole unload) included
	std::uint32_t longestStepUs = 0;  // the longest of them
	std::uint32_t finalUs = 0;        // the last step: the rest of the unload and any actor left at the step limit
};

// The split's steps for an eviction whose eligible actors cost actorUs[0 .. n) in the list's order and whose other
// work costs restUs. Each step takes the next actor, and more while it is under kStepBudgetUs.
inline Plan PlanSplit(const std::uint32_t* actorUs, std::uint32_t n, std::uint32_t restUs) {
	n = actorUs != nullptr ? n : 0;
	std::uint32_t all = restUs;
	for (std::uint32_t i = 0; i < n; ++i) {
		all += actorUs[i];
	}
	if (n < kMinActors) {
		return {false, 1, all, all};
	}
	Plan plan{true, 0, 0, 0};
	std::uint32_t i = 0;
	while (i < n && plan.steps + 1 < kMaxSteps) {
		std::uint32_t step = actorUs[i++];
		while (i < n && step < kStepBudgetUs) {
			step += actorUs[i++];
		}
		++plan.steps;
		plan.longestStepUs = step > plan.longestStepUs ? step : plan.longestStepUs;
	}
	plan.finalUs = restUs;
	for (; i < n; ++i) {
		plan.finalUs += actorUs[i];
	}
	++plan.steps;
	plan.longestStepUs = plan.finalUs > plan.longestStepUs ? plan.finalUs : plan.longestStepUs;
	return plan;
}

// a - b, never below 0 (parts timed apart can add up to more than the whole).
constexpr std::uint32_t Less(std::uint32_t a, std::uint32_t b) {
	return a > b ? a - b : 0;
}

// One eviction's unload as the observe mode timed it.
struct Eviction {
	std::int32_t x = 0;
	std::int32_t y = 0;
	std::uint32_t unloadUs = 0;        // 0x00447BA0 whole
	std::uint32_t tempUs = 0;          // 0x0067A8C0
	std::uint32_t loopUs = 0;          // 0x004CB4D0 (every reference's Set3D(null))
	std::uint32_t processUs = 0;       // 0x004CB010
	std::uint32_t actors = 0;          // eligible actors let go of in the loop
	std::uint32_t actorsUs = 0;        // their Set3D(null)
	std::uint32_t longestActorUs = 0;
	Plan plan;
};

// The unload's work outside the three timed parts: the path grid, the land, the cell's 3D, the cell form.
constexpr std::uint32_t OtherUs(const Eviction& e) {
	return Less(Less(Less(e.unloadUs, e.tempUs), e.loopUs), e.processUs);
}

struct Totals {
	std::uint32_t evictions = 0;
	std::uint64_t unloadUs = 0;
	std::uint32_t longestUnloadUs = 0;
	std::uint64_t tempUs = 0;
	std::uint64_t loopUs = 0;
	std::uint64_t processUs = 0;
	std::uint32_t actors = 0;
	std::uint64_t actorsUs = 0;
	std::uint32_t longestActorUs = 0;
	std::uint32_t splits = 0;              // evictions the split would take
	std::uint64_t splitStockUs = 0;        // their unload now
	std::uint32_t longestSplitStockUs = 0;
	std::uint32_t splitSteps = 0;
	std::uint32_t mostSteps = 0;
	std::uint32_t longestStepUs = 0;
	std::uint32_t otherLoops = 0;          // reference loops of unloads that are no eviction (the caller counts them)
	std::uint64_t otherLoopsUs = 0;
};

inline std::uint32_t Max(std::uint32_t a, std::uint32_t b) {
	return a > b ? a : b;
}

inline void Add(Totals& t, const Eviction& e) {
	++t.evictions;
	t.unloadUs += e.unloadUs;
	t.longestUnloadUs = Max(t.longestUnloadUs, e.unloadUs);
	t.tempUs += e.tempUs;
	t.loopUs += e.loopUs;
	t.processUs += e.processUs;
	t.actors += e.actors;
	t.actorsUs += e.actorsUs;
	t.longestActorUs = Max(t.longestActorUs, e.longestActorUs);
	if (!e.plan.split) {
		return;
	}
	++t.splits;
	t.splitStockUs += e.unloadUs;
	t.longestSplitStockUs = Max(t.longestSplitStockUs, e.unloadUs);
	t.splitSteps += e.plan.steps;
	t.mostSteps = Max(t.mostSteps, e.plan.steps);
	t.longestStepUs = Max(t.longestStepUs, e.plan.longestStepUs);
}

constexpr std::size_t kWatchSlots = 8;

// The places (worldspace, x, y) of cells the split would still hold, each for its frames. Written by the main thread;
// read by any thread that looks a cell up (a torn read there costs one count).
class Watch {
public:
	// A cell the split would hold for `frames` more update steps (its steps less the one it is evicted in).
	void Add(std::uint32_t world, std::int32_t x, std::int32_t y, std::uint32_t frames) {
		if (frames == 0 || world == 0) {
			return;
		}
		Slot* slot = &slots_[0];
		for (Slot& s : slots_) {
			if (s.framesLeft == 0) {
				slot = &s;
				break;
			}
			slot = s.framesLeft < slot->framesLeft ? &s : slot;
		}
		*slot = Slot{world, x, y, frames};
	}

	// Before every update step.
	void Tick() {
		for (Slot& s : slots_) {
			s.framesLeft -= s.framesLeft != 0 ? 1 : 0;
		}
	}

	bool Match(std::uint32_t world, std::int32_t x, std::int32_t y) const {
		for (const Slot& s : slots_) {
			if (s.framesLeft != 0 && s.world == world && s.x == x && s.y == y) {
				return true;
			}
		}
		return false;
	}

	std::uint32_t Active() const {
		std::uint32_t n = 0;
		for (const Slot& s : slots_) {
			n += s.framesLeft != 0 ? 1 : 0;
		}
		return n;
	}

private:
	struct Slot {
		std::uint32_t world = 0;
		std::int32_t x = 0;
		std::int32_t y = 0;
		std::uint32_t framesLeft = 0;
	};
	Slot slots_[kWatchSlots];
};

constexpr std::size_t kCallerSlots = 8;

// Lookups counted by the address they return to (the main thread's).
struct Callers {
	std::uint32_t address[kCallerSlots] = {};
	std::uint32_t count[kCallerSlots] = {};
	std::uint32_t other = 0;

	void Note(std::uint32_t returnAddress) {
		for (std::size_t i = 0; i < kCallerSlots; ++i) {
			if (count[i] == 0 || address[i] == returnAddress) {
				address[i] = returnAddress;
				++count[i];
				return;
			}
		}
		++other;
	}

	std::uint32_t Total() const {
		std::uint32_t n = other;
		for (std::uint32_t c : count) {
			n += c;
		}
		return n;
	}
};

constexpr std::size_t kRecent = 8;

// The evictions the split would take, the first of a window, for the summary's lines.
struct Recent {
	Eviction kept[kRecent];
	std::uint32_t count = 0;
	std::uint32_t dropped = 0;

	void Keep(const Eviction& e) {
		if (!e.plan.split) {
			return;
		}
		if (count < kRecent) {
			kept[count++] = e;
			return;
		}
		++dropped;
	}
};

inline double Ms(std::uint64_t us) {
	return static_cast<double>(us) / 1000.0;
}

inline int FormatUnloads(const Totals& t, char* out, std::size_t size) {
	if (t.evictions == 0) {
		return std::snprintf(out, size, "Route: cell evict split - no eviction; %u reference loops outside an eviction, %.2f ms", t.otherLoops,
		                     Ms(t.otherLoopsUs));
	}
	const std::uint64_t parts = t.tempUs + t.loopUs + t.processUs;
	const std::uint64_t rest = t.unloadUs > parts ? t.unloadUs - parts : 0;
	return std::snprintf(out, size,
	                     "Route: cell evict split - %u evictions, the game's unload %.2f ms in all, the longest %.2f ms: the temp effects %.2f, "
	                     "the reference loop %.2f (its %u actors %.2f, the longest actor %.2f), the process change %.2f, the rest %.2f; "
	                     "%u reference loops outside an eviction, %.2f ms",
	                     t.evictions, Ms(t.unloadUs), Ms(t.longestUnloadUs), Ms(t.tempUs), Ms(t.loopUs), t.actors, Ms(t.actorsUs), Ms(t.longestActorUs),
	                     Ms(t.processUs), Ms(rest), t.otherLoops, Ms(t.otherLoopsUs));
}

inline int FormatSplits(const Totals& t, char* out, std::size_t size) {
	if (t.splits == 0) {
		return std::snprintf(out, size, "Route: cell evict split - none would split (fewer than %u actors with 3D in each)", kMinActors);
	}
	return std::snprintf(out, size,
	                     "Route: cell evict split - %u of them would split (%u or more actors with 3D): their unload now %.2f ms in all, the longest "
	                     "%.2f; split %u steps in all, the most %u, the longest step %.2f ms (%.1f ms a step)",
	                     t.splits, kMinActors, Ms(t.splitStockUs), Ms(t.longestSplitStockUs), t.splitSteps, t.mostSteps, Ms(t.longestStepUs),
	                     Ms(kStepBudgetUs));
}

// The lookups of a split cell's place within its frames: the main thread's by caller, the other threads' count and
// the last return address seen there.
inline int FormatLookups(const Callers& c, std::uint32_t otherThreads, std::uint32_t otherLast, char* out, std::size_t size) {
	if (c.Total() == 0 && otherThreads == 0) {
		return std::snprintf(out, size, "Route: cell evict split - lookups of a split cell's place inside its frames: none");
	}
	int at = std::snprintf(out, size, "Route: cell evict split - lookups of a split cell's place inside its frames: %u on the main thread (", c.Total());
	for (std::size_t i = 0; i < kCallerSlots && c.count[i] != 0 && at > 0 && static_cast<std::size_t>(at) < size; ++i) {
		at += std::snprintf(out + at, size - static_cast<std::size_t>(at), "%s%08X %u", i == 0 ? "" : ", ", c.address[i], c.count[i]);
	}
	if (at > 0 && static_cast<std::size_t>(at) < size) {
		at += std::snprintf(out + at, size - static_cast<std::size_t>(at), "; others %u), %u on other threads (the last from %08X)", c.other,
		                    otherThreads, otherLast);
	}
	return at;
}

inline int FormatEviction(const Eviction& e, char* out, std::size_t size) {
	const int at = std::snprintf(out, size,
	                             "Route: cell evict split - cell (%d, %d): %.2f ms (temp effects %.2f, reference loop %.2f with %u actors %.2f, the "
	                             "longest %.2f, process change %.2f, rest %.2f)",
	                             e.x, e.y, Ms(e.unloadUs), Ms(e.tempUs), Ms(e.loopUs), e.actors, Ms(e.actorsUs), Ms(e.longestActorUs), Ms(e.processUs),
	                             Ms(OtherUs(e)));
	if (at <= 0 || static_cast<std::size_t>(at) >= size) {
		return at;
	}
	if (!e.plan.split) {
		return at + std::snprintf(out + at, size - static_cast<std::size_t>(at), "; not split");
	}
	return at + std::snprintf(out + at, size - static_cast<std::size_t>(at), "; split: %u steps, the longest %.2f ms", e.plan.steps,
	                          Ms(e.plan.longestStepUs));
}

}  // namespace obng::plugin::cell_evict_split
