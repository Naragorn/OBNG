#pragma once
// [Probe] HangWatch: when the main thread's update steps stop coming, every thread's place and the holders of the
// locks OBNG knows are written to the log once - the decision over plain values (the plugin's HangWatch.cpp).
//
// Why: a route that moves work between threads can deadlock, and a frozen game says nothing about where. Measured
// 2026-11-20 (runs obng-profile-ride-anvil-late/20261120-182929 and -184133): two of three rides froze with the
// FaceGen routes on, OBVR's watchdog named the render thread only (waiting on a lock inside Blockhead.dll).
// 64-bit clean: counts and milliseconds.
#include <cstdint>

namespace obng::engine::diagnostics::hang_watch {

constexpr std::uint32_t kStallMs = 10000;  // no update step for this long is a stall (a loading screen can be one too)
constexpr unsigned kMaxDumps = 3;          // a run's log holds at most this many dumps

struct State {
	std::uint64_t steps = 0;       // the step count seen last
	std::uint64_t sinceMs = 0;     // when it was first seen
	bool started = false;
	bool dumped = false;           // this stall has its dump
	unsigned dumps = 0;
};

// Called about once a second with the main thread's step count: true when the threads should be dumped now.
constexpr bool Decide(State& state, std::uint64_t steps, std::uint64_t nowMs, std::uint32_t stallMs = kStallMs) {
	if (!state.started || steps != state.steps) {
		state.started = true;
		state.steps = steps;
		state.sinceMs = nowMs;
		state.dumped = false;
		return false;
	}
	// Before the first step there is no game yet: the plugins load, the main menu waits (Nadi's Windows logs of
	// 2026-11-28 / 29: eight of nine dumps stood at count 0 and used up the run's three).
	if (steps == 0 || state.dumped || state.dumps >= kMaxDumps || nowMs - state.sinceMs < stallMs) {
		return false;
	}
	state.dumped = true;
	++state.dumps;
	return true;
}

// Whether a stack word is worth a place in the dump: inside the game's code, or inside another module's image.
constexpr std::uint32_t kExeCodeBegin = 0x00401000, kExeCodeEnd = 0x00A28000;

constexpr bool InExeCode(std::uint32_t word) {
	return word >= kExeCodeBegin && word < kExeCodeEnd;
}

// ---- [Probe] HitchWatch=<ms> ----
constexpr unsigned kHitchSamples = 96;    // of one step: a sample a millisecond, so the first 96 ms past the threshold
constexpr unsigned kHitchCodeWords = 12;  // code addresses kept of a sample's stack
constexpr unsigned kMaxHitches = 400;     // a run's log holds at most this many steps

// Whether the main thread is read now: a step is running (not before the first), it began `sinceMs` ago, the
// threshold is on and passed, and the step's samples are not full.
constexpr bool SampleNow(std::uint64_t steps, double sinceMs, std::uint32_t thresholdMs, unsigned samples) {
	return steps != 0 && thresholdMs != 0 && sinceMs >= static_cast<double>(thresholdMs) && samples < kHitchSamples;
}

// A cheap first look at a stack word before the module is asked: the game's code, or an address that is neither
// small nor on the stack near `esp` (the stack's own pointers are the most common words there).
constexpr bool MayBeCode(std::uint32_t word, std::uint32_t esp) {
	if (InExeCode(word)) {
		return true;
	}
	const bool nearStack = word >= esp - 0x100000u && word < esp + 0x100000u;
	return word >= 0x00B00000u && !nearStack;
}

}  // namespace obng::engine::diagnostics::hang_watch
