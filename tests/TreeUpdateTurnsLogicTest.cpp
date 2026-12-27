// Every flow of the trees' update by turns (src/engine/scene/TreeUpdateTurnsLogic.h).

#include "Check.h"
#include "engine/scene/TreeUpdateTurnsLogic.h"

#include <limits>
#include <memory>

using namespace obng::engine::scene::tree_update_turns;

int main() {
	const Place tree{100.0f, 200.0f, 0.0f}, here{0.0f, 0.0f, 0.0f};

	Section("The frustum test: the game's rule");
	{
		const Plane left{{1.0f, 0.0f, 0.0f}, 10.0f};  // inside: x above 10
		Check(Outside(left, {{0.0f, 0.0f, 0.0f}, 9.0f}) && Outside(left, {{0.0f, 0.0f, 0.0f}, 10.0f}), "whole outside, just touching");
		Check(!Outside(left, {{0.0f, 0.0f, 0.0f}, 10.5f}) && !Outside(left, {{20.0f, 0.0f, 0.0f}, 1.0f}), "across the plane, inside");
		Plane box[6] = {{{1, 0, 0}, -10}, {{-1, 0, 0}, -10}, {{0, 1, 0}, -10}, {{0, -1, 0}, -10}, {{0, 0, 1}, -10}, {{0, 0, -1}, -10}};
		Check(InFrustum(box, {{0, 0, 0}, 1}) && InFrustum(box, {{10.5f, 0, 0}, 1}), "in the box, across a side");
		Check(!InFrustum(box, {{12, 0, 0}, 1}) && !InFrustum(box, {{0, -12, 0}, 1}) && !InFrustum(box, {{0, 0, 12}, 1}), "past the second, the fourth, the sixth");
	}

	Section("The leaf test's timer: the game's rule");
	Check(LeafTestDue(0.0f, 5.0f) && LeafTestDue(4.9f, 5.0f) && !LeafTestDue(5.0f, 5.0f) && !LeafTestDue(5.1f, 5.0f), "no time yet, passed, now, to come");

	Section("One frame in four");
	{
		auto t = std::make_unique<Turns>();
		Counts c;
		Check(t->Decide(0x1000, tree, here, false, 10, 4, c) == Why::New, "the first time");
		int turns = 0, longest = 0, since = 0;
		for (std::uint32_t f = 11; f < 51; ++f) {
			const Why why = t->Decide(0x1000, tree, here, false, f, 4, c);
			Check(why == Why::Turn || why == Why::Rest, "its turn or rest");
			since = why == Why::Turn ? 0 : since + 1;
			turns += why == Why::Turn ? 1 : 0;
			longest = since > longest ? since : longest;
		}
		Check(turns == 10 && longest == 3 && c.turn == 10 && c.rest == 30, "ten in forty, never more than three left out");
	}

	Section("The trees take turns");
	{
		auto t = std::make_unique<Turns>();
		Counts c;
		for (std::uint32_t f = 1; f < 6; ++f) {
			c = {};
			for (std::uint32_t i = 1; i <= 400; ++i) { t->Decide(i * 0x110, tree, here, false, f, 4, c); }
		}
		Check(c.turn > 70 && c.turn < 130 && c.turn + c.rest == 400, "about a quarter in a frame");
	}

	Section("At once: into the frustum, the camera far, the leaves due, another tree there");
	{
		auto t = std::make_unique<Turns>();
		Counts c;
		const std::uint32_t every = 1000;
		t->Decide(0x1000, tree, here, false, 1, every, c);
		Check(t->Decide(0x1000, tree, here, false, 2, every, c) == Why::Rest, "nothing new");
		Check(t->Decide(0x1000, tree, here, false, 4, every, c) == Why::Rest, "a frame outside the frustum: its update is young enough");
		Check(t->Decide(0x1000, tree, {127.0f, 0.0f, 0.0f}, false, 5, every, c) == Why::Rest, "the camera within the limit");
		Check(t->Decide(0x1000, tree, {129.0f, 0.0f, 0.0f}, false, 6, every, c) == Why::Moved, "past it");
		Check(t->Decide(0x1000, tree, {250.0f, 0.0f, 0.0f}, false, 7, every, c) == Why::Rest, "from the last update's place");
		Check(t->Decide(0x1000, tree, {250.0f, 0.0f, 0.0f}, true, 8, every, c) == Why::Leaves, "the leaf test");
		Check(t->Decide(0x1000, {1.0f, 2.0f, 3.0f}, {250.0f, 0.0f, 0.0f}, false, 9, every, c) == Why::New, "another tree at the address");
		Check(t->Decide(0x1000, {1.0f, 2.0f, 3.0f}, {std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f}, false, 10, every, c) == Why::Moved, "no number: updated");
		Check(c.entered == 0 && c.moved == 2 && c.leaves == 1 && c.fresh == 2 && c.rest == 4, "counted");
	}

	Section("In the frustum every second frame, or back after a while: never older than a turn");
	{
		bool missed = false, turned = false;
		for (std::uint32_t tree1 = 0x1000; tree1 < 0x1000 + 32 * 0x110; tree1 += 0x110) {
			auto t = std::make_unique<Turns>();
			Counts c;
			std::uint32_t updated = 10;
			t->Decide(tree1, tree, here, false, 10, 4, c);
			for (std::uint32_t f = 12; f < 60; f += 2) {
				const Why why = t->Decide(tree1, tree, here, false, f, 4, c);
				missed = missed || why == Why::Entered, turned = turned || why == Why::Turn;
				if (why != Why::Rest) { updated = f; }
				Check(f - updated < 4, "the update at most three frames old");
			}
			Check(c.rest == 12, "half of the frames it is there");
			Check(t->Decide(tree1, tree, here, false, 201, 4, c) != Why::Rest, "back after a while");
		}
		Check(missed && turned, "both ways seen");
	}

	Section("More trees than places: updated; a stale place is taken over");
	{
		auto t = std::make_unique<Turns>();
		Counts c;
		for (std::uint32_t i = 1; i <= 3 * Turns::kSlots; ++i) { t->Decide(i * 0x110, tree, here, false, 1, 4, c); }
		Check(c.noRoom > 0 && c.fresh <= Turns::kSlots && c.noRoom + c.fresh == 3 * Turns::kSlots, "every tree is updated");
		c = {};
		Check(t->Decide(0x77777710, tree, here, false, 2 + Turns::kStale, 4, c) == Why::New, "a stale place");
	}
	return Failures();
}
