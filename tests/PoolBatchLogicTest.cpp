#include "Check.h"
#include "engine/memory/PoolBatchLogic.h"

#include <array>
#include <vector>

namespace {
namespace b = obng::engine::memory::pool_batch;
using H = b::Handle;
constexpr H k = b::kPage;
constexpr H d = b::kDecommit;
using Call = std::array<H,3>;

struct Spy {
	std::vector<Call> calls;
	bool failRange = false;
	H failPage = 0;
	bool operator()(H start, H length, H type) {
		calls.push_back({start, length, type});
		return start != failPage && !(failRange && length > k);
	}
};

void Boundaries() {
	b::Pending pending{0xffffb000u, 5};
	Spy spy;
	pending.Flush(spy);
	pending.Push(spy, 0xffffb000u, k, d);
	pending.Push(spy, 0xffffc000u, k, d);
	Check(spy.calls.empty(), "adjacent ascending pages remain pending");
	pending.Push(spy, 0xffffe000u, k, d);
	pending.Push(spy, 0xfffff000u, k, d);
	pending.Flush(spy);
	pending.Flush(spy);
	Check(spy.calls == std::vector<Call>{{0xffffb000u,2*k,d},{0xffffe000u,2*k,d}},
	      "no coalescing through a gap, can end at 4 GiB, empty flush harmless");
	Check(!pending.Eligible(0, k, d) && !b::Pending{0xfffff000u,2}.Eligible(0xfffff000u,k,d),
	      "reject wrapping ranges");
	Check(!b::Pending{0,2}.Eligible(k,k,d) && !b::Pending{1,2}.Eligible(k,k,d) &&
	      !b::Pending{k,0}.Eligible(k,k,d), "reject missing, misaligned and empty pools");
}

void Refusal() {
	for (const auto& call : std::array<Call,6>{{
	    {0,k,d}, {6*k,k,d}, {2*k+1,k,d}, {2*k,2*k,d}, {2*k,k,0}, {2*k,0,0x8000}}}) {
		b::Pending pending{k,5};
		Spy spy;
		pending.Push(spy, k, k, d);
		pending.Push(spy, call[0], call[1], call[2]);
		pending.Push(spy, 3*k, k, d);
		pending.Flush(spy);
		Check(spy.calls == std::vector<Call>{{k,k,d},call,{3*k,k,d}} && pending.counts.refused == 1,
		      "original request in order, even on refusal");
	}
}

void Errors() {
	b::Pending pending{k,5};
	Spy spy;
	spy.failRange = true;
	spy.failPage = 3*k;
	for (auto page : {2,3,4,3,1,1}) pending.Push(spy, page*k, k, d);
	pending.Flush(spy);
	Check(spy.calls == std::vector<Call>{{2*k,3*k,d}, {2*k,k,d}, {3*k,k,d}, {4*k,k,d},
	                                     {3*k,k,d}, {k,k,d}, {k,k,d}},
	      "retry the range one page at a time, never group descending or repeated pages");
	b::Counts total;
	total.Add(pending.counts);
	Check(total.pages == 6 && total.ranges == 1 && total.singles == 3 && total.retries == 1 &&
	      total.calls == 7 && total.failed == 2, "record failed ranges and failed single pages separately");
}

bool Sequences() {
	for (H mask = 0; mask < (1u<<14); ++mask) {
		b::Pending pending{k,14};
		H expanded = 0;
		bool same = true;
		auto emit = [&](H start, H length, H how) {
			if (!length || length%k || how!=d || !start || start%k || start+length>15*k) return false;
			const H bits = ((1u<<(length/k))-1) << (start/k-1);
			if (expanded & bits) same = false;
			expanded |= bits;
			return true;
		};
		for (H i = 0; i < 14; ++i) if (mask & (1u<<i)) pending.Push(emit,(1+i)*k,k,d);
		pending.Flush(emit);
		if (pending.counts.failed || pending.counts.retries || !same || expanded != mask) return false;
	}
	return true;
}
}  // namespace

int main() {
	Section("Decommit contiguous empty pages before leaving the pool lock");
	Boundaries();
	Refusal();
	Errors();
	Check(Sequences(), "every subset of fourteen pages, including alternating holes");
	return Failures();
}
