#pragma once
// [Route] ScriptSpread: a quest's script that runs longer than its frame's budget is paused between two of its
// lines and goes on in the next frame (docs/subsystems/script-spread.md). The frame's script pass,
// TES::RunScripts 0x004402F0, runs on a fiber of the main thread; this is the pass's state and every decision about
// it, without the game. Class C: a script's lines run in other frames than in the original, on purpose.
//
// The rules (the spec's):
// 1. No script runs while one is paused: any other run first lets the paused pass run to its end. (Mode::Strict.
//    Mode::Nested lets other runs go ahead beside the paused pass - measured 2026-12-10: an actor's own script, run
//    by the process manager outside the pass, ended two pauses of three after one frame. What a nested run does
//    while it runs cannot end the paused pass - xOBSE's command context is that run's then - so it is let through
//    and counted.)
// 2. Only inside a quest's script is a pass paused.
// 3. The paused pass ends before the world changes under it (a cell's reference list, the grid, a save, a load) and
//    in menu mode.
// 4. A pass that itself changes a reference the game draws (puts one into a cell or takes one out, disables or
//    enables one) is not paused from there on: the game must not draw the half-done change for frames. Measured
//    2026-12-10: a dungeon Maskar's Oblivion Overhaul built over 41 frames was followed by a crash in a rock's fade
//    node. What is spread is the computing before a run's first such change.
#include <cstdint>

namespace obng::engine::script::script_spread {

enum class State : std::uint8_t { Idle, Running, Paused };
enum class Mode : std::uint8_t { Strict, Nested };

// Why a paused pass was run to its end.
enum class Cause : std::uint8_t { OtherScript, GridMove, CellList, Save, Load, Menu, kCount };

constexpr const char* CauseName(Cause cause) {
	constexpr const char* names[] = {"another script's run", "the grid's move", "a cell's reference list", "a save", "a load", "menu mode"};
	return static_cast<std::uint8_t>(cause) < static_cast<std::uint8_t>(Cause::kCount) ? names[static_cast<std::uint8_t>(cause)] : "?";
}

// What the call of the pass does.
enum class PassCall : std::uint8_t {
	Original,  // the game's own call, here (the route off, another thread, a call from inside the pass)
	Start,     // a new pass on the fiber
	Resume,    // the paused pass goes on
};

constexpr double kLeastBudgetMs = 0.5, kMostBudgetMs = 20.0;
constexpr double BudgetOf(int iniMs) {
	return iniMs < 1 ? kLeastBudgetMs : (iniMs > static_cast<int>(kMostBudgetMs) ? kMostBudgetMs : static_cast<double>(iniMs));
}

struct Counts {
	std::uint64_t passes = 0;        // passes begun on the fiber
	std::uint64_t spread = 0;        // of them, passes that were paused at least once
	std::uint64_t pauses = 0;
	std::uint64_t ended[static_cast<std::uint8_t>(Cause::kCount)] = {};  // paused passes run to their end early, by cause
	std::uint64_t nested = 0;        // Mode::Nested: other scripts' runs that went ahead beside a paused pass
	std::uint64_t letThrough = 0;    // changes inside such a run that could not end the paused pass
	std::uint64_t closed = 0;        // passes that changed a drawn reference before their budget was spent or while spread (rule 4)
	std::uint32_t mostFrames = 0;    // the most frames one pass took
};

// One pass that was spread, for its log line.
struct Finished {
	bool spread = false;
	std::uint32_t frames = 0;   // the frames it ran in
	std::uint32_t pauses = 0;
	bool ended = false;         // run to its end early
	Cause cause = Cause::Menu;
};

class Spread {
public:
	constexpr explicit Spread(double budgetMs = 2.0, Mode mode = Mode::Strict) : mode_(mode), budgetMs_(budgetMs) {}

	constexpr State state() const { return state_; }
	constexpr const Counts& counts() const { return counts_; }
	constexpr double budgetMs() const { return budgetMs_; }

	// TES::RunScripts is called. inFiber: by the pass itself, from its fiber.
	constexpr PassCall OnPassCall(bool on, bool mainThread, bool inFiber) const {
		if (!on || !mainThread || inFiber) {
			return PassCall::Original;
		}
		return state_ == State::Paused ? PassCall::Resume : PassCall::Start;
	}

	// The main fiber switches into the pass's fiber for this frame's turn (after OnPassCall said Start or Resume).
	constexpr void BeginTurn(double nowMs, bool menuMode) {
		if (state_ == State::Paused) {
			if (menuMode) {
				End(Cause::Menu);
			}
		} else {
			++counts_.passes;
			pass_ = Finished{};
			unbounded_ = menuMode;
		}
		++pass_.frames;
		state_ = State::Running;
		turnStartMs_ = nowMs;
	}

	// On the fiber, before a line. True: the pass is paused - switch to the main fiber now.
	constexpr bool PauseHere(double nowMs, std::uint32_t questDepth) {
		if (state_ != State::Running || unbounded_ || questDepth == 0 || nowMs - turnStartMs_ < budgetMs_) {
			return false;
		}
		state_ = State::Paused;
		++counts_.pauses;
		++pass_.pauses;
		pass_.spread = true;
		return true;
	}

	// On the fiber, the running pass is about to change a reference the game draws: no pause from here to its end.
	constexpr void WorldChanged() {
		if (state_ == State::Running && !unbounded_) {
			unbounded_ = true;
			++counts_.closed;
		}
	}

	// On the main fiber, something is about to run or change that a paused pass must not find changed. True: switch
	// into the fiber now; the pass runs to its end without a budget. scriptsRunning: the script runs under way on
	// the main fiber (not the pass's own).
	constexpr bool MustEnd(bool mainThread, bool inFiber, Cause cause, std::uint32_t scriptsRunning = 0) {
		if (state_ != State::Paused || !mainThread || inFiber) {
			return false;
		}
		if (cause == Cause::OtherScript && mode_ == Mode::Nested) {
			++counts_.nested;
			return false;
		}
		if (scriptsRunning != 0) {
			++counts_.letThrough;
			return false;
		}
		End(cause);
		++pass_.frames;
		state_ = State::Running;
		return true;
	}

	// The pass returned on its fiber. What it was, for the log.
	constexpr Finished PassDone() {
		state_ = State::Idle;
		unbounded_ = false;
		if (pass_.spread) {
			++counts_.spread;
			if (pass_.frames > counts_.mostFrames) {
				counts_.mostFrames = pass_.frames;
			}
		}
		return pass_;
	}

private:
	constexpr void End(Cause cause) {
		unbounded_ = true;
		if (!pass_.ended) {
			pass_.ended = true;
			pass_.cause = cause;
			++counts_.ended[static_cast<std::uint8_t>(cause)];
		}
	}

	State state_ = State::Idle;
	Mode mode_ = Mode::Strict;
	bool unbounded_ = false;  // this pass is not paused (any more)
	double budgetMs_;
	double turnStartMs_ = 0.0;
	Finished pass_;
	Counts counts_;
};

}  // namespace obng::engine::script::script_spread
