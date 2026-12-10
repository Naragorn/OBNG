// The script pass's state of [Route] ScriptSpread (src/engine/script/ScriptSpreadLogic.h).
#include "Check.h"
#include "engine/script/ScriptSpreadLogic.h"

using namespace obng::engine::script::script_spread;

int main() {
	Section("Who runs the pass");
	Spread s(2.0);
	Check(s.OnPassCall(false, true, false) == PassCall::Original, "the route off: the game's own call");
	Check(s.OnPassCall(true, false, false) == PassCall::Original, "another thread: the game's own call");
	Check(s.OnPassCall(true, true, true) == PassCall::Original, "a call from inside the pass: the game's own call");
	Check(s.OnPassCall(true, true, false) == PassCall::Start, "the main thread: a new pass on the fiber");

	Section("A pass inside its budget");
	s.BeginTurn(100.0, false);
	Check(s.state() == State::Running && !s.PauseHere(101.9, 1), "under the budget: no pause");
	Check(!s.PauseHere(103.0, 0), "over the budget outside a quest's script: no pause");
	Finished f = s.PassDone();
	Check(s.state() == State::Idle && !f.spread && f.frames == 1 && s.counts().passes == 1 && s.counts().spread == 0, "done in its frame");

	Section("A pass over three frames");
	s.BeginTurn(200.0, false);
	Check(s.PauseHere(202.0, 1) && s.state() == State::Paused, "the budget reached inside a quest's script: paused");
	Check(!s.PauseHere(203.0, 1), "a paused pass is not paused again");
	Check(s.OnPassCall(true, true, false) == PassCall::Resume, "the next frame's call resumes it");
	s.BeginTurn(211.0, false);
	Check(!s.PauseHere(212.0, 2) && s.PauseHere(213.5, 2), "the budget counts from the turn's begin");
	s.BeginTurn(222.0, false);
	f = s.PassDone();
	Check(f.spread && f.frames == 3 && f.pauses == 2 && !f.ended, "three frames, two pauses, not ended early");
	Check(s.counts().spread == 1 && s.counts().pauses == 2 && s.counts().mostFrames == 3 && s.counts().passes == 2, "counted");

	Section("A paused pass run to its end");
	s.BeginTurn(300.0, false);
	Check(!s.MustEnd(true, false, Cause::OtherScript), "a running pass has nothing to end");
	Check(s.PauseHere(303.0, 1), "paused");
	Check(!s.MustEnd(false, false, Cause::CellList), "another thread does not end it");
	Check(!s.MustEnd(true, true, Cause::CellList), "the pass's own fiber does not end it");
	Check(s.MustEnd(true, false, Cause::GridMove) && s.state() == State::Running, "the main fiber before the grid's move: run now");
	Check(!s.PauseHere(999.0, 1), "...without a budget");
	Check(!s.MustEnd(true, false, Cause::Save), "...and once");
	f = s.PassDone();
	Check(f.ended && f.cause == Cause::GridMove && f.frames == 2 && s.counts().ended[static_cast<int>(Cause::GridMove)] == 1, "the cause kept");

	Section("Menu mode");
	s.BeginTurn(400.0, true);
	Check(!s.PauseHere(450.0, 1), "a pass begun in menu mode is never paused");
	s.PassDone();
	s.BeginTurn(500.0, false);
	Check(s.PauseHere(503.0, 1), "paused in play");
	s.BeginTurn(511.0, true);
	Check(!s.PauseHere(600.0, 1), "resumed in menu mode: to its end");
	f = s.PassDone();
	Check(f.ended && f.cause == Cause::Menu && s.counts().ended[static_cast<int>(Cause::Menu)] == 1, "counted as ended by menu mode");
	s.BeginTurn(700.0, false);
	Check(s.PauseHere(702.5, 1), "the pass after it has its budget again");
	s.MustEnd(true, false, Cause::OtherScript);
	s.PassDone();

	Section("Other runs beside a paused pass");
	Spread n(2.0, Mode::Nested);
	n.BeginTurn(0.0, false);
	Check(n.PauseHere(2.5, 1), "paused");
	Check(!n.MustEnd(true, false, Cause::OtherScript) && n.state() == State::Paused && n.counts().nested == 1, "another script's run goes ahead, counted");
	Check(!n.MustEnd(true, false, Cause::CellList, 1) && n.counts().letThrough == 1, "a change inside that run cannot end the pass: let through, counted");
	Check(n.MustEnd(true, false, Cause::CellList, 0), "a change outside any run ends it");
	n.PassDone();
	Spread strict(2.0, Mode::Strict);
	strict.BeginTurn(0.0, false);
	strict.PauseHere(2.5, 1);
	Check(strict.MustEnd(true, false, Cause::OtherScript) && strict.counts().nested == 0, "strict: another script's run ends it");
	strict.PassDone();

	Section("A pass that changes a drawn reference");
	Spread w(2.0);
	w.WorldChanged();
	Check(w.counts().closed == 0, "nothing running: nothing closed");
	w.BeginTurn(0.0, false);
	Check(w.PauseHere(2.5, 1), "computing: paused");
	w.BeginTurn(11.0, false);
	w.WorldChanged();
	w.WorldChanged();
	Check(!w.PauseHere(99.0, 1) && w.counts().closed == 1, "after its first change it is not paused again, counted once");
	Finished wf = w.PassDone();
	Check(wf.spread && wf.frames == 2 && !wf.ended, "what was spread before stays spread");
	w.BeginTurn(20.0, false);
	Check(w.PauseHere(22.5, 1), "the next pass is paused again");
	w.MustEnd(true, false, Cause::Menu);
	w.PassDone();

	Section("The budget's setting");
	Check(BudgetOf(0) == kLeastBudgetMs && BudgetOf(-3) == kLeastBudgetMs && BudgetOf(2) == 2.0 && BudgetOf(500) == kMostBudgetMs, "held between half a millisecond and twenty");
	Check(CauseName(Cause::CellList)[0] == 'a' && CauseName(Cause::kCount)[0] == '?', "the causes have names");
	return Failures();
}
