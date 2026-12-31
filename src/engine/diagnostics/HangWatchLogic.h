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

constexpr std::uint32_t kStallMs = 10000;     // no update step for this long is a stall
constexpr std::uint32_t kLongLoadMs = 60000;  // a loading screen this long is written even after the loads' first entries
constexpr unsigned kMaxDumps = 3;             // entries a run: this many freezes, this many loads, this many long loads

// Where the game stands while no update step comes. Until 0.1.6 every stall counted alike: a player's log of
// 2026-12-22 had its three entries used up by three slow loading screens, so a freeze after them would not be in it.
enum class Place {
	Playing,  // none of the two below: a freeze
	Loading,  // the loading menu is up. Many mods and a slow disk take a load past the limit again and again
	Paused,   // the player is in another program and the main loop sleeps, for as long as that lasts
};

enum class Seen { Fine, Stands, WentOn };
enum class Entry { None, Freeze, Load };

struct State {
	std::uint64_t steps = 0;     // the step count seen last
	std::uint64_t sinceMs = 0;   // when it was first seen, or the last pause
	std::uint64_t lastedMs = 0;  // after WentOn: how long no step came
	bool started = false;
	bool written = false;        // this stall has its entry
	unsigned freezes = 0;
	unsigned loads = 0;
};

// Called about once a second with the main thread's step count. Stands: no step for the limit and no entry for this
// stall yet, so the caller looks where the game stands and asks Take. WentOn: a step came after an entry.
constexpr Seen See(State& state, std::uint64_t steps, std::uint64_t nowMs, std::uint32_t stallMs = kStallMs) {
	if (!state.started || steps != state.steps) {
		const bool wentOn = state.written;
		state.lastedMs = nowMs - state.sinceMs;
		state.started = true;
		state.steps = steps;
		state.sinceMs = nowMs;
		state.written = false;
		return wentOn ? Seen::WentOn : Seen::Fine;
	}
	// Before the first step there is no game yet: the plugins load, the main menu waits (Nadi's Windows logs of
	// 2026-11-28 / 29: eight of nine dumps stood at count 0 and used up the run's three).
	if (steps == 0 || state.written || nowMs - state.sinceMs < stallMs) {
		return Seen::Fine;
	}
	return Seen::Stands;
}

// The pause is asked first: a player who leaves during a loading screen may still have its menu up when the load is over
// and the loop pauses.
constexpr Place PlaceOf(bool inLoopPause, bool loadingMenuUp) {
	return inLoopPause ? Place::Paused : loadingMenuUp ? Place::Loading : Place::Playing;
}

// The entry to write for a stall that stands at `place`. A pause is no stall: the clock starts again, so a freeze after
// the player's return is timed from there. Loads have entries of their own; once the first ones are used up only a load
// that may never end gets one, since a loading screen can hang as well.
constexpr Entry Take(State& state, std::uint64_t nowMs, Place place) {
	if (place == Place::Paused) {
		state.sinceMs = nowMs;
		return Entry::None;
	}
	const bool load = place == Place::Loading;
	const bool longLoad = load && nowMs - state.sinceMs >= kLongLoadMs;
	unsigned& taken = load ? state.loads : state.freezes;
	if (taken >= (longLoad ? 2 * kMaxDumps : kMaxDumps)) {
		return Entry::None;
	}
	++taken;
	state.written = true;
	return load ? Entry::Load : Entry::Freeze;
}

// The loading menu is up while its place in the game's list of menu tiles is not 0. Read 2026-12-31: the lookup
// 0x00589B70 takes the list's data at 0x00B13974 and the tile at (class - 0x3E9) * 4, and the loading menu is made
// (0x00578E10) only while class 0x3EF has none. The second source is xOBSE's g_TileMenuArray 0x00B13970, data at +4.
inline constexpr std::uint32_t kMenuTiles = 0x00B13974;
inline constexpr std::uint32_t kLoadingTile = (0x3EF - 0x3E9) * 4;

// The main loop's pause (read 2026-12-31): while the thread's active window is not the game's (GetActiveWindow at
// 0x0040F164) the loop calls Sleep(50) at 0x0040F18C in place of the update step at 0x0040F270 and goes round. The
// second source is tes4decomp's main loop. A thread in that Sleep has the return address and the 50 side by side on its
// stack; every other call of the loop writes over the 50, the update step with its own return address. So a freeze
// inside a step is never taken for the pause, whatever window is in front meanwhile.
inline constexpr std::uint32_t kPauseReturn = 0x0040F192, kPauseMs = 50;

constexpr bool InLoopPause(const std::uint32_t* words, unsigned count) {
	for (unsigned i = 0; i + 1 < count; ++i) {
		if (words[i] == kPauseReturn && words[i + 1] == kPauseMs) {
			return true;
		}
	}
	return false;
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
