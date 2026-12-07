#pragma once
// [Route] LoadingBarWait: the loading screen that spins until its bar shows 100.
//
// Read 2026-12-07 from the binary and tes4decomp (Oblivion/Interface/Menus/LoadingMenu.cpp:585, 0x005ADB40): when a
// load is done, LoadingMenu::WaitForBar sets the menu's real percentage (+0x3C) to 100 and calls ChaseBarUpdate
// (0x005AD980, called once at 0x005ADBA4) until the shown percentage (+0x60) reaches 100. A step moves the chased
// percentage (+0x64) by one at most - and only after iMoveBarWaitingMilliseconds (10) with the waiting flag (+0x70) set,
// otherwise after iMoveBarChaseMilliseconds (100) - and every step in which the shown percentage changes below 100 pauses
// the IO manager, runs PostIdleStuff, swaps buffers and resumes it: one drawn frame per percent. So a bar that stood
// at 20 when the load finished costs up to 80 frames of at least 10 ms, after the load. Derived, not measured.
//
//   0 off: the game's own.
//   1 observe: the game's own loop, its time and its steps counted per caller (the caller by the return address).
//   2 on: before the first step the chased percentage is set to the real one. The step then shows 100 at once (its
//     tile update runs, the frames in between are not drawn); the CleanUpMemory call before the loop, the waiting
//     flag and the loop itself stay the game's. The bar jumps: a visible change, Nadi decides whether it is on.
//
// Class B (another order: the frames between are left out). No check mode: the bar jumping is the point.

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace obng::plugin::loading_bar_wait {

enum class Mode { kOff, kObserve, kOn };

constexpr Mode ModeFromIni(int value) { return value == 1 ? Mode::kObserve : value == 2 ? Mode::kOn : Mode::kOff; }

constexpr const char* ModeName(Mode mode) { return mode == Mode::kObserve ? "observe" : mode == Mode::kOn ? "on" : "off"; }

enum class Caller { kDestructor, kLoadInterior, kFaders, kOther };
constexpr int kCallers = 4;

// The callers of WaitForBar (read: the xrefs in rea-all, 0x005ADBC0 / 0x004455E0 / 0x00572F60), their function bounds
// from the decompile's headers.
constexpr Caller CallerOf(std::uint32_t returnAddress) {
	return returnAddress >= 0x005ADBC0 && returnAddress <= 0x005ADCE7   ? Caller::kDestructor
	       : returnAddress >= 0x004455E0 && returnAddress <= 0x00445A07 ? Caller::kLoadInterior
	       : returnAddress >= 0x00572F60 && returnAddress <= 0x005730A0 ? Caller::kFaders
	                                                                    : Caller::kOther;
}

constexpr const char* CallerName(Caller caller) {
	return caller == Caller::kDestructor ? "~LoadingMenu" : caller == Caller::kLoadInterior ? "LoadInterior" : caller == Caller::kFaders ? "UpdateFaders" : "other";
}

constexpr int kNoChange = -1000000;

// The chased percentage to write before a step, or kNoChange. Only under "on", only while WaitForBar waits (the flag at
// +0x70; an ordinary loading-screen update keeps the game's own chase), only when the chase is behind the real one.
constexpr int ChaseToSet(Mode mode, bool waiting, int real, int chase) { return mode == Mode::kOn && waiting && chase < real ? real : kNoChange; }

// A step that drew a frame: the shown percentage moved and is still under 100 (a step that ends at 100 draws none: the
// game draws only below 99.9999).
constexpr bool StepDrew(int before, int after) { return after != before && after < 100; }

struct Counts {
	std::uint64_t loads = 0;         // WaitForBar calls
	std::uint64_t steps = 0;         // ChaseBarUpdate calls from them
	std::uint64_t drawn = 0;         // of them with a frame drawn
	std::uint64_t stepTicks = 0;     // time in the steps
	std::uint64_t ticks = 0;         // time in WaitForBar
	std::uint64_t longest = 0;       // the longest WaitForBar since the start
	std::uint64_t startPercent = 0;  // the shown percentages when the waits began, summed
};

class Tally {
public:
	void BeginLoad(Caller caller, int shownPercent) {
		open_ = true;
		caller_ = caller;
		by_[static_cast<int>(caller)].startPercent += shownPercent > 0 ? static_cast<std::uint64_t>(shownPercent) : 0;
	}

	void Step(std::uint64_t ticks, bool drew) {
		if (!open_) {
			return;
		}
		Counts& c = by_[static_cast<int>(caller_)];
		++c.steps;
		c.drawn += drew ? 1 : 0;
		c.stepTicks += ticks;
	}

	void EndLoad(std::uint64_t ticks, int) {
		if (!open_) {
			return;
		}
		open_ = false;
		Counts& c = by_[static_cast<int>(caller_)];
		++c.loads;
		c.ticks += ticks;
		c.longest = ticks > c.longest ? ticks : c.longest;
	}

	const Counts& For(Caller caller) const { return by_[static_cast<int>(caller)]; }

	Counts Total() const {
		Counts t;
		for (const Counts& c : by_) {
			t.loads += c.loads;
			t.steps += c.steps;
			t.drawn += c.drawn;
			t.stepTicks += c.stepTicks;
			t.ticks += c.ticks;
			t.longest = c.longest > t.longest ? c.longest : t.longest;
			t.startPercent += c.startPercent;
		}
		return t;
	}

private:
	Counts by_[kCallers];
	bool open_ = false;
	Caller caller_ = Caller::kOther;
};

inline Counts Window(const Counts& now, const Counts& last) {
	Counts w;
	w.loads = now.loads - last.loads;
	w.steps = now.steps - last.steps;
	w.drawn = now.drawn - last.drawn;
	w.stepTicks = now.stepTicks - last.stepTicks;
	w.ticks = now.ticks - last.ticks;
	w.longest = now.longest;  // since the start
	w.startPercent = now.startPercent - last.startPercent;
	return w;
}

// `ticksPerMs` 0 writes no times.
inline int FormatSummary(const Counts& w, Mode mode, double ticksPerMs, char* out, std::size_t size) {
	const double loads = w.loads != 0 ? static_cast<double>(w.loads) : 1.0;
	const double ms = ticksPerMs > 0.0 ? static_cast<double>(w.ticks) / ticksPerMs : 0.0;
	const double stepMs = ticksPerMs > 0.0 ? static_cast<double>(w.stepTicks) / ticksPerMs : 0.0;
	const double longest = ticksPerMs > 0.0 ? static_cast<double>(w.longest) / ticksPerMs : 0.0;
	return std::snprintf(out, size,
	                     "Route: loading bar wait (%s) - %llu waits, %llu steps (%llu drew a frame), %.1f ms in all (%.1f ms a wait, %.1f ms of it in the steps, "
	                     "the longest since the start %.1f ms); the bar stood at %.1f %% when a wait began",
	                     ModeName(mode), static_cast<unsigned long long>(w.loads), static_cast<unsigned long long>(w.steps), static_cast<unsigned long long>(w.drawn), ms,
	                     ms / loads, stepMs, longest, static_cast<double>(w.startPercent) / loads);
}

}  // namespace obng::plugin::loading_bar_wait
