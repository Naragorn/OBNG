#pragma once
// [Route] GridMovePauseAhead: the grid's move asks for the loader's pause a frame or more before it runs, so that
// the main thread does not stand waiting for the loader's running task (the plugin's GridMovePauseAhead.cpp).
//
// Read 2026-12-09 (tes4decomp TES.cpp:2046, IOManager.cpp:882 / :995; Oblivion.exe 1.2.416):
// TES::UpdateCurrentGridCell 0x00444FB0, __thiscall(tes, const NiPoint3* position, bool), RET 8, runs once a frame
// from the game's loop (the call at 0x0040DD98, the player's position; see "Only the frame's own update" below).
// With the position still inside the load distance of the grid's centre cell - |x - 4096 * gridX - 2048| under 4096
// (3072 with uGridsToLoad 3) on both axes, the position's parts rounded to integers first - it queues the next row
// and returns. Past it, it pauses the IO manager (IOManager::Pause 0x00432860 -> BSTaskManager::Pause 0x004322B0),
// shifts both grids, attaches the new cells and resumes: cells are unloaded and tasks cancelled in between, so the
// loader must stand. The pause waits, without a timeout, until every IO thread has ended its running task.
// Measured ([Probe] HitchWatch and [Timed], the flight round the Imperial City, runs
// obng-profile-ic-flight/20261209-125846 and -130432): the move at 19.0 s 20.6 and 35.2 ms with its attach 5.9 and
// 8.5 - the main thread standing in the pause from 18 to 27 ms of the step -, at 27.8 s 20.3 - 26.7 ms with an
// attach of 3.1 - 3.4.
//
// What changes (class B: the same pause and the same move, the wait moved off the main thread): when the position
// has crossed, a helper thread makes the game's own pause call and the frame's update gets the last position from
// before the crossing - for the game the player has not arrived yet. When the helper's pause stands (or after
// kMostFramesHeld frames, then waiting as the game does) the update gets the real position; its own pause call
// takes the helper's over and returns at once, and the game's resume ends it as always. Any other pause call that
// comes in between takes the helper's over the same way. A pause nobody takes over within kOrphanMs is resumed by
// the helper; after kMostOrphans of those in a row the route stops asking for the session.
// Only a move that would wait is held: the route first looks whether every IO thread stands between two tasks (its
// pause semaphore is free), and then the move runs at once as in the game. Measured 2026-12-09, three flights each:
// with every move held a frame (55 a flight, all taken over after one frame, none waited) the flight had 9 / 5 / 4
// frames of 33 ms or more against 3 / 3 / 2 without the route - why is not known -, so the common case stays the
// game's.
//
// Only the frame's own update is held (2026-12-20, GitHub issue 1: a fast travel that never ended). The function
// has six call sites (read in the bytes of Oblivion.exe 1.2.416, every E8 to 0x00444FB0; names from tes4decomp):
//   0x0040DD98  the game's loop, once a frame outside menus, the player's position (Main.cpp:2543) - the one held
//   0x0040DD31  the game's loop, the player stepped into a cell that is not loaded (Main.cpp:2531)
//   0x00445641  TES::LoadInterior 0x004455E0          0x00445BA2  TES::LeaveInterior 0x00445A10
//   0x00446238  TES::TestAllCells 0x00445DF0          0x00462F89  the save load 0x00462B20
// The other five place the player somewhere and go on as if the grid stood there when the call returns: a fast
// travel (PlayerCharacter::FastTravel 0x0066F420 -> PositionPlayer 0x0066EAF0 -> LeaveInterior) then loads the
// queued models, starts the fade that closes its Loading menu and returns. Held with the old position, that call
// moved nothing; the frame's update moved the grid some frames later, a move of many cells, whose
// TES::InitModelsToLoad 0x004430F0 opened a Loading menu that nothing closes (no fade follows it). Measured with
// 0.1.3's OBNG.dll (artifacts/shadow/win/obng-fast-travel-busy/20261220-075659, people placed in the travel's frame
// so that the loader is in a task): one move held, the travel's; after it a second load whose Loading menu stayed
// up for the 30 s to the next travel.
// A kept position is from before a crossing only until the grid moves: after a move it is dropped and the next
// update inside the grid's centre cell keeps a new one.
// 64-bit clean: plain values.
//
// [Route] GridMoveWaitCells=1 (2027-01-02): the move waits for its cells. Read: at a crossing the move asks
// ExteriorCellLoader::QueuedCellCount 0x004BDDA0 (call at 0x00445213, the loader [0x00B35B90]); while a cell is still
// queued it opens the Loading menu (0x00440C40, a picture of its own, the sounds stopped), cancels the grid's tasks and
// loads what is missing on the main thread. The cells are queued when the player is over a border and the move comes
// half a cell later: at 1200 units a second 1.7 s, which Better Cities' Bravil does not always keep. Measured
// ([Timed], the flight over Open Bravil, run u1t): such a step took 40.6 ms and drew two frames, the first the menu's.
// The route gives the frame's update the position from before the crossing, as for the pause, until the queue is empty or
// the player is kMostBeyond units past the line. The grid reaches two and a half cells from its middle, the line is one
// cell from it: the player stays well inside. The pause is asked for afterwards.
#include <cstdint>

namespace obng::engine::loading::grid_move_pause {

constexpr std::int32_t kNoGrid = 0x7FFFFFFF;
constexpr std::uint32_t kMostFramesHeld = 6;   // 67 ms at 90 Hz: a loader task is 20 - 35 ms at the worst measured
constexpr std::uint32_t kOrphanMs = 150;       // the next frame's update takes the pause over; a long frame is 45 ms
constexpr std::uint32_t kMostOrphans = 3;

// The return address of the frame's own update: the instruction after the call at 0x0040DD98 (read: mov ecx,
// [0x00B333A0]; push 1; add eax,0x2C; push eax; call 0x00444FB0, after the menu-mode test 0x00578F60 and the player's
// byte +0x7F8; tes4decomp Main.cpp:2541 - 2543). A caller reached through another plugin's detour of the entry has
// another return address and is left to the game.
constexpr std::uint32_t kFrameUpdateReturn = 0x0040DD9D;
constexpr bool IsFrameUpdate(std::uint32_t returnAddress) { return returnAddress == kFrameUpdateReturn; }

// The game's own test, the position already rounded as it rounds it.
constexpr bool Crossed(std::int32_t x, std::int32_t y, std::int32_t gridX, std::int32_t gridY, std::uint32_t gridsToLoad) {
	if (gridX == kNoGrid || gridY == kNoGrid) {
		return false;  // the first placement: not a move
	}
	const std::int64_t distance = gridsToLoad == 3 ? 3072 : 4096;
	const std::int64_t offsetX = static_cast<std::int64_t>(x) - 4096 * static_cast<std::int64_t>(gridX) - 2048;
	const std::int64_t offsetY = static_cast<std::int64_t>(y) - 4096 * static_cast<std::int64_t>(gridY) - 2048;
	const std::int64_t awayX = offsetX < 0 ? -offsetX : offsetX, awayY = offsetY < 0 ? -offsetY : offsetY;
	return !(distance - awayX > 0 && distance - awayY > 0);
}

// How far the position still is from the crossing, in units, on the nearer axis (0 or less: crossed). And whether a
// move is near: within kNearUnits or four frames of the last frame's way. The frame of a move is the long one, so
// work that can wait a frame keeps out of it ([Route] SoundAttachSpread does not run its kept attaches then).
constexpr std::int64_t kNearUnits = 96;

constexpr std::int64_t RoomLeft(std::int32_t x, std::int32_t y, std::int32_t gridX, std::int32_t gridY, std::uint32_t gridsToLoad) {
	if (gridX == kNoGrid || gridY == kNoGrid) {
		return 1 << 20;
	}
	const std::int64_t distance = gridsToLoad == 3 ? 3072 : 4096;
	const std::int64_t offsetX = static_cast<std::int64_t>(x) - 4096 * static_cast<std::int64_t>(gridX) - 2048;
	const std::int64_t offsetY = static_cast<std::int64_t>(y) - 4096 * static_cast<std::int64_t>(gridY) - 2048;
	const std::int64_t awayX = offsetX < 0 ? -offsetX : offsetX, awayY = offsetY < 0 ? -offsetY : offsetY;
	return distance - (awayX > awayY ? awayX : awayY);
}

constexpr bool Near(std::int64_t roomLeft, std::int64_t movedLastFrame) {
	const std::int64_t ahead = 4 * (movedLastFrame < 0 ? -movedLastFrame : movedLastFrame);
	return roomLeft < (ahead > kNearUnits ? ahead : kNearUnits);
}

enum class State : std::uint8_t { Idle, Requested, Acquired };
constexpr std::int64_t kMostBeyond = 1536;  // units past the line a move waits for its cells

enum class Update : std::uint8_t { Real, RequestAndHold, Hold, HoldForCells };

struct Facts {
	bool on = false;            // the route asks (not stopped after orphans)
	bool crossed = false;
	State state = State::Idle;
	bool pauseFree = false;     // nobody holds the loader's pause
	bool loaderBusy = false;    // an IO thread is in a task: the game's pause would wait
	bool havePosition = false;  // a position from before the crossing is kept
	std::uint32_t framesHeld = 0;
	bool frameUpdate = false;   // the call is the frame's own update (IsFrameUpdate), not a travel's, a door's, a load's
	bool cellsQueued = false;   // GridMoveWaitCells: a cell is still being loaded in the background
	std::int64_t beyond = 0;    // units past the crossing's line
};

// What this frame's update gets.
constexpr Update Decide(const Facts& f) {
	if (!f.crossed || !f.havePosition || !f.frameUpdate) {
		return Update::Real;
	}
	if (f.cellsQueued && f.state == State::Idle && f.beyond < kMostBeyond) {
		return Update::HoldForCells;
	}
	if (!f.on) {
		return Update::Real;
	}
	switch (f.state) {
	case State::Idle: return f.pauseFree && f.loaderBusy ? Update::RequestAndHold : Update::Real;
	case State::Requested: return f.framesHeld < kMostFramesHeld ? Update::Hold : Update::Real;
	case State::Acquired: return Update::Real;
	}
	return Update::Real;
}

// Whether the old rule, which looked at no caller, would have held this move of another caller: the case that left
// a fast travel in its Loading menu. Counted for the summary; such a move always runs the game's way.
constexpr bool OtherCallerWouldHaveHeld(Facts f) {
	if (f.frameUpdate) {
		return false;
	}
	f.frameUpdate = true;
	return Decide(f) != Update::Real;
}

// Whether the route keeps asking after a pause nobody took over (`orphansInARow` with this one).
constexpr bool StaysOn(std::uint32_t orphansInARow) { return orphansInARow < kMostOrphans; }

}  // namespace obng::engine::loading::grid_move_pause
