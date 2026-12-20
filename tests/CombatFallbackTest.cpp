#include "engine/world/CombatFallback.h"

#include <cassert>
#include <cstdint>

namespace lk = obng::engine::lookup;
using Why = lk::Reason;

template<class Id> struct Port {
	static inline Why head{}, member{};
	static constexpr Id offset = sizeof(Id) == 8 ? Id(0x100000000ULL) : Id(0);
	static Id Actor(Id n) { return offset + n; }
	static Id Next(Id n) { return n < 3 ? n + 1 : 0; }
	static unsigned Form(Id id) { assert(id > offset); return unsigned(id - offset); }
	static Why CombatState(Id) { return head; }
	static Why MemberState(Id id) { return id == offset + 2 ? member : Why::Clear; }
};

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
}
