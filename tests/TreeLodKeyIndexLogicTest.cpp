// The set of cells with distant trees (src/engine/render/TreeLodKeyIndexLogic.h).
#include "Check.h"
#include "engine/render/TreeLodKeyIndexLogic.h"

using namespace obng::engine::render::tree_lod_key_index;

int main() {
	Section("A key no list holds is not walked for");
	Index index;
	Check(!index.Removing(0x00050003) && index.Totals().skipped == 1, "never added: no walk");
	index.Adding(0x00050003);
	index.Adding(0x00050003);  // a second tree kind in the same cell
	Check(index.Has(0x00050003) && index.Totals().added == 2, "added, once in the set");
	Check(index.Removing(0x00050003) && index.Totals().walked == 1, "added: the game's walk runs");
	Check(!index.Has(0x00050003) && !index.Removing(0x00050003), "after it the key is out: the next removal is no walk");
	index.Adding(0xFFFF0001);
	Check(!index.Removing(0x0001FFFF) && index.Removing(0xFFFF0001), "keys are told apart");

	Section("The check");
	index.Checked(true, true);
	index.Checked(true, false);   // the set says there, no list holds it: only a walk for nothing
	index.Checked(false, false);
	Check(index.Totals().checked == 3 && index.Totals().mismatches == 0, "no mismatch while the set never says 'not there' for a held key");
	index.Checked(false, true);
	Check(index.Totals().mismatches == 1, "a held key the set does not know is a mismatch");
	return Failures();
}
