#include "engine/world/CombatFallback.h"

#include <cassert>
#include <cstdint>

namespace lk = obng::engine::lookup;
using Why = lk::Reason;

template<class Id> struct Port {
	static inline Why head{}, member{};
	static inline bool pending{}, later{};
	static inline unsigned flightChecks{};
	static constexpr Id offset = sizeof(Id) == 8 ? Id(0x100000000ULL) : Id(0);
	static Id Actor(Id n) { return offset + n; }
	static Id Next(Id n) { return n < 3 ? n + 1 : 0; }
	static unsigned Form(Id id) { assert(id > offset); return unsigned(id - offset); }
	static Why CombatState(Id id) { return later && id == offset + 3 ? Why::Clear : head; }
	static bool FlightPending(Id id) { ++flightChecks; assert(id == offset + 2); return pending; }
	static Why MemberState(Id id) { return id == offset + 2 ? member : Why::Clear; }
};

template<class Id> void Compare() {
	using P = Port<Id>;
	lk::Route<Id> route;
	lk::Fallbacks log{};
	route.mode = 6;
	const Id target = P::offset + 2;
	auto check = [&](bool match = true) {
		route.Begin(target);
		auto result = lk::Diagnose<P, true>(route, log, Id(1), true, [] { return true; }, [=] { return match; });
		route.End();
		return result;
	};
	P::head = Why::NotFighting;
	P::member = Why::Flee;
	P::later = P::pending = true;
	assert(check() == lk::Decision::Active && !route.frame.wrong);
	assert(log.later == 1 && log.pending == 1 && route.frame.hits == 1);
	check(false);
	assert(route.frame.wrong == 1);
	P::pending = false;
	check();
	assert(log[Why::Flee].count == 1 && route.frame.hits == 2);
	P::member = Why::Dead;
	check();
	assert(log[Why::Dead].count == 1 && P::flightChecks == 3);
	P::member = Why::Clear;
	P::later = false;
	check();
	assert(log[Why::NotFighting].count == 1);
	P::later = true;
	P::head = Why::CombatMethod;
	check();
	assert(log[Why::CombatMethod].count == 1);
	P::head = Why::NotFighting;
	route.mode = 7;
	for (unsigned i = 0; i < 4; ++i) {
		route.serial = i;
		assert(route.Timed() && route.Fast() == (i == 1 || i == 2));
		if (route.Fast()) assert(check() == lk::Decision::Hit);
		route.mode = 8;
		assert(route.Fast() == (i == 0 || i == 3));
		route.mode = 7;
	}
}

template<class Id> void Diagnose() {
	using P = Port<Id>;
	lk::Route<Id> route;
	lk::Fallbacks log{};
	route.mode = 5;
	assert(route.Timed() && route.Fast());
	unsigned originals = 0;
	auto visit = [&](Id node, bool same = true) {
		return lk::Diagnose<P>(route, log, node, same, [&] { ++originals; return true; }, [] { return false; });
	};
	const Id target = P::offset + 3;
	route.Begin(target);
	assert(visit(1) == lk::Decision::Hit && !originals);
	assert(visit(1, false) == lk::Decision::Active);
	P::member = Why::Flee;
	assert(visit(1) == lk::Decision::Active);
	assert(visit(2) == lk::Decision::Active);
	const auto& flee = log[Why::Flee];
	assert(flee.count == 2 && flee.first == 1 && flee.form == 2 && flee.same == 2);
	P::head = Why::NotFighting;
	assert(visit(1) == lk::Decision::Active);
	assert(visit(3) == lk::Decision::Active);
	assert(log[Why::NotFighting].count == 2 && log[Why::NotFighting].same == 1);
	P::head = P::member = Why::Clear;
	assert(visit(3) == lk::Decision::Active);
	assert(visit(0) == lk::Decision::Active);
	assert(log[Why::Structure].count == 2);
	route.Begin(target);
	visit(1);
	route.End();
	visit(1);
	route.End();
	route.Begin(0);
	visit(1);
	route.End();
	assert(log[Why::Bypass].count == 2 && originals == 10);
	assert(route.frame.events == 9 && log.Total() + route.frame.hits == route.frame.events);
}
int main() {
	Diagnose<std::uint32_t>();
	Diagnose<std::uint64_t>();
	Compare<std::uint32_t>();
	Compare<std::uint64_t>();
}
