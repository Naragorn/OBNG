#include "engine/world/PeriodicRoute.h"

#include <cassert>
#include <cstdio>
#include <string>

namespace pa = obng::engine::allies;
using Id = std::uint32_t;
struct Fake {
	// Two events, both containing the observer (31) and actor 32.
	Id items[12] = {0, 3, 4, 5, 5, 7, 8, 31, 32, 8, 8, 0};
	Id Item(Id i) const { return items[i]; }
	Id Next(Id i) const { return i == 1 || i == 5 || i == 9 ? i + 1 : 0; }
	Id Members(Id i) const { return Item(i); }
	Id Process(Id id) const { return id; }
	Id Command(Id) const { return 0; }
	bool High(Id) const { return true; }
	Id Player() const { return 3; }
	bool Friendly(Id, Id) const { return true; }
	int Side(Id) const { return 0; }
	int Team(Id) const { return 4; }
	bool fail{};
	unsigned writes{}, freed{};
	void Write(Id m, int v) { assert(m == 8 && v == 4); ++writes; }
	bool Prepend(Id& list, Id member) {
		assert(member == 8 && !list);
		if (fail) return false;
		list = 10;
		return true;
	}
	void Free(Id) { ++freed; }
	unsigned Now() const { return 0; }
};

int main() {
	static pa::Route<Id> route;
	Fake f;
	unsigned calls = 0;
	auto original = [&]() -> Id { ++calls; return 9; };
	assert(route.Get(f, 1, 31, original) == 9 && calls == 1);
	route.mode = pa::Setting(2);
	assert(route.Get(f, 1, 31, original) == 9 && calls == 2);
	assert(!route.frame.wrong && !f.writes && route.frame.raw == 2 && route.frame.unique == 1);
	route.mode = pa::Setting(1);
	assert(route.Get(f, 1, 31, original) == 10 && calls == 2 && f.writes == 2);
	f.fail = true;
	assert(route.Get(f, 1, 31, original) == 9 && calls == 3 && f.writes == 2);
	assert(route.Get(f, 2, 31, original) == 9 && calls == 4);
	route.busy = true;
	assert(route.Get(f, 1, 31, original) == 9 && calls == 5);
	route.busy = false;
	assert(pa::Setting(5) == pa::Setting(0) && pa::Setting(-1) == pa::Setting(0));
	for (int mode : {3, 4}) {
		static pa::Route<Id> variants[2];
		auto& arm = variants[mode - 3];
		arm.mode = pa::Setting(mode);
		std::string report;
		auto log = [&](const char* text) { report += text; };
		for (unsigned i = 0; i <= 16; ++i) {
			arm.Step(7000000000ULL + 5 * i, log);
			assert(arm.Active() == (((i % 4 == 1) || (i % 4 == 2)) != (mode == 4)));
		}
		assert(report.find("AllySteps") != std::string::npos);
	}
	route.mode = pa::Setting(2);
	f.items[10] = 7;
	assert(route.Get(f, 1, 31, original) == 9 && route.frame.wrong == 1);
}
