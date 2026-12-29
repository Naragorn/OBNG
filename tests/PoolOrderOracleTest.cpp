// Compare every byte of the same pool after the local EXE's merge sort
// and after the rebuilt ordering. No allocator, OS page release or game
// service is called by MemoryPool::MergeSortList itself.
#include "Check.h"
#include "ExeImage.h"
#include "engine/diagnostics/ImageSpan.h"
#include "engine/memory/PoolOrder.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

namespace {
namespace p = obng::engine::memory::pool_order;
namespace eng = p::engine;
using H = p::Handle;
using Sort = H(__thiscall*)(void*, H);
constexpr unsigned kPages = 65;
using Storage = std::array<std::uint8_t,p::kPage*kPages>;
alignas(p::kPage) Storage memory;
Storage expected;
p::Workspace scratch;
std::array<std::uint16_t,kPages> use;

H Address(const void* ptr) {
	static_assert(sizeof(void*) == sizeof(H));
	return reinterpret_cast<H>(ptr);
}

void Set(const std::vector<H>& items) {
	for (std::size_t i = 0; i < items.size(); ++i) {
		eng::Port::Write(items[i], {i ? items[i-1] : 0, i+1 < items.size() ? items[i+1] : 0});
	}
}

bool Compare(eng::Shape& object, const std::vector<H>& items) {
	const H first = items.front();
	object.head = first;
	object.count = items.size();
	const eng::Source source(Address(&object));
	p::Index index(source.pool);
	if (source.Prepare(index,scratch,items.back()) != p::Status::Shape) return false;
	Set(items);
	if (source.Prepare(index,scratch,first) != p::Status::Ready) return false;
	const auto original = reinterpret_cast<Sort>(eng::kSort);
	const auto want = original(&object,first);
	if (!index.Same(scratch,source.port,want)) return false;
	expected = memory;
	Set(items);
	if (source.Prepare(index,scratch,first) != p::Status::Ready) return false;
	const auto got = index.Ordered(scratch,eng::Port::Write);
	return want == got && expected == memory;
}

bool Exercise() {
	std::mt19937 rng(402190);
	eng::Shape pool{};
	pool.base = Address(memory.data());
	pool.use = Address(use.data());
	pool.pages = use.size();
	std::vector<H> items;
	unsigned lists = 0, total = 0;
	for (unsigned step = 8; step <= 512; step += 4) {
		pool.stride = step;
		memory.fill(0x5a);
		items.clear();
		for (unsigned page = 0; page < kPages; ++page) {
			if (page % 7 == 1) {
				use[page] = 0xffff;
				continue;
			}
			use[page] = 0;
			for (unsigned i = 0; i < p::kPage / step; ++i) {
				if (page % 4 == 0 || rng() % 3 == 0) items.push_back(pool.base + page*p::kPage + i*step);
				else ++use[page];
			}
		}
		for (int order = 0; order != 3; ++order) {
			if (order == 1) std::reverse(items.begin(),items.end());
			if (order == 2) std::shuffle(items.begin(),items.end(),rng);
			if (!Compare(pool,items)) {
				std::printf("  first difference at stride %u order %d\n",step,order);
				return false;
			}
			total += items.size();
			++lists;
		}
	}
	std::printf("  %u lists with %u free blocks\n",lists,total);
	return true;
}
}  // namespace

int main() {
	std::string where;
	if (!obng::tests::exe_image::Map(&where)) {
		std::printf("SKIPPED: expected Steam 1.2.0416 reference at %s\n", where.c_str());
		return 77;
	}
	using obng::engine::diagnostics::MatchesImage;
	if (!MatchesImage(eng::kSort, 0x00402278, 0x31baa675u) ||
	    !MatchesImage(0x00402640, 0x00402730, 0xa713cabfu)) {
		std::fputs("Wrong pool sort or caller\n", stderr);
		return 1;
	}
	Section("MemoryPool::MergeSortList 0x00402190");
	Check(Exercise(), "original head, both links and untouched payload across all pool strides");
	return Failures();
}
