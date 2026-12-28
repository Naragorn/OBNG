#include "Check.h"
#include "engine/scene/SelectedPrefetchLogic.h"

#include <array>
#include <cstdint>
#include <vector>

namespace sel = obng::engine::scene::selected_prefetch;

namespace {

struct Probe {
	sel::Slots slots{0x80000010u, 5};
	std::array<sel::Handle, 5> handles{9, 0, 0x80000038u, 7, 9};
	std::vector<sel::Handle> requests;
	std::array<unsigned, 5> reads{};
	unsigned bad{};
	bool moveArray{}, mutate{};

	sel::Slots Children(sel::Handle node) {
		bad += node != 1;
		return slots;
	}
	sel::Handle Child(sel::Handle data, std::uint32_t index) {
		if (data != 0x80000010u || index >= slots.size || index >= handles.size()) {
			++bad;
			return 0;
		}
		++reads[index];
		return handles[index];
	}
	void Ask(sel::Handle child) {
		requests.push_back(child);
		if (moveArray) slots.data = 20;
		if (mutate) handles[2] = 12;
	}
};

void TestBounds() {
	for (unsigned size = 0; size <= 5; ++size) {
		for (unsigned limit = 0; limit <= 6; ++limit) {
			Probe probe;
			probe.slots.size = size;
			const auto answer = sel::Warm<false>(probe, 1, limit);
			const auto expected = size < 2 ? 0u : (size < limit ? size : limit);
			Check(!probe.bad && answer.slots == expected && !answer.changes, "bounded by live size and requested limit");
			for (unsigned i = 0; i < 5; ++i) {
				Check(probe.reads[i] == (i < expected ? 1u : 0u), "no checking read outside verify mode");
			}
		}
	}
	Probe empty;
	empty.slots.data = 0;
	Check(!sel::Warm<true>(empty, 1, 5).slots && !empty.bad && empty.requests.empty(), "missing array");
}

void TestVerification() {
	Probe exact;
	const auto answer = sel::Warm<true>(exact, 1, sel::kMaxSlots);
	Check(!exact.bad && answer.slots == 5 && !answer.changes, "compare every live pointer");
	Check(exact.requests == std::vector<sel::Handle>{9, 0x80000038u, 7, 9}, "holes passed over and order unchanged");
	Check(exact.reads == std::array<unsigned, 5>{2, 2, 2, 2, 2}, "holes checked too");
	Probe moved;
	moved.moveArray = true;
	Check(sel::Warm<true>(moved, 1, 5).changes == 1, "changed descriptor detected");
	Probe changed;
	changed.handles[0] = 0;
	changed.mutate = true;
	Check(sel::Warm<true>(changed, 1, 5).changes == 1, "changed live slot detected");
}

}  // namespace

int main() {
	Check(sel::Allowed(1, 1) && sel::Allowed(2, sel::kMaxSlots), "compare and route modes");
	Check(!sel::Allowed(0, 1) && !sel::Allowed(3, 1), "off and unsupported mode");
	Check(!sel::Allowed(2, 0) && !sel::Allowed(2, sel::kMaxSlots + 1), "invalid limit");
	TestBounds();
	TestVerification();
	return Failures();
}
