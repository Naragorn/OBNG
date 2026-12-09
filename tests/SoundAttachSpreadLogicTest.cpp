// The sound attaches kept for later frames (src/engine/sound/SoundAttachSpreadLogic.h).
#include <memory>

#include "Check.h"
#include "engine/sound/SoundAttachSpreadLogic.h"

using namespace obng::engine::sound::attach_spread;

int main() {
	const auto queue = std::make_unique<Queue>();
	Queue& q = *queue;

	Section("Within the budget and with nobody waiting an attach runs now");
	Check(Decide(q, 100, 0.0) == Attach::Now && Decide(q, 100, kBudgetMs - 0.01) == Attach::Now, "now");
	Check(Decide(q, 100, kBudgetMs) == Attach::Keep && Decide(q, 100, 30.0) == Attach::Keep, "over the budget: kept");

	Section("Kept ones wait their turn, first in first out");
	Check(q.Add(Kept{100, 1, 7}) && q.Add(Kept{200, 2, 7}) && q.Add(Kept{300, 3, 7}) && q.Waiting() == 3, "three kept");
	Check(Decide(q, 100, 0.0) == Attach::Already && Decide(q, 300, 0.0) == Attach::Already, "a kept one asked again is kept already");
	Check(Decide(q, 400, 0.0) == Attach::Keep, "a new one does not overtake those waiting, budget or not");
	Kept out;
	Check(q.Next(out) && out.reference == 100 && out.formId == 1 && out.vtable == 7 && q.Waiting() == 2, "the oldest first");

	Section("A detached reference is taken out");
	Check(q.Remove(200) && !q.Remove(200) && !q.Remove(999) && q.Waiting() == 1 && !q.Has(200) && q.Has(300), "taken out once");
	Check(q.Next(out) && out.reference == 300 && q.Waiting() == 0 && !q.Next(out), "the walk passes over the hole; then none waits");
	Check(Decide(q, 100, 0.0) == Attach::Now, "empty again: now");

	Section("Full: no more, and room again after the front was taken");
	bool all = true;
	for (std::size_t i = 0; i < kMostKept; ++i) {
		all = all && q.Add(Kept{1000 + i, static_cast<std::uint32_t>(i), 7});
	}
	Check(all && q.Waiting() == kMostKept && q.Full() && !q.Add(Kept{5, 5, 7}), "the most kept, one more refused");
	Check(q.Next(out) && out.reference == 1000 && q.Remove(1002), "the front taken, one in the middle taken out");
	Check(q.Add(Kept{6, 6, 7}) && q.Add(Kept{7, 7, 7}) && !q.Add(Kept{8, 8, 7}) && q.Waiting() == kMostKept, "two places closed up and filled");
	Check(q.Next(out) && out.reference == 1001 && q.Next(out) && out.reference == 1003, "the order kept over the closing up");
	std::size_t left = 0;
	std::uintptr_t last = 0;
	while (q.Next(out)) {
		++left;
		last = out.reference;
	}
	Check(left == kMostKept - 2 && last == 7 && q.Waiting() == 0, "all of them come out, the newest last");

	Section("Many rounds of keeping and taking out leave the table right");
	bool right = true;
	for (std::uintptr_t round = 0; round < 40 && right; ++round) {
		for (std::uintptr_t i = 1; i <= 1500; ++i) {
			right = right && q.Add(Kept{round * 4096 + i * 8, 1, 7});
		}
		right = right && !q.Add(Kept{round * 4096 + 8, 1, 7}) && q.Waiting() == 1500;
		for (std::uintptr_t i = 1; i <= 1500; i += 3) {
			right = right && q.Remove(round * 4096 + i * 8) && !q.Has(round * 4096 + i * 8);
		}
		std::uintptr_t before = 0;
		std::size_t out_ = 0;
		while (q.Next(out)) {
			right = right && out.reference > before && ((out.reference - round * 4096) / 8) % 3 != 1;
			before = out.reference;
			++out_;
		}
		right = right && out_ == 1000 && q.Waiting() == 0 && !q.Has(round * 4096 + 16);
	}
	Check(right, "40 rounds of 1 500: no reference twice, the taken-out ones stay out, the order kept");
	return Failures();
}
