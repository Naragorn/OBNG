// [Route] HeadCancelNoWait (plugin/src/HeadCancelNoWaitLogic.h): which cancelled head build is not waited for, what
// happens to a held one later, and the summary line.

#include "Check.h"
#include "HeadCancelNoWaitLogic.h"

#include <cstring>
#include <initializer_list>

namespace hc = obng::plugin::head_cancel;

namespace {

hc::Case Good() {
	hc::Case c;
	c.mainThread = true;
	c.childIsHead = true;
	c.childState = hc::kStateRunning;
	c.parentIsCharacter = true;
	c.parentState = hc::kStateCanceled;
	c.npcKnown = true;
	c.npcFormId = 0x0001C458;
	return c;
}

void Decisions() {
	Section("The key");
	Check(!hc::Enabled(0) && hc::Enabled(1) && !hc::Enabled(2), "1 on, anything else off");

	Section("Held: a running or finishing head of a cancelled character");
	Check(hc::Decide(Good()) == hc::Why::kHold, "running");
	hc::Case c = Good();
	c.childState = hc::kStateFinishing;
	Check(hc::Decide(c) == hc::Why::kHold, "finishing");
	c = Good();
	c.held = hc::kCapacity - 1;
	Check(hc::Decide(c) == hc::Why::kHold, "the last free place");

	Section("Left to the game's wait");
	c = Good();
	c.mainThread = false;
	Check(hc::Decide(c) == hc::Why::kOtherThread, "another thread");
	c = Good();
	c.childIsHead = false;
	Check(hc::Decide(c) == hc::Why::kNotAHead, "a model, a texture");
	for (const std::uint32_t state : {0u, 1u, 2u, 5u, 6u}) {
		c = Good();
		c.childState = state;
		Check(hc::Decide(c) == hc::Why::kNotBusy, "a child the cancel does not wait for anyway");
	}
	c = Good();
	c.parentIsCharacter = false;
	Check(hc::Decide(c) == hc::Why::kParent, "the player's load, any other parent");
	c = Good();
	c.parentState = hc::kStateCompleted;
	Check(hc::Decide(c) == hc::Why::kParent, "a parent that is not cancelled");
	c = Good();
	c.parentHasParent = true;
	Check(hc::Decide(c) == hc::Why::kParent, "a parent with a parent of its own");
	c = Good();
	c.npcKnown = false;
	Check(hc::Decide(c) == hc::Why::kNpc, "no NPC on the task");
	c = Good();
	c.npcFormId = hc::kPlayerBase;
	Check(hc::Decide(c) == hc::Why::kNpc, "the player's NPC");
	c = Good();
	c.npcFormId = 0xFF000812;
	Check(hc::Decide(c) == hc::Why::kNpc, "a form made in play");
	c = Good();
	c.npcHeadKept = true;
	Check(hc::Decide(c) == hc::Why::kHeadKept, "the NPC keeps a head the build would release");
	c = Good();
	c.held = hc::kCapacity;
	Check(hc::Decide(c) == hc::Why::kFull, "the list is full");

	Section("A held child later");
	Check(hc::DecideLater(hc::kStateRunning) == hc::Later::kWait && hc::DecideLater(hc::kStateFinishing) == hc::Later::kWait, "still with the worker");
	Check(hc::DecideLater(hc::kStateCompleted) == hc::Later::kFinish, "completed: the game's cancel");
	Check(hc::DecideLater(hc::kStateCanceled) == hc::Later::kReleaseOnly, "switched by someone else: only the references");
}

void Summary() {
	Section("The summary line");
	hc::Counts c;
	c.seen = 7;
	c.held = 5;
	c.finished = 4;
	c.released = 0;
	c.waited[static_cast<int>(hc::Why::kHeadKept)] = 2;
	c.heldTicks = 3000;
	c.longestTicks = 990;
	char line[600];
	hc::FormatSummary(c, 1, 10.0, line, sizeof(line));
	Check(std::strstr(line, "7 head builds cancelled while busy: 5 not waited for (4 finished later, 0 found finished, 1 held now") != nullptr, "the counts");
	Check(std::strstr(line, "300.0 ms in all, the longest 99.0 ms") != nullptr, "the builds' time after the cancel");
	Check(std::strstr(line, "2 left to the game's wait (parent 0, NPC 0, a head kept 2, list full 0)") != nullptr, "why the game waited");
}

}  // namespace

int main() {
	Decisions();
	Summary();
	return Failures();
}
