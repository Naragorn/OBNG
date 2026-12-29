#include "Check.h"
#include "engine/memory/PoolOrderLogic.h"

#include <algorithm>
#include <random>
#include <unordered_map>
#include <vector>

namespace {
namespace p = obng::engine::memory::pool_order;
using p::Handle;
using p::Status;
constexpr Handle kBase = 0xfff00000u;
p::Workspace work;

struct List {
	std::unordered_map<Handle,p::Links> links;
	unsigned missing = ~0u;
	bool Committed(unsigned page) const { return page != missing; }
	Handle Next(Handle h) const { return links.at(h).next; }
	p::Links Read(Handle h) const { return links.at(h); }
	void Set(const std::vector<Handle>& values) {
		links.clear();
		Handle prior = 0;
		for (auto h : values) {
			if (prior) links.at(prior).next = h;
			links.emplace(h, p::Links{prior,0});
			prior = h;
		}
	}
};

bool Sizes() {
	std::mt19937 rng(4086);
	List list;
	for (unsigned step = 8; step <= 512; step += 4) {
		std::vector<Handle> values;
		for (unsigned page : {0, 1, 5, 11, 31, 32, 63, 64, 130, 211, 255}) {
			for (unsigned i = 0; i < p::kPage / step; ++i) values.push_back(kBase + page*p::kPage + i*step);
		}
		std::shuffle(values.begin(), values.end(), rng);
		list.Set(values);
		p::Index index({kBase,256,step,static_cast<unsigned>(values.size())});
		if (index.Build(work, list, values.front()) != Status::Ready) return false;
		std::sort(values.begin(), values.end());
		list.Set(values);
		if (!index.Same(work,list,values.front()) || index.Same(work,list,values.back())) return false;
		list.links.at(values.back()).next = 1;
		if (index.Same(work,list,values.front())) return false;
		list.links.at(values.back()).next = 0;
		list.links.at(values.front()).previous = 1;
		if (index.Same(work,list,values.front())) return false;
	}
	return true;
}

void Refusal() {
	p::Pool pool{kBase, 1, 12, 64};
	std::vector<Handle> input;
	for (unsigned i = 0; i < pool.count; ++i) input.push_back(kBase + (i*12));
	List list;
	list.Set(input);
	const auto check = [&](p::Pool shape, Handle head = kBase) {
		return p::Index(shape).Build(work, list, head);
	};
	Check(check(pool) == Status::Ready, "minimum accepted count");
	Check(check({kBase,1,12,63}) == Status::Small, "small lists stay with the original");
	Check(check({kBase,1,12,65}) == Status::Chain, "short input");
	Check(check({kBase,1,12,342}) == Status::Shape, "more blocks than a page holds");
	list.links[input.back()].next = kBase;
	Check(check(pool) == Status::Chain, "extra link past the reported end");
	list.links[input[2]].next = input[1];
	Check(check(pool) == Status::Chain, "cycle inside the reported span");
	list.Set(input);
	list.missing = 0;
	Check(check(pool) == Status::Chain, "an uncommitted page is not read");
	list.missing = ~0u;
	for (auto h : {0u,kBase-12,kBase+1,kBase+4092,kBase+4096}) {
		Check(check(pool,h) == Status::Chain, "invalid, misaligned or in page padding");
	}
	for (auto step : {0u,4u,9u,4097u}) {
		Check(check({kBase,256,step,64}) == Status::Shape, "invalid block size");
	}
	for (auto base : {0u,kBase+1,0xfffff000u}) {
		Check(check({base,2,12,64}) == Status::Shape, "unaligned, null or wrapping reservation");
	}
	Check(check({kBase,0,12,64}) == Status::Shape && check({4096,p::kMaxPages+1,12,64}) == Status::Shape, "page count");
	Check(check(pool) == Status::Ready && list.links.at(input[0]).next == input[1], "reuse after a refused chain");
}

struct Sparse {
	static bool Committed(unsigned) { return true; }
	Handle Next(Handle h) const { return h == last ? 0 : h + p::kPage; }
	Handle last;
};

void Capacity() {
	constexpr unsigned n = p::kWords / 16;  // 512 eight-byte slots each
	constexpr Handle base = p::kPage;
	const Sparse port{base + (n-1)*p::kPage};
	p::Index index({base,p::kMaxPages,8,n});
	Check(index.Build(work, port, base) == Status::Ready, "exactly enough space");
	unsigned count = 0;
	bool good = true;
	const auto head = index.Ordered(work, [&](Handle h, p::Links l) {
		good &= h == base + count*p::kPage && l.previous == h-p::kPage && l.next == port.Next(h);
		++count;
	});
	Check(head == base && count == n && good, "last complete row and link");
	p::Index larger({base,p::kMaxPages,8,n+1});
	Check(larger.Build(work, Sparse{port.last + p::kPage}, base) == Status::Capacity, "one more page refuses before any writes");
	Check(index.Build(work, port, base) == Status::Ready, "workspace is reusable immediately after overflow");
}
}  // namespace

int main() {
	Section("Free block order and refusal before mutation");
	Check(Sizes(), "unsigned order over sparse and dense pages, strides 8 to 512, both links and head");
	Refusal();
	Capacity();
	return Failures();
}
