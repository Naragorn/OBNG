// The grid's move with the pause asked for ahead (src/engine/loading/GridMovePauseLogic.h).
#include "Check.h"
#include "engine/loading/GridMovePauseLogic.h"

using namespace obng::engine::loading::grid_move_pause;

int main() {
	Section("Crossed: past the load distance of the grid's centre cell on either axis");
	// The grid's centre cell (3, -2) spans x 12288 .. 16384, its middle 14336; y -8192 .. -4096, its middle -6144.
	Check(!Crossed(14336, -6144, 3, -2, 5), "the middle of the cell");
	Check(!Crossed(14336 + 4095, -6144, 3, -2, 5) && Crossed(14336 + 4096, -6144, 3, -2, 5), "x: 4095 away not yet, 4096 away crossed");
	Check(!Crossed(14336, -6144 - 4095, 3, -2, 5) && Crossed(14336, -6144 - 4096, 3, -2, 5), "y, the other way");
	Check(!Crossed(14336 - 3071, -6144, 3, -2, 3) && Crossed(14336 - 3072, -6144, 3, -2, 3), "with three grids the distance is 3072");
	Check(Crossed(14336 + 5000, -6144 + 5000, 3, -2, 5), "both axes");
	Check(!Crossed(999999, 999999, kNoGrid, 0, 5) && !Crossed(999999, 999999, 0, kNoGrid, 5), "no grid yet: the first placement is not a move");
	Check(Crossed(2147483647, 0, -500000, 0, 5), "far values do not wrap");

	Section("Near a move");
	Check(RoomLeft(14336, -6144, 3, -2, 5) == 4096 && RoomLeft(14336 + 4000, -6144 + 100, 3, -2, 5) == 96, "the room left on the nearer axis");
	Check(RoomLeft(14336 + 4096, -6144, 3, -2, 5) == 0 && Crossed(14336 + 4096, -6144, 3, -2, 5), "no room left is the crossing");
	Check(RoomLeft(0, 0, kNoGrid, 0, 5) > 100000, "no grid: far");
	Check(Near(95, 0) && !Near(96, 0) && !Near(4000, 3), "within the fixed margin when slow");
	Check(Near(99, 25) && !Near(100, 25) && Near(99, -25), "within four frames' way when fast");
	Check(Near(0, 0) && Near(-500, 0), "crossed is near");

	Section("What a frame's update gets");
	Facts f{true, true, State::Idle, true, true, true, 0, true};
	Check(Decide(f) == Update::RequestAndHold, "crossed, nothing asked, the pause free, the loader in a task: asked, the old position");
	f.loaderBusy = false;
	Check(Decide(f) == Update::Real, "the loader between tasks: the game's way, it would not wait");
	f.loaderBusy = true;
	f.pauseFree = false;
	Check(Decide(f) == Update::Real, "somebody holds the pause: the game's way");
	f = Facts{true, true, State::Requested, true, true, true, 1, true};
	Check(Decide(f) == Update::Hold, "asked and not standing yet: the old position again");
	f.framesHeld = kMostFramesHeld;
	Check(Decide(f) == Update::Real, "held long enough: the real position, the game waits");
	f = Facts{true, true, State::Acquired, false, true, true, 2, true};
	Check(Decide(f) == Update::Real, "the pause stands: the real position");
	f = Facts{true, false, State::Requested, true, true, true, 1, true};
	Check(Decide(f) == Update::Real, "not crossed (gone back): the real position");
	f = Facts{true, true, State::Idle, true, true, false, 0, true};
	Check(Decide(f) == Update::Real, "no position from before kept: the game's way");
	f = Facts{false, true, State::Idle, true, true, true, 0, true};
	Check(Decide(f) == Update::Real, "stopped: the game's way");

	Section("Only the frame's own update is held");
	Check(IsFrameUpdate(0x0040DD9D), "the return address of the loop's call at 0x0040DD98");
	Check(!IsFrameUpdate(0x0040DD36) && !IsFrameUpdate(0x00445646) && !IsFrameUpdate(0x00445BA7) && !IsFrameUpdate(0x0044623D) && !IsFrameUpdate(0x00462F8E),
	      "not the loop's other call, LoadInterior's, LeaveInterior's, TestAllCells' or the save load's");
	Check(!IsFrameUpdate(0) && !IsFrameUpdate(0x0040DD98), "not another plugin's thunk, not the call's own address");
	f = Facts{true, true, State::Idle, true, true, true, 0, false};
	Check(Decide(f) == Update::Real, "a travel's move with the loader in a task: the real position (the old rule held it)");
	Check(OtherCallerWouldHaveHeld(f), "counted as a move the old rule would have held");
	f.loaderBusy = false;
	Check(Decide(f) == Update::Real && !OtherCallerWouldHaveHeld(f), "the loader between tasks: the game's way under either rule");
	f = Facts{true, true, State::Requested, true, true, true, 1, false};
	Check(Decide(f) == Update::Real, "a travel while the frame's pause is asked for: the real position, its pause takes the helper's over");
	f = Facts{true, true, State::Acquired, false, true, true, 2, false};
	Check(Decide(f) == Update::Real && !OtherCallerWouldHaveHeld(f), "a travel while the pause stands: the real position");
	f = Facts{true, true, State::Idle, true, true, true, 0, true};
	Check(!OtherCallerWouldHaveHeld(f), "the frame's own update is not another caller's");
	Check(Decide(Facts{}) == Update::Real, "nothing known: the game's way");

	Section("A move waits for its cells (GridMoveWaitCells)");
	f = Facts{true, true, State::Idle, true, false, true, 0, true, true, 10};
	Check(Decide(f) == Update::HoldForCells, "a cell is still queued: the old position");
	f.loaderBusy = true;
	Check(Decide(f) == Update::HoldForCells, "the loader in a task for it: no pause asked for, it would stop the very load");
	f.beyond = kMostBeyond;
	Check(Decide(f) == Update::RequestAndHold, "too far past the line: the pause, then the move as the game has it");
	f.cellsQueued = false;
	f.beyond = 10;
	Check(Decide(f) == Update::RequestAndHold, "the cells are there: the pause as before");
	f = Facts{false, true, State::Idle, true, false, true, 0, true, true, 10};
	Check(Decide(f) == Update::HoldForCells, "the pauses given up: the cells are waited for all the same");
	f = Facts{true, true, State::Idle, true, false, true, 0, false, true, 10};
	Check(Decide(f) == Update::Real, "a travel never waits");
	f = Facts{true, true, State::Idle, true, false, false, 0, true, true, 10};
	Check(Decide(f) == Update::Real, "no position from before kept: the game's way");
	f = Facts{true, true, State::Requested, true, true, true, 1, true, true, 10};
	Check(Decide(f) == Update::Hold, "a pause asked for already: its own rule");

	Section("Pauses nobody took over");
	Check(StaysOn(1) && StaysOn(kMostOrphans - 1) && !StaysOn(kMostOrphans), "the route stops asking after so many in a row");
	return Failures();
}
