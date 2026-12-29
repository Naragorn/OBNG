#pragma once
// [Route] DeferredSleep: the main loop's sleep for the path builder.
//
// Read 2026-11-30 from the binary: the game's sleep wrapper 0x00498EE0(ms, now)
// sleeps at once when `now` is set and otherwise adds `ms` to a counter at
// 0x00B350E8. The update step 0x0040D800 calls 0x00498F00 once a frame (at
// 0x0040D893), which sleeps for the counter's value, 20 ms at most, and clears
// it. The one caller that asks for a deferred sleep is 0x00683420, run by the
// process manager's update 0x00678510 every frame: while a path request is
// with the "PathBuilder" thread (the manager's +0x40 is set, a new one is
// started from the queue first) it asks for 1 ms. So every frame in which a
// path is being built the main thread sleeps a millisecond or more on
// purpose, to leave the one processor of 2006 to the builder.
//
// Measured in Nadi's Windows sessions (OBVR's sampler, 2026-11-27 .. 29): the
// main thread inside NtDelayExecution under 0x00498F1F for 0.02 - 0.26 ms a
// frame at the mean, in every capture - in lumps of a sleep each.
//
//   0 off: the game's own.
//   1 timed: the game's sleep, counted and timed.
//   2 none: the counter is cleared and nothing sleeps; the builder runs on
//     another processor as it does anyway.
//   3 alternating: the summary's windows in turn as 1 and as 2.
//
// Class B: the path's result is taken when it is there, as before; only the
// main thread no longer waits for it.

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace obng::plugin::deferred_sleep {

enum class Rule { kOff, kTimed, kNone, kAlternate };

constexpr Rule RuleFromIni(int value) {
	return value == 1 ? Rule::kTimed : value == 2 ? Rule::kNone : value == 3 ? Rule::kAlternate : Rule::kOff;
}

constexpr const char* RuleName(Rule rule) {
	return rule == Rule::kTimed ? "the game's sleep, timed" : rule == Rule::kNone ? "no sleep" : rule == Rule::kAlternate ? "alternating" : "off";
}

constexpr std::uint32_t kAtMost = 20;  // the original's cap (cmp eax,14h at 0x00498F09)

// What the original would sleep for the counter's value.
constexpr std::uint32_t Asked(std::uint32_t pending) { return pending > kAtMost ? kAtMost : pending; }

struct Counts {
	std::uint64_t steps = 0;    // update steps that came by
	std::uint64_t asked = 0;    // of them with a sleep asked for
	std::uint64_t askedMs = 0;  // the milliseconds asked for
	std::uint64_t slept = 0;    // sleeps made
	std::uint64_t ticks = 0;    // in them
	std::uint64_t longest = 0;
};

class State {
public:
	void Set(Rule rule) {
		*this = State{};
		rule_ = rule;
		now_ = rule == Rule::kAlternate ? Rule::kTimed : rule;
	}

	// A summary window ended: under the alternating rule the next runs the other way.
	void NextWindow() {
		if (rule_ == Rule::kAlternate) {
			now_ = now_ == Rule::kTimed ? Rule::kNone : Rule::kTimed;
		}
	}

	// The update step's call with the counter's value: whether the game's sleep runs. False with a counter of 0
	// (nothing to do) and under "none" (the caller clears the counter).
	bool Sleeps(std::uint32_t pending) {
		++counts_.steps;
		if (pending == 0) {
			return false;
		}
		++counts_.asked;
		counts_.askedMs += Asked(pending);
		if (now_ == Rule::kNone) {
			return false;
		}
		++counts_.slept;
		return true;
	}

	void Took(std::uint64_t ticks) {
		counts_.ticks += ticks;
		counts_.longest = ticks > counts_.longest ? ticks : counts_.longest;
	}

	Rule Now() const { return now_; }
	bool AlwaysClears() const { return rule_ == Rule::kNone; }
	const Counts& Total() const { return counts_; }

private:
	Rule rule_ = Rule::kOff;
	Rule now_ = Rule::kOff;
	Counts counts_;
};

inline Counts Window(const Counts& now, const Counts& last) {
	Counts w;
	w.steps = now.steps - last.steps;
	w.asked = now.asked - last.asked;
	w.askedMs = now.askedMs - last.askedMs;
	w.slept = now.slept - last.slept;
	w.ticks = now.ticks - last.ticks;
	w.longest = now.longest;  // since the start
	return w;
}

// The summary line for a window; `ticksPerMs` 0 writes no times.
inline int FormatSummary(const Counts& w, Rule rule, double ticksPerMs, char* out, std::size_t size) {
	const double steps = w.steps != 0 ? static_cast<double>(w.steps) : 1.0;
	const double ms = ticksPerMs > 0.0 ? static_cast<double>(w.ticks) / ticksPerMs : 0.0;
	const double longest = ticksPerMs > 0.0 ? static_cast<double>(w.longest) / ticksPerMs : 0.0;
	return std::snprintf(out, size,
	                     "Route: deferred sleep (%s) - %llu update steps, a sleep asked for in %llu (%.1f %%, %llu ms asked), %llu made; %.3f ms a "
	                     "step asleep (%.2f ms each, the longest since the start %.2f ms)",
	                     RuleName(rule), static_cast<unsigned long long>(w.steps), static_cast<unsigned long long>(w.asked),
	                     100.0 * static_cast<double>(w.asked) / steps, static_cast<unsigned long long>(w.askedMs),
	                     static_cast<unsigned long long>(w.slept), ms / steps, w.slept != 0 ? ms / static_cast<double>(w.slept) : 0.0, longest);
}

}  // namespace obng::plugin::deferred_sleep
