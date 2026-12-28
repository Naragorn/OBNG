#include "Check.h"
#include "engine/scene/AttachBoundReuseLogic.h"

namespace {
using namespace obng::engine::scene::attach_bound_reuse;
using obng::engine::scene::scene_update::MergeBound;
constexpr unsigned kNearest = 0x7f;

struct Scene {
	Handle parent[16]{}, slots[kMaxChildren + 1]{};
	Bound bounds[32 + kMaxChildren + 1]{};
	unsigned size{kMinChildren}, reads{}, writes{}, originals{}, rest{};
	Handle special{}, reparent{};

	Scene() {
		for (unsigned i = 0; i <= kMaxChildren; ++i) {
			slots[i] = 32 + i;
			bounds[32 + i] = {{float(30 * i), 0, 0}, 10};
		}
	}
	bool Plain(Handle h) const { return h != special; }
	unsigned Count(Handle) const { return size; }
	Handle Parent(Handle h) const { return parent[h]; }
	Handle Slots(Handle h) const { return h; }
	Handle Child(Handle, unsigned i) { ++reads; return slots[i]; }
	Bound Read(Handle h) const { return bounds[h]; }
	void Write(Handle h, const Bound& b) { ++writes; bounds[h] = b; }
	void OriginalUpward(Handle h) { rest = h; }
	void OriginalBound(Handle h) {
		++originals;
		if (h == reparent) parent[h] = 9;
		auto& result = bounds[h];
		result.radius = 0;
		for (unsigned i = 0; i < size; ++i) {
			const auto child = bounds[slots[i]];
			if (!slots[i] || child.radius == 0) continue;
			if (!result.radius) result = child;
			else MergeBound(result, child);
		}
	}
};

void Values() {
	Scene s;
	Memo cache{};
	auto run = [&](bool compare = false) { return cache.Walk(s, 1, kNearest, compare); };
	Check(run().original == 1 && s.originals == 1, "cold entry runs the original");
	const auto expected = s.bounds[1];
	s.bounds[1] = {};
	Check(run().hits == 1 && s.writes == 1 && Same(s.bounds[1], expected), "hit restores all four floats");
	Check(run(true).hits == 1 && s.originals == 2 && s.writes == 1, "comparison leaves the original in place");
	cache.level[0].result.radius += 1;
	Check(run(true).mismatches == 1 && Same(s.bounds[1], expected) && run().original, "mismatch invalidates the entry");
	s.bounds[33].center[1] = -0.0f;
	Check(run().original == 1, "signed zero is a bit change");
	s.bounds[37].radius += 9;
	Check(run().original && run().hits, "last child changed and the new result can be used");
	std::swap(s.slots[2], s.slots[4]);
	Check(run().original, "order matters");
	s.slots[2] = 0;
	Check(run().original && run().hits, "hole differs from a nonzero sphere");
	s.slots[1] = 1;
	Check(run().original && run().original && !cache.level[0].count, "self alias stays original");
	s.slots[1] = 33;
	Check(run().original && run().hits, "recover after a self alias");
	Check(cache.Walk(s, 1, 0xc7f, false).original == 1, "different x87 rounding misses");
	Check(cache.Walk(s, 2, 0xc7f, false).hits == 1, "same ordered inputs on another node");
}

void Limits() {
	Scene s;
	Memo cache{};
	auto run = [&] { return cache.Walk(s, 1, kNearest, false); };
	s.size = kMinChildren - 1;
	Check(run().original && !s.reads, "small lists pass through");
	s.size = kMaxChildren + 1;
	Check(run().original && !s.reads, "oversize lists pass through");
	s.size = kMaxChildren;
	Check(run().original && run().hits, "largest supported list");
	for (auto& h : s.slots) h = 0;
	run();
	s.bounds[1].center[2] = 123;
	Check(run().original && s.bounds[1].center[2] == 123, "empty list keeps live centre");
	s.slots[1] = 33;
	s.bounds[33].radius = -0.0f;
	Check(run().original && run().original, "zero-radius child does not fix a centre");
}

void Walk() {
	Scene s;
	Memo cache{};
	for (unsigned i = 1; i < 10; ++i) s.parent[i] = i + 1;
	auto run = [&] { return cache.Walk(s, 1, kNearest, false); };
	Check(run().original == kLevels && s.rest == kLevels + 1, "handoff after the last supported level");
	s.special = 3;
	Check(run().hits == 2 && s.rest == 3, "custom parent resumes at its original upward call");
	s.special = 1;
	Check(!run().hits && s.rest == 1, "custom first node");
	s.special = 0;
	s.rest = 0;
	Check(!cache.Walk(s, 0, kNearest, false).hits && !s.rest, "no parent");
	Check(!cache.Walk(s, 1, 0x7e, false).hits && s.rest == 1, "unmasked exceptions");
	s.special = 2;
	s.reparent = 1;
	s.bounds[32].radius = 3;
	Check(run().original == 1 && s.rest == 2, "read the parent before the original bound call");
}
}  // namespace

int main() {
	Values();
	Limits();
	Walk();
	return Failures();
}
