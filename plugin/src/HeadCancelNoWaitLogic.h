#pragma once
// [Route] HeadCancelNoWait: the main thread does not wait for a head build it has cancelled (prior art:
// OblivionPerfFix's HeadCancelNoWait, knowledge/remastered-perf-fix-prior-art.md 6; measured here with [Probe]
// CancelWaits 2026-12-08: 6 QueuedHead cancels of 375 ms in all in one window, the longest 99 ms).
//
// Read 2026-12-08 in Oblivion.exe 1.2.416 and tes4decomp (IOManager.cpp:176, ModelLoader.cpp:3280, :4129): a
// reference's queued load (QueuedCharacter, a QueuedReference) is cancelled by BSTaskManager::CancelTask 0x00432130,
// which sets its state to 6 and then calls its Cancel - QueuedFile::Cancel 0x004392E0, whose loop cancels every child
// with the same CancelTask (the call at 0x0043930A, EDI the parent). A child that is running (3) or finishing (4) on
// the IO thread - a QueuedHead in TESNPC::InitHead, under the FaceGen lock - is polled with Sleep(1) until it is
// completed (5), then switched to 6 and its Cancel called. Nobody reads that head: its parent is cancelled.
//
// The route: such a child is not waited for. It and its parent get a reference each and go into a small list; the
// worker finishes the head as it does while the stock cancel sleeps (FinishTask: state 4, Finish -> the parent's
// NotifyChildFinished, state 5, out of the manager's map). On a later frame, on the main thread, a held child in
// state 5 gets the game's own CancelTask (5 -> 6, its Cancel) and both references are released, so the parent's
// destructor still runs on the main thread. What moves: the head build overlaps the rest of the reference's teardown,
// and the cancelled tasks are freed a few frames later.
//
// Held only when all of this holds (else the game's wait): the main thread; the child a QueuedHead in state 3 or 4;
// the parent a QueuedCharacter (not the player's QueuedPlayer) in state 6 with no parent of its own (its
// CheckFinished then touches nothing the teardown writes); the NPC a file's form that is not the player, with no head
// kept at +0x1D4 / +0x1D8 (InitHead clears both first: with none kept it releases nothing the main thread may hold);
// room in the list.

#include <cstdint>
#include <cstdio>

namespace obng::plugin::head_cancel {

constexpr bool Enabled(int value) { return value == 1; }

constexpr std::uint32_t kStateRunning = 3;
constexpr std::uint32_t kStateFinishing = 4;
constexpr std::uint32_t kStateCompleted = 5;
constexpr std::uint32_t kStateCanceled = 6;
constexpr std::uint32_t kPlayerBase = 0x00000007;
constexpr std::uint32_t kDynamicForms = 0xFF000000;
constexpr int kCapacity = 16;

// What the cancel of one child sees, as plain values.
struct Case {
	bool mainThread = false;
	bool childIsHead = false;
	std::uint32_t childState = 0;
	bool parentIsCharacter = false;
	std::uint32_t parentState = 0;
	bool parentHasParent = false;
	bool npcKnown = false;
	std::uint32_t npcFormId = 0;
	bool npcHeadKept = false;
	int held = 0;  // entries in the list now
};

enum class Why : std::uint8_t { kHold, kOtherThread, kNotAHead, kNotBusy, kParent, kNpc, kHeadKept, kFull };

constexpr Why Decide(const Case& c) {
	if (!c.mainThread) {
		return Why::kOtherThread;
	}
	if (!c.childIsHead) {
		return Why::kNotAHead;
	}
	if (c.childState != kStateRunning && c.childState != kStateFinishing) {
		return Why::kNotBusy;
	}
	if (!c.parentIsCharacter || c.parentState != kStateCanceled || c.parentHasParent) {
		return Why::kParent;
	}
	if (!c.npcKnown || c.npcFormId == kPlayerBase || c.npcFormId >= kDynamicForms) {
		return Why::kNpc;
	}
	if (c.npcHeadKept) {
		return Why::kHeadKept;
	}
	if (c.held >= kCapacity) {
		return Why::kFull;
	}
	return Why::kHold;
}

// What to do with a held child on a later frame, by its state: still with the worker, ready for the game's cancel
// (completed), or already switched by someone else (only our references are left to release).
enum class Later : std::uint8_t { kWait, kFinish, kReleaseOnly };

constexpr Later DecideLater(std::uint32_t childState) {
	return childState == kStateCompleted ? Later::kFinish : childState > kStateCompleted ? Later::kReleaseOnly : Later::kWait;
}

struct Counts {
	unsigned long long seen = 0;      // QueuedHead children that were running or finishing at their cancel, main thread
	unsigned long long held = 0;      // not waited for
	unsigned long long finished = 0;  // given the game's cancel later
	unsigned long long released = 0;  // found switched by someone else
	unsigned long long waited[8] = {};  // left to the game's wait, by Why
	unsigned long long heldTicks = 0;  // from the hold to the finish, summed
	unsigned long long longestTicks = 0;
};

inline int FormatSummary(const Counts& c, int holding, double ticksPerMs, char* out, std::size_t size) {
	const unsigned long long left = c.waited[static_cast<int>(Why::kParent)] + c.waited[static_cast<int>(Why::kNpc)] +
	                                c.waited[static_cast<int>(Why::kHeadKept)] + c.waited[static_cast<int>(Why::kFull)];
	const double ms = ticksPerMs > 0.0 ? static_cast<double>(c.heldTicks) / ticksPerMs : 0.0;
	const double longest = ticksPerMs > 0.0 ? static_cast<double>(c.longestTicks) / ticksPerMs : 0.0;
	return std::snprintf(out, size,
	                     "Route: head cancel no wait - since the start %llu head builds cancelled while busy: %llu not waited for (%llu finished later, "
	                     "%llu found finished, %d held now; the builds ran on for %.1f ms in all, the longest %.1f ms), %llu left to the game's wait "
	                     "(parent %llu, NPC %llu, a head kept %llu, list full %llu)",
	                     c.seen, c.held, c.finished, c.released, holding, ms, longest, left, c.waited[static_cast<int>(Why::kParent)],
	                     c.waited[static_cast<int>(Why::kNpc)], c.waited[static_cast<int>(Why::kHeadKept)], c.waited[static_cast<int>(Why::kFull)]);
}

}  // namespace obng::plugin::head_cancel
