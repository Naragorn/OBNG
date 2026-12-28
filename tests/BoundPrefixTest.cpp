#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "Check.h"
#include "engine/scene/BoundPrefixLogic.h"

namespace {
using namespace obng::engine::scene::bound_prefix;
namespace su = obng::engine::scene::scene_update;

struct Fake {
	std::array<Bound, kLimit + 1> values{};
	unsigned merges = 0, reads = 0, copies = 0;
	unsigned self = kLimit + 1;

	Fake() {
		for (unsigned i = 0; i < values.size(); ++i)
			values[i] = {{float(20 * i), 0.0f, 0.0f}, 2.0f};
	}

	Slot Next(unsigned i, const Bound* expected, Bound& b) {
		++reads;
		if (i == self) return Slot::Refuse;
		if (expected && Same(*expected, values.at(i))) return Slot::Equal;
		++copies;
		b = values.at(i);
		return Slot::Loaded;
	}

	void Merge(Bound& b, const Bound& child) {
		++merges;
		su::MergeBound(b, child);
	}

	Bound Original(unsigned count) const {
		Bound b{};
		for (unsigned i = 0; i < count; ++i) {
			auto& child = values[i];
			if (!child.radius) continue;
			if (b.radius) su::MergeBound(b, child);
			else b = child;
		}
		return b;
	}
};

constexpr Key kKey{0x037f, 0x358637bd};

void Changes() {
	Section("Exactly matching prefixes");
	Fake f;
	Memo m{};
	Bound result{};
	auto step = [&](unsigned count, Key key, const char* text) {
		f.merges = 0;
		Check(m.Fold(f, count, key, result) && Same(result, f.Original(count)), text);
	};
	step(50, kKey, "initial build");
	Check(f.merges == 49, "all live children in order");
	step(50, kKey, "identical");
	Check(!f.merges && f.copies == 50 && f.reads == 100, "no copy or merge on replay");
	step(51, kKey, "new tail");
	Check(f.merges == 1, "only new tail merged");
	step(32, kKey, "shrink");
	Check(!f.merges, "truncated result stored");
	f.values[34].center[1] = 100.0f;
	step(60, kKey, "regrow after change");
	Check(f.merges == 28, "no read past retained prefix");
	f.values[30].center[0] = 300.0f;
	step(60, kKey, "move a child inside its preceding sphere");
	f.values[30].center[1] = 0.2f;
	step(60, kKey, "one interior change absorbed");
	Check(f.merges == 1, "same accumulator recovers reuse");
	std::swap(f.values[0], f.values[31]);
	step(60, kKey, "reordered children");
	f.values[0].center[2] = -0.0f;
	step(60, kKey, "sign of zero is part of the key");
	step(60, {0x027f, kKey.tolerance}, "new x87 precision");
	Check(f.merges == 59, "no precision crossover");
	step(60, {0x027f, 0}, "new tolerance");
	Check(f.merges == 59, "no tolerance crossover");
}

void Refuse() {
	Section("Original owns unusual and absent bounds");
	Fake f;
	Memo m{};
	Bound result{};
	Check(!m.Fold(f, 0, kKey, result) && !m.Fold(f, kLimit + 1, kKey, result), "size out of range");
	Check(f.reads == 0, "no partial walk");
	f.self = 2;
	Check(!m.Fold(f, 50, kKey, result), "parent is its own child");
	f.self = kLimit + 1;
	auto original = f.values[43];
	for (float value : {-1.0f, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()}) {
		f.values[43].radius = value;
		Check(!m.Fold(f, 50, kKey, result), "unusual child radius");
	}
	f.values[43] = original;
	f.values[42].center[0] = std::numeric_limits<float>::quiet_NaN();
	Check(!m.Fold(f, 50, kKey, result), "nonfinite child center");
	f.values.fill({});
	f.values[14].radius = -0.0f;
	Check(!m.Fold(f, 50, kKey, result), "retain old parent center when empty");
	f.values[20] = original;
	Check(m.Fold(f, 50, kKey, result) && Same(result, original), "surrounded by holes");
}

void Random() {
	Section("Mutation and arbitrary slot count");
	Fake f;
	Memo m{};
	Bound result{};
	std::uint32_t state = 0x386u;
	auto next = [&]() { return state = 1664525u * state + 1013904223u; };
	bool exact = true;
	for (unsigned i = 0; i < 2048; ++i) {
		const unsigned n = 64 + (next() % (kLimit - 63));
		auto& slot = f.values[next() % n];
		slot.radius = float(next() % 17);
		for (auto& c : slot.center) c = float(next() % 2000) - 1000.0f;
		exact &= m.Fold(f, n, kKey, result) && Same(result, f.Original(n));
	}
	Check(exact, "every edit matches the ordered full fold");
}
}  // namespace

int main() {
	Changes();
	Refuse();
	Random();
	return Failures();
}
