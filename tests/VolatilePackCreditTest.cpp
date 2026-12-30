// When a volatile record gets buffers of its own and when it loses them (src/engine/render/VolatilePackCredit.h).

#include "Check.h"
#include "engine/render/VolatilePackCredit.h"

using namespace obng::engine::render::volatile_pack;

namespace {

// Plays a draw pattern the way the plugin does: a record in the ring moves out when its credit is earned, one with
// its own buffers moves back when it is spent. Counts the packs that ran in the record's own buffers.
struct Record {
	Credit credit;
	bool own = false;
	int ownPacks = 0;
	int skipped = 0;
	int moves = 0;

	void Draw(bool redundant) {
		if (!own) {
			credit.Count(redundant);
			if (credit.Earned()) {
				own = true;
				++moves;
				++ownPacks;  // the first pack into the new buffers
				credit.Count(false);
			}
			return;
		}
		credit.Count(redundant);
		if (redundant) {
			++skipped;
		} else if (credit.Spent()) {
			own = false;
			++moves;
		} else {
			++ownPacks;
		}
	}
};

void TestBounds() {
	Section("The credit's two ends");
	Credit credit;
	Check(credit.Spent() && !credit.Earned(), "a new record has none");
	credit.Count(false);
	Check(credit.Spent(), "it does not fall below nothing");
	for (int i = 0; i < kCreditToOwn - 1; ++i) {
		credit.Count(true);
	}
	Check(!credit.Earned() && !credit.Spent(), "one short of the full credit");
	credit.Count(true);
	Check(credit.Earned(), "earned");
	credit.Count(true);
	Check(credit.Earned(), "and no higher");
	credit.Count(false);
	Check(!credit.Earned() && !credit.Spent(), "one repack costs a part of it");
	for (int i = 0; i < kCreditToOwn / kRepackPrice - 1; ++i) {
		credit.Count(false);
	}
	Check(credit.Spent(), "a run of repacks costs all of it");
}

void TestPatterns() {
	Section("Draw patterns of a head");
	Record still;
	for (int i = 0; i < 10000; ++i) {
		still.Draw(true);
	}
	Check(still.own && still.moves == 1 && still.ownPacks == 1 && still.skipped == 10000 - kCreditToOwn, "a settled head: one pack, the rest skipped");

	Record reloaded;
	for (int i = 0; i < 10000; ++i) {
		reloaded.Draw(false);
	}
	Check(!reloaded.own && reloaded.ownPacks == 0 && reloaded.moves == 0, "a layout that changes at every draw: never out of the ring");

	Record passes;
	for (int frame = 0; frame < 2000; ++frame) {
		for (int draw = 0; draw < 12; ++draw) {
			passes.Draw(draw != 0 && draw != 6);  // six draws a layout, two layouts a frame
		}
	}
	Check(!passes.own && passes.ownPacks == 0, "two layouts in turn, several draws each: never out of the ring");

	Record resting;
	for (int i = 0; i < 28000; ++i) {
		resting.Draw(i % 28 != 0);
	}
	Check(resting.own && resting.moves == 1 && resting.skipped > 26000, "a resting face that changes now and then keeps its buffers");
}

void TestLosesAndEarnsAgain() {
	Section("A head that walks into Reloaded's shadows and out again");
	Record head;
	for (int i = 0; i < 1000; ++i) {
		head.Draw(true);
	}
	const int before = head.ownPacks;
	for (int i = 0; i < 1000; ++i) {
		head.Draw(false);
	}
	Check(!head.own && head.ownPacks - before < kCreditToOwn / kRepackPrice, "back in the ring after a handful of packs");
	for (int i = 0; i < 1000; ++i) {
		head.Draw(true);
	}
	Check(head.own && head.moves == 3, "and out of it again once it is settled");
}

}  // namespace

int main() {
	TestBounds();
	TestPatterns();
	TestLosesAndEarnsAgain();
	return Failures();
}
