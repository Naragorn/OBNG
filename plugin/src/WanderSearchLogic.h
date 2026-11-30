#pragma once
// [Route] WanderSearch: the wander's search for furniture, once a frame.
//
// Read 2026-11-30 (0x006384B0, the high process's wander): when an actor's wander timer (+0x1D8) has run out it
// looks for a piece of furniture within 500 units - 0x00446B90 with the callback 0x0062EAA0 walks every reference
// of the cell, or of the loaded grid outdoors - and then takes its decision (walk to the furniture, or to a random
// point) only when no other actor has taken one in this frame: the byte at 0x00B3B935, cleared at the start of the
// high actors' loop 0x00677EC0 and set by the actor that decides. Every other waiting actor has searched for
// nothing: its timer stays 0 and it searches again in the next frame. The one thing its search leaves behind is the
// piece found, put into the actor's ring of the last four pieces considered (+0x1BC .. +0x1C8), which the next search
// passes over - so a waiting actor works through the furniture around it, a piece a frame.
//
// Measured in Anvil's harbour with Better Cities (run obng-profile-anvil-harbour/20261130-101741): 7.5 - 8 searches
// a frame, 0.37 - 0.40 ms; in Nadi's Windows capture of the place about 0.5 ms.
//
//   0 off: the call site stays the game's own.
//   1 counted: every search runs, counted and timed.
//   2 once: a search asked for after the frame's decision is taken is left out - nothing would come of it but the
//     ring's entry. The first actor in the loop's order searches and decides as before.
//   3 alternating: the summary's windows in turn as 1 and 2.
//
// Class B: a waiting actor's ring no longer turns while it waits, so the piece it walks to when its turn comes can be
// another one (the first in the cell's order that its ring does not hold).

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace obng::plugin::wander_search {

enum class Rule { kOff, kCounted, kOnce, kAlternate };

constexpr Rule RuleFromIni(int value) {
	return value == 1 ? Rule::kCounted : value == 2 ? Rule::kOnce : value == 3 ? Rule::kAlternate : Rule::kOff;
}

constexpr const char* RuleName(Rule rule) {
	return rule == Rule::kCounted ? "every search, counted" : rule == Rule::kOnce ? "none after the frame's decision" : rule == Rule::kAlternate ? "alternating" : "off";
}

struct Counts {
	std::uint64_t asked = 0;     // searches the wander asked for
	std::uint64_t decided = 0;   // of them with the frame's decision taken already
	std::uint64_t leftOut = 0;   // of those, not run
	std::uint64_t ticks = 0;     // in the searches run
	std::uint64_t longest = 0;
};

class State {
public:
	void Set(Rule rule) {
		*this = State{};
		rule_ = rule;
		now_ = rule == Rule::kAlternate ? Rule::kCounted : rule;
	}

	void NextWindow() {
		if (rule_ == Rule::kAlternate) {
			now_ = now_ == Rule::kCounted ? Rule::kOnce : Rule::kCounted;
		}
	}

	// A search asked for; `decided` is the frame's flag. True when the search runs.
	bool Runs(bool decided) {
		++counts_.asked;
		counts_.decided += decided ? 1 : 0;
		if (decided && now_ == Rule::kOnce) {
			++counts_.leftOut;
			return false;
		}
		return true;
	}

	void Took(std::uint64_t ticks) {
		counts_.ticks += ticks;
		counts_.longest = ticks > counts_.longest ? ticks : counts_.longest;
	}

	Rule Now() const { return now_; }
	const Counts& Total() const { return counts_; }

private:
	Rule rule_ = Rule::kOff;
	Rule now_ = Rule::kOff;
	Counts counts_;
};

inline Counts Window(const Counts& now, const Counts& last) {
	Counts w;
	w.asked = now.asked - last.asked;
	w.decided = now.decided - last.decided;
	w.leftOut = now.leftOut - last.leftOut;
	w.ticks = now.ticks - last.ticks;
	w.longest = now.longest;  // since the start
	return w;
}

// The summary line for a window of `frames` frames; `ticksPerMs` 0 writes no times.
inline int FormatSummary(const Counts& w, Rule rule, std::uint64_t frames, double ticksPerMs, char* out, std::size_t size) {
	const double f = frames != 0 ? static_cast<double>(frames) : 1.0;
	const double ms = ticksPerMs > 0.0 ? static_cast<double>(w.ticks) / ticksPerMs : 0.0;
	const std::uint64_t ran = w.asked - w.leftOut;
	return std::snprintf(out, size,
	                     "Route: wander search (%s) - %.2f searches a frame asked for, %.2f of them after the frame's decision, %.2f left out; "
	                     "%.3f ms a frame in the searches run (%.1f us each, the longest since the start %.2f ms)",
	                     RuleName(rule), static_cast<double>(w.asked) / f, static_cast<double>(w.decided) / f, static_cast<double>(w.leftOut) / f,
	                     ms / f, ran != 0 ? 1000.0 * ms / static_cast<double>(ran) : 0.0,
	                     ticksPerMs > 0.0 ? static_cast<double>(w.longest) / ticksPerMs : 0.0);
}

}  // namespace obng::plugin::wander_search
