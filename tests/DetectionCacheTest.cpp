#include "engine/world/DetectionCache.h"
#include <cassert>
#include <cstdint>
#include <initializer_list>

namespace dc = obng::engine::detection;

template <class Id>
void Test(Id base) {
	dc::PassCache<Id> cache;
	const Id owner = base + 1;
	Id head = 21, list = 45;
	unsigned walks = 0;
	auto read = [&](Id target, Id answer, dc::Use use = dc::Use::Reuse) {
		return cache.Lookup(owner, list, head, target, use, [&] {
			++walks;
			return answer;
		});
	};
	assert(read(2, 31) == 31);
	cache.Begin(owner, dc::Mode::Off);
	assert(read(2, 31) == 31 && read(2, 31) == 31 && walks == 3);
	cache.Begin(owner, dc::Mode::Route);
	assert(read(2, 31, dc::Use::Seed) == 31);
	assert(read(owner, 0) == 0);
	assert(read(2, 31, dc::Use::Insert) == 31 && walks == 5);
	assert(read(owner, 0) == 0 && walks == 5);
	assert(read(3, 0) == 0 && read(3, 0, dc::Use::Insert) == 0 && walks == 6);
	// A miss in Insert will add a new state. Even a reused first address must not mask this.
	assert(read(3, 33) == 33 && walks == 7);
	cache.Clear();
	assert(read(3, 0) == 0 && walks == 8);
	assert(read(3, 0, dc::Use::Seed) == 0 && walks == 9);
	head = 9;
	assert(read(3, 39) == 39 && walks == 10);
	list = 90;
	assert(read(3, 41) == 41 && walks == 11);
	assert(cache.Lookup(owner + 1, list, head, Id(3), dc::Use::Reuse, [] { return Id(22); }) == 22);
	assert(read(3, 42) == 42 && walks == 12);
	assert(read(3, 43, dc::Use::Bypass) == 43 && read(3, 44) == 44 && walks == 14);
	cache.End();
	assert(read(3, 45) == 45 && walks == 15);
	cache.Begin(owner, dc::Mode::Route);
	assert(read(3, 46) == 46);
	cache.Begin(owner + 9, dc::Mode::Route);
	cache.End();
	assert(read(3, 47) == 47 && read(3, 48) == 48);
	assert(cache.stats.reused == 3 && !cache.stats.wrong);
}

void Check() {
	dc::PassCache<unsigned> cache;
	cache.Begin(3, dc::Mode::Check);
	unsigned calls = 0;
	auto request = [&](unsigned key, unsigned value) {
		auto actual = cache.Lookup(3, 11, 12, key, dc::Use::Reuse, [&] { ++calls; return value; });
		assert(actual == value);
	};
	for (unsigned id : {1u, 2u, 3u, 1u, 4u, 1u, 2u}) {
		request(id, id);
	}
	assert(calls == 7 && cache.stats.reused == 2 && !cache.stats.wrong);
	request(2, 0);  // Simulate an unannounced interior removal.
	assert(cache.stats.wrong == 1 && calls == 8);
	request(2, 0);
	assert(cache.stats.reused == 2);
}

int main() {
	static_assert(dc::ModeOf(-1) == dc::Mode::Off && dc::ModeOf(3) == dc::Mode::Off);
	static_assert(dc::ModeOf(1) == dc::Mode::Route && dc::ModeOf(2) == dc::Mode::Check);
	Test<std::uint32_t>(0);
	Test<std::uint64_t>(1ull << 40);
	Check();
}
