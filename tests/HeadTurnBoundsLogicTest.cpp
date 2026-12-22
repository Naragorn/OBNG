// The head turn's update of the head's parts ([Route] HeadTurnBounds, src/engine/scene/HeadTurnBoundsLogic.h) against
// the original's loop, over a small tree whose bounds are merged as NiNode::UpdateWorldBound 0x0070A360 does.
#include "Check.h"
#include "engine/scene/HeadTurnBoundsLogic.h"

#include <cstdint>
#include <map>
#include <vector>

using namespace obng::engine::scene;
using head_turn::Handle;
using head_turn::Work;

namespace {

struct Object {
	Handle parent = 0;
	bool node = true;  // a plain NiNode: the flat run rebuilds its bound
	std::vector<Handle> slots;
	std::uint32_t used = 0;  // +0xB8, the loop's end
	int bound = 0;           // what the last merge gave: a number that depends on every child's
	int own = 0;             // a leaf's bound after its update
};

struct FakePort {
	std::map<Handle, Object> all;
	std::vector<Handle> updated;
	int passes = 0;
	float time = -1.0f;
	bool controllers = false;

	std::uint32_t Used(Handle n) { return all[n].used; }
	std::uint32_t Slots(Handle n) { return static_cast<std::uint32_t>(all[n].slots.size()); }
	Handle Child(Handle n, std::uint32_t i) { return all[n].slots[i]; }
	Handle Parent(Handle h) { return all[h].parent; }
	bool PlainNode(Handle h) { return all[h].node; }
	void UpdateDownward(Handle h, float t, bool c) {
		updated.push_back(h);
		all[h].bound = all[h].own;
		time = t;
		controllers = c;
	}
	void Merge(Handle n) {
		int sum = 0;
		for (Handle c : all[n].slots) {
			sum = sum * 31 + (c != 0 ? all[c].bound : 0);
		}
		all[n].bound = sum;
	}
	void UpdateUpward(Handle n) {
		++passes;
		for (; n != 0; n = all[n].parent) {
			Merge(n);
		}
	}
};

constexpr Handle kScene = 1, kRoot = 2, kSpine = 3, kHead = 4, kFace = 5, kHair = 6, kEye = 7, kOther = 8;

FakePort Tree() {
	FakePort p;
	p.all[kScene] = {0, true, {kRoot, kOther}, 2, 1, 0};
	p.all[kRoot] = {kScene, true, {kSpine}, 1, 1, 0};
	p.all[kSpine] = {kRoot, true, {kHead}, 1, 1, 0};
	p.all[kHead] = {kSpine, true, {kHair, 0, kFace, kEye}, 4, 1, 0};
	p.all[kFace] = {kHead, false, {}, 0, 50, 50};
	p.all[kHair] = {kHead, false, {}, 0, 1, 60};
	p.all[kEye] = {kHead, false, {}, 0, 1, 70};
	p.all[kOther] = {kScene, false, {}, 0, 5, 5};
	return p;
}

// Read 0x0047CA90 and 0x00707370: every used slot but the face, each update followed by the parent's upward pass.
void Original(FakePort& p, Handle node, Handle skip, float time, bool controllers) {
	for (std::uint32_t i = 0; i < p.Used(node); ++i) {
		const Handle child = i < p.Slots(node) ? p.Child(node, i) : 0;
		if (child != 0 && child != skip) {
			p.UpdateDownward(child, time, controllers);
			if (p.Parent(child) != 0) {
				p.UpdateUpward(p.Parent(child));
			}
		}
	}
}

bool SameBounds(FakePort& a, FakePort& b) {
	for (auto& [h, o] : a.all) {
		if (b.all[h].bound != o.bound) {
			return false;
		}
	}
	return true;
}

}  // namespace

int main() {
	Section("Outside a skeleton run: one pass, the original's bounds");
	FakePort original = Tree();
	Original(original, kHead, kFace, 0.5f, true);
	FakePort one = Tree();
	Work w = head_turn::UpdateButSkip(one, kHead, kFace, 0.5f, true, 0);
	Check(original.passes == 2 && one.passes == 1 && w.updated == 2 && w.passes == 1, "two passes become one");
	Check(SameBounds(original, one), "every bound is the original's");
	Check(one.updated == original.updated && one.time == 0.5f && one.controllers, "the same children in the same order, the arguments passed on");

	Section("Inside a skeleton run: no pass, the run's end gives the original's bounds");
	FakePort none = Tree();
	w = head_turn::UpdateButSkip(none, kHead, kFace, 0.0f, false, kRoot);
	Check(none.passes == 0 && w.passes == 0 && w.updated == 2, "no pass");
	for (FakePort* p : {&original, &none}) {  // RunBounds, children first, then the root's parent's pass
		p->Merge(kHead);
		p->Merge(kSpine);
		p->Merge(kRoot);
		p->UpdateUpward(kScene);
	}
	Check(SameBounds(original, none), "every bound is the original's after the run");

	Section("A run that does not rebuild the way up");
	FakePort odd = Tree();
	odd.all[kSpine].node = false;  // its own update runs in the original, on the bounds as they are
	w = head_turn::UpdateButSkip(odd, kHead, kFace, 0.0f, false, kRoot);
	Check(odd.passes == 1 && w.passes == 1, "an object with its own update between: one pass");
	FakePort elsewhere = Tree();
	w = head_turn::UpdateButSkip(elsewhere, kHead, kFace, 0.0f, false, kOther);
	Check(elsewhere.passes == 1, "another skeleton's run: one pass");

	Section("The loop's edges");
	FakePort empty = Tree();
	empty.all[kHead].slots = {0, kFace};
	empty.all[kHead].used = 2;
	w = head_turn::UpdateButSkip(empty, kHead, kFace, 0.0f, false, 0);
	Check(empty.passes == 0 && w.updated == 0, "nothing but the face: no update, no pass");
	FakePort shorter = Tree();
	shorter.all[kHead].used = 1;
	w = head_turn::UpdateButSkip(shorter, kHead, kFace, 0.0f, false, 0);
	Check(shorter.updated == std::vector<Handle>{kHair}, "the loop ends at the used count, as the original's");
	FakePort longer = Tree();
	longer.all[kHead].used = 9;
	w = head_turn::UpdateButSkip(longer, kHead, kFace, 0.0f, false, 0);
	Check(w.updated == 2, "a used count past the slots reads no slot that is not there");
	FakePort moved = Tree();
	moved.all[kHair].parent = kOther;
	w = head_turn::UpdateButSkip(moved, kHead, kFace, 0.0f, false, kRoot);
	Check(moved.passes == 1 && w.passes == 1, "a child that names another parent gets its own pass, as in the original");
	return Failures();
}
