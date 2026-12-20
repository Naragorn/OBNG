#include "engine/diagnostics/DetectionLookup.h"

#include <cassert>
#include <cstdint>

namespace d = obng::engine::detection;

template <class Id>
void Walks(Id base) {
	using Entry = d::Node<Id>;
	Entry list[] = {{}, {base + 1, 0, 2}, {base + 2, base, 3}, {base + 3, base, 4}, {0, 22, 5}};
	auto read = [&](Id at) {
		assert(at >= 1 && at <= 4);
		return list[at];
	};
	auto result = d::Walk<Id>(1, base, read);
	assert(result.state == base + 2 && result.visited == 2 && result.first == base + 1);
	assert(d::Walk<Id>(1, 0, read).state == base + 1);
	assert(d::Walk<Id>(0, base, read).visited == 0);
	auto missing = d::Walk<Id>(1, 22, read);
	assert(!missing.state && missing.visited == 3);
}

void Predictions() {
	d::Census<unsigned> probe;
	// Target, absent self, target. A new target leaves the self miss resident.
	probe.Record(1, 50, 1, {12, 4, 33}, 12);
	probe.Record(1, 50, 50, {0, 7, 33}, 0);
	probe.Record(1, 50, 1, {12, 4, 33}, 12);
	probe.Record(1, 50, 2, {13, 2, 33}, 13);
	probe.Record(1, 50, 50, {0, 7, 33}, 0);
	probe.Record(1, 50, 2, {13, 2, 33}, 13);
	// An interior change with the same first item must be reported.
	probe.Record(1, 50, 2, {19, 3, 33}, 19);
	probe.Record(1, 50, 2, {19, 4, 44}, 19);
	probe.Record(1, 99, 2, {19, 4, 44}, 19);
	probe.Step();
	probe.Record(1, 99, 2, {19, 4, 44}, 19);
	probe.Flush([](auto, const auto& c) {
		assert(c.recent == 3 && c.recentNodes == 13 && c.recentWrong == 1);
	});
}

void Eviction() {
	d::Counts counts;
	d::Recent<unsigned> cache;
	auto request = [&](unsigned target) {
		cache.Observe(counts, 17, target, {target, 1, 21}, target);
	};
	request(1);
	request(2);
	request(3);
	request(1);  // Move 1 ahead of 3 and 2.
	request(4);  // Evict 2, keeping 1.
	request(1);
	request(2);
	assert(counts.recent == 2 && counts.recentNodes == 2 && !counts.recentWrong);
}

void StaleMiss() {
	d::Census<unsigned> probe;
	probe.Record(1, 22, 23, {0, 9, 100}, 0);
	probe.Record(2, 22, 23, {101, 1, 101}, 101);
	probe.Record(2, 22, 23, {0, 9, 100}, 0);
	unsigned changed = 0;
	probe.Flush([&](auto, const auto& c) {
		changed += c.changedSame;
		assert(!c.recent && !c.recentWrong);
	});
	assert(changed == 2);
}

int main() {
	Predictions();
	Eviction();
	StaleMiss();
	Walks<std::uint32_t>(4);
	Walks<std::uint64_t>(1ull << 40);
	d::Census<std::uint64_t, 1, 2> census;
	census.Step();
	census.Record(8, 1, 2, {0, 12}, 0);
	census.Record(8, 1, 2, {0, 12}, 0);
	census.Record(8, 1, 2, {46, 1}, 46);
	census.Record(8, 1, 2, {46, 1}, 46);
	census.Step();
	census.Record(8, 1, 2, {46, 2}, 46);
	census.Record(8, 1, 2, {0, 9}, 0);
	// Forced collision, including two targets with identical low 32 bits.
	census.Record(9, 1, 2 + (1ull << 32), {47, 4}, 47);
	census.Record(9, 3, 2 + (1ull << 32), {47, 5}, 48);
	census.Record(10, 3, 2, {0, 0}, 0);
	unsigned rows = 0;
	census.Flush([&](std::uint64_t pc, const d::Counts& c) {
		++rows;
		if (pc == 8) {
			assert(c.calls == 6 && c.misses == 3 && c.nodes == 37 && c.deepest == 12);
			assert(c.same == 2 && c.sameNodes == 13 && c.sameMiss == 1);
			assert(c.older == 1 && c.olderNodes == 2);
			assert(c.changed == 2 && c.wrong == 0);
		} else if (pc == 9) {
			assert(c.calls == 2 && c.same == 0 && c.changed == 0 && c.wrong == 1);
		} else {
			assert(pc == 0 && c.calls == 1);
		}
	});
	assert(rows == 3);
	census.Flush([](auto, const auto&) { assert(false); });
	census.Step();
	census.Record(19, 3, 2, {0, 5}, 0);
	census.Flush([](auto pc, const auto& c) {
		assert(pc == 19 && c.calls == 1 && c.older == 1 && c.olderNodes == 5);
	});
	d::Intervals<std::uint32_t> probe;
	unsigned sent = 0;
	auto emit = [&](auto start, auto end, auto steps, auto pc, const d::Counts& c) {
		assert(start == 17 && end == 1019 && steps == 2 && pc == 42);
		assert(c.calls == 2 && c.changed == 1 && c.changedSame == 1);
		++sent;
	};
	probe.Begin(17, emit);
	probe.Record(42, 1, 2, {0, 7}, 0);
	probe.Record(42, 1, 2, {3, 1}, 3);
	probe.Begin(1016, emit);
	assert(sent == 0);
	probe.Begin(1019, emit);
	assert(sent == 1);
}
