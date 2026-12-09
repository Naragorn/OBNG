// What a stream's destructor does about the cleanup lock on the main thread (src/engine/streaming/StreamCleanupLogic.h).
#include "Check.h"
#include "engine/streaming/StreamCleanupLogic.h"

using namespace obng::engine::streaming::cleanup;

int main() {
	Section("The lock is free: the game's own way, whatever the stream holds");
	Check(Decide(true, 0, 0) == Destructor::OwnWay && Decide(true, 3, 0) == Destructor::OwnWay && Decide(true, 3, kMostKept) == Destructor::OwnWay, "own way");

	Section("The lock is held by another thread");
	Check(Decide(false, 0, 0) == Destructor::Skip && Decide(false, 0, kMostKept) == Destructor::Skip, "nothing to let go of: the lock is not needed");
	Check(Decide(false, 1, 0) == Destructor::Defer && Decide(false, 4, kMostKept - 4) == Destructor::Defer, "objects and room: kept for later");
	Check(Decide(false, 1, kMostKept) == Destructor::OwnWay && Decide(false, 5, kMostKept - 4) == Destructor::OwnWay, "no room for all of them: the game's wait");

	Section("The kept objects");
	Kept kept;
	Check(kept.Size() == 0, "empty at first");
	bool all = true;
	for (std::size_t i = 0; i < kMostKept; ++i) {
		all = all && kept.Add(1000 + i);
	}
	Check(all && kept.Size() == kMostKept && !kept.Add(1) && kept.Size() == kMostKept, "full at the most, one more refused");
	Check(kept.At(0) == 1000 && kept.At(kMostKept - 1) == 1000 + kMostKept - 1, "in the order added");
	kept.DropLast();
	Check(kept.Size() == kMostKept - 1 && kept.At(kept.Size() - 1) == 1000 + kMostKept - 2, "the last one dropped");
	kept.Clear();
	kept.DropLast();
	Check(kept.Size() == 0, "nothing to drop from an empty one");
	Check(kept.Size() == 0 && kept.Add(7) && kept.At(0) == 7, "cleared and used again");
	return Failures();
}
