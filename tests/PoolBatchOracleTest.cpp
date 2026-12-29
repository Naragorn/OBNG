// Compare the Steam pool release loop before and after the two call-site
// edits. The lock and operating system are deterministic test ports.
// Decommitted pages become inaccessible until the capture is complete.
#include "Check.h"
#include "ExeImage.h"
#include "engine/memory/PoolBatch.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

namespace {
namespace batch = obng::engine::memory::pool_batch;
namespace site = batch::engine;
namespace pool = obng::engine::memory::pool_order::engine;
namespace image = obng::tests::exe_image;
using H = batch::Handle;
using Result = site::Result;
using Data = pool::Shape;
constexpr H k = batch::kPage;
constexpr unsigned n = 20;
constexpr H kSlots = 0x00b33080;
constexpr H kLock = 0x00b32b80;
constexpr H kEnter = 0x00401020;
constexpr H kLeave = 0x00401040;
using Bytes = std::array<std::uint8_t,n*2*k>;
struct State {
	std::array<Data,2> pools;
	std::array<std::array<std::uint16_t,n>,2> usage;
};
struct Capture {
	State state;
	Bytes bytes;
	std::vector<H> pages;
	unsigned calls = 0;
};
alignas(k) Bytes area;
State lists;
Capture result, expected;
site::Context* active{};
batch::Counts counts{};
unsigned depth = 0;
bool valid = true;

template<class P> H Address(P p) { return reinterpret_cast<H>(p); }

void __fastcall Enter(H self, H, H) {
	valid &= self == kLock && depth < 3;
	++depth;
}

void __fastcall Leave(H self, H) {
	valid &= self == kLock && depth > 0;
	--depth;
}

bool Simulate(H start, H length, H how) {
	const H off = start - Address(area.data());
	if (depth < 2 || depth > 3 || start%k || !length || length%k || how != batch::kDecommit ||
	    off >= area.size() || length > n*k-off%(n*k)) {
		valid = false;
		return false;
	}
	++result.calls;
	for (H i = 0; i < length; i += k) result.pages.push_back(start+i);
	if (mprotect(pool::Pointer(start),length,PROT_NONE)) valid = false;
	return true;
}

int __stdcall Decommit(H start, H length, H how) { return Simulate(start,length,how); }

int __stdcall Collect(H start, H length, H how) {
	return site::Page(active, Simulate, start, length, how);
}

void __fastcall Visit(void* self, void*) {
	valid &= depth == 2 && !active;
	auto call = [](H p) {
		using One = void(__thiscall*)(void*);
		reinterpret_cast<One>(site::kOne)(pool::Pointer(p));
	};
	counts.Add(site::Run(active, Simulate, Address(self), call));
	valid &= depth == 2 && !active;
}

bool Write(H address, const void* src, H length) {
	std::memcpy(pool::Pointer(address),src,length);
	return true;
}

void Replace(H address, H target) {
	auto jump = site::Patch::Code(address,target);
	jump[0] = 0xe9;
	Write(address,jump.data(),5);
}

bool Text(bool change) {
	return mprotect(pool::Pointer(image::kTextStart), image::kTextSize,
	                PROT_READ | (change ? PROT_WRITE : PROT_EXEC)) == 0;
}

bool Prepare() {
	if (!site::Original() || !Text(true)) return false;
	Replace(kEnter, Address(&Enter));
	Replace(kLeave, Address(&Leave));
	std::memset(pool::Pointer(kSlots),0,0x204);
	for (unsigned i = 0; i < 2; ++i) {
		const H p = Address(&lists.pools[i]);
		Write(kSlots + i*0x200,&p,4);
	}
	const H imported = Address(&Decommit);
	if (mprotect(pool::Pointer(image::kRdataStart),k,PROT_READ|PROT_WRITE)) return false;
	Write(site::kImport,&imported,4);
	return mprotect(pool::Pointer(image::kRdataStart),k,PROT_READ) == 0 && Text(false);
}

bool Install() {
	if (!Text(true)) return false;
	const site::Patch patch{Address(&Visit),Address(&Collect)};
	for (int stop : {1,2}) {
		int i = 0;
		auto fail = [&](H p, const void* src, H size) { return ++i != stop && Write(p,src,size); };
		if (patch.Apply(fail) != Result::Failed || !site::Original()) return false;
	}
	int i = 0;
	auto failedUndo = [&](H, const void*, H) { return ++i == 1; };
	if (patch.Apply(failedUndo) != Result::RollbackFailed || i != 3) return false;
	for (H place : {site::kOne+1,site::kAll+12,site::kProcess,site::kFree}) {
		auto* byte = static_cast<std::uint8_t*>(pool::Pointer(place));
		*byte ^= 1;
		const bool refused = !site::Original();
		*byte ^= 1;
		if (!refused) return false;
	}
	return patch.Apply(Write) == Result::Installed && patch.Apply(Write) == Result::Refused && Text(false);
}

void Populate(unsigned which, H stride, unsigned pattern, std::mt19937& random) {
	auto& p = lists.pools[which];
	auto& use = lists.usage[which];
	p.base = Address(area.data()) + which*n*k;
	p.use = Address(use.data());
	p.pages = n;
	p.stride = stride;
	const H per = k/stride;
	std::vector<H> items;
	for (unsigned page = 0; page < n; ++page) {
		// 0 all empty, 1 no empty pages, 2 alternating, 3 holes and runs.
		if (pattern == 3 && page%7 == 4) {
			use[page] = 0xffff;
			continue;
		}
		++p.committed;
		const bool live = pattern == 1 || (pattern == 2 && page%2) || (pattern == 3 && page%5 == 3);
		use[page] = live ? 1 + random()%per : 0;
		for (H i = use[page]; i < per; ++i) items.push_back(p.base + page*k + i*stride);
	}
	std::shuffle(items.begin(),items.end(),random);
	p.count = items.size();
	p.head = p.count ? items.front() : 0;
	for (H i = 0; i != p.count; ++i) {
		pool::Port::Write(items[i], {i ? items[i-1] : 0, i+1 == p.count ? 0 : items[i+1]});
	}
}

bool Run(H stride, unsigned pattern) {
	result.pages.clear();
	result.calls = 0;
	counts = {};
	area.fill(0x5a);
	lists = {};
	std::mt19937 random(stride*13+pattern);
	Populate(0,stride,pattern,random);
	Populate(1,520-stride,pattern,random);
	reinterpret_cast<void(*)()>(site::kAll)();
	if (mprotect(area.data(),area.size(),PROT_READ|PROT_WRITE)) return false;
	result.state = lists;
	result.bytes = area;
	return valid && !depth && !active;
}

bool Restore() {
	if (!Text(true)) return false;
	Write(site::kProcess,site::Patch::Code(site::kProcess,site::kOne).data(),5);
	Write(site::kFree,site::kCall,sizeof(site::kCall));
	return site::Original() && Text(false);
}

bool Compare(H stride, unsigned pattern) {
	if (!Run(stride,pattern)) return false;
	expected = result;
	if (!Install() || !Run(stride,pattern) || !Restore()) return false;
	if (result.pages != expected.pages || result.bytes != expected.bytes ||
	    std::memcmp(&result.state,&expected.state,sizeof(State))) return false;
	if (counts.refused || counts.failed || counts.retries || counts.calls != result.calls ||
	    counts.pages != expected.calls || result.calls > expected.calls) return false;
	return pattern != 0 || (expected.calls == 2*n && result.calls == 2);
}

bool Exercise() {
	unsigned original = 0, grouped = 0, listsChecked = 0;
	for (H stride = 8; stride <= 512; stride += 4) {
		for (unsigned pattern = 0; pattern != 4; ++pattern) {
			if (!Compare(stride,pattern)) {
				std::printf("  first failure at stride %u pattern %u\n",stride,pattern);
				return false;
			}
			original += expected.calls;
			grouped += result.calls;
			listsChecked += 2;
		}
	}
	std::printf("  %u pools, %u page calls versus %u range calls\n",listsChecked,original,grouped);
	return true;
}
}  // namespace

int main() {
	std::string where;
	if (!image::Map(&where)) {
		std::printf("SKIPPED: expected Steam 1.2.0416 reference at %s\n",where.c_str());
		return 77;
	}
	Section("MemoryPool::FreeUnusedPagesForAllPools 0x00402740");
	if (!Prepare()) return 1;
	Check(Exercise(), "same pool data, untouched payload, ordered page requests and balanced locks");
	return Failures();
}
