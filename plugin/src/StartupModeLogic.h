#pragma once
// The four modes of the start-up routes ([Route] TopicSort, OwnerScanHint, FormCastCache): the INI value and what
// each mode lets the caller do. Plain values, no engine, no Windows.
//
//   0 off      no patch is installed: the game's own code.
//   1 observe  the game's own behaviour, counted and timed (a summary line).
//   2 on       the rebuilt path answers.
//   3 check    both run, the game's result is kept, the rebuilt one is compared with it (mismatches counted).

namespace obng::plugin::startup_mode {

enum class Mode { Off, Observe, On, Check };

constexpr Mode ModeOf(int value) {
	return value == 1 ? Mode::Observe : value == 2 ? Mode::On : value == 3 ? Mode::Check : Mode::Off;
}

constexpr const char* Name(Mode mode) {
	return mode == Mode::Observe ? "observe" : mode == Mode::On ? "on" : mode == Mode::Check ? "check" : "off";
}

// Whether the rebuilt path runs at all (on, or beside the game's in check).
constexpr bool RunsRebuilt(Mode mode) { return mode == Mode::On || mode == Mode::Check; }

// Whether the game's own code runs for the call (always but under "on").
constexpr bool RunsOriginal(Mode mode) { return mode != Mode::On; }

}  // namespace obng::plugin::startup_mode
