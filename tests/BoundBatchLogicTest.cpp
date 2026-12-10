// The kept nodes of [Route] AttachBoundBatch (src/engine/scene/BoundBatchLogic.h).
#include "Check.h"
#include "engine/scene/BoundBatchLogic.h"

using namespace obng::engine::scene::bound_batch;

int main() {
	Section("The kept nodes");
	Pending p;
	bool isNew = false;
	Check(p.Keep(0x100, &isNew) && isNew && p.Size() == 1, "a node is kept");
	Check(p.Keep(0x100, &isNew) && !isNew && p.Size() == 1, "once");
	Check(p.Keep(0x200, &isNew) && isNew && p.At(0) == 0x100 && p.At(1) == 0x200, "in the order met");
	for (Handle n = 0; p.Size() < Pending::kMost; ++n) {
		p.Keep(0x1000 + n, &isNew);
	}
	Check(!p.Keep(0x9999, &isNew) && !isNew, "full: the pass is to run now");
	Check(p.Keep(0x200, &isNew) && !isNew, "a kept one is still found when full");
	p.Clear();
	Check(p.Size() == 0 && p.Keep(0x9999, &isNew) && isNew, "cleared");
	return Failures();
}
