#include "Check.h"
#include "engine/loading/EnableChildIndex.h"
#include "engine/physics/HavokStripCache.h"
#include "engine/scene/StripJoin.h"

#include <array>
#include <thread>
#include <vector>

using namespace obng::engine;
using U = std::uint32_t;
using List = std::vector<std::uint16_t>;

namespace {
void Lookup() {
	using namespace stripcache;
	Entry cache;
	Key key{4,5,6,1};
	List lengths{3,5,7,3,4,19,4,8};
	auto probe = [&](U tri) { return cache.Find(key, lengths, 37, tri); };
	U pos = 0, index = 0;
	for (U len : lengths) {
		for (U i = 0; i < len - 2; ++i) {
			Check(probe(index++) == pos + i, "original strip offset");
		}
		pos += len;
	}
	Check(probe(37) == Missing && probe(0xfffff) == Missing, "out of range");
	Check(probe(2) == 4 && probe(0) == 0, "backwards lookup");
	std::swap(lengths[0], lengths[1]);
	++key.revision;
	Check(probe(2) == 2, "same memory reused after destruction");
	std::swap(lengths[0], lengths[1]);
	key.lengths = 12;
	Check(probe(2) == 4, "new length array");
	++key.revision;
	lengths[2] = 1;
	Check(probe(0) == Missing && probe(3) == Missing, "short input not cached");
	Check(cache.Find(key, List(MaxStrips+1, 3), MaxStrips+1, 0) == Missing, "limit");
	lengths[2] = 7;
	Check(cache.Find(key, lengths, 38, 0) == Missing, "inconsistent geometry");
	List worst(MaxStrips, 3);
	worst[0] += 65535 - MaxStrips;
	key.revision++;
	Check(cache.Find(key, worst, 65535, 65534) == 65534 + (MaxStrips-1)*2, "no offset truncation");
}

void Parents() {
	using namespace children;
	Index index;
	std::array<Node,9> nodes{};
	nodes[1] = {35,2};
	nodes[2] = {11,0};
	auto get = [&](U id) { return nodes.at(id); };
	auto add = [&](U list, U child) { return index.Plan(list,child,get); };
	Check(add(1,11)==Decision::Present, "seed existing list including tail");
	Check(add(1,21)==Decision::Insert, "add missing");
	nodes[3]=nodes[1];
	nodes[1]={21,3};
	index.Applied(1,21,nodes[1]);
	Check(add(1,21)==Decision::Present && add(1,11)==Decision::Present, "retains membership");
	nodes[4] = {22,0};
	Check(add(4,11)==Decision::Insert, "parent independent");
	index.Forget(4);
	nodes[4]={11,0};
	Check(add(4,11)==Decision::Present, "new parent using old address");
	nodes[1] = {11,0};
	Check(add(1,21)==Decision::Insert, "external head change reseeds");
	index.Forget(1);
	nodes[1] = {11,2};
	nodes[2] = {35,0};
	Check(add(1,35)==Decision::Present, "linked tail seen");
	index.Forget(1);
	nodes[2] = {40,0};
	Check(add(1,35)==Decision::Insert, "tail removal invalidates");
	Check(add(0,21)==Decision::Original && add(4,0)==Decision::Original, "null inputs");
	nodes[5]={9,5};
	Check(add(5,2)==Decision::Original, "cycle declined");
	nodes[6]={0,0};
	Check(add(6,123)==Decision::Insert, "empty list");
	index.Applied(6,123,nodes[6]);
	Check(add(6,123)==Decision::Insert, "failed insertion never becomes cached");
}

void PhysicsWorkers() {
	using namespace stripcache;
	Slot slot;
	List lengths{3,5,7,3,4,19,4,8};
	auto find = [&]() { return slot.Find(4,5,6,lengths,37,2); };
	Check(find() == 4, "physics worker can be different from the installer");
	std::swap(lengths[0], lengths[1]);
	slot.Invalidate();
	Check(find() == 2, "replacement invalidates a reused slot");
	Check(slot.Find(7,8,9,lengths,37,40) == Missing && find() == 2, "decline releases slot");

	std::atomic<unsigned> bad{};
	auto exercise = [&](U id, List input, U expected) {
		for (int i = 0; i < 20000; ++i) {
			if (i % 7 == 0) slot.Invalidate();
			const auto answer = slot.Find(id,5,6,input,37,2);
			if (answer != Missing && answer != expected) ++bad;
		}
	};
	auto other = lengths;
	std::swap(other[0],other[1]);
	std::thread first(exercise,4,lengths,2);
	exercise(8,other,4);
	first.join();
	Check(bad == 0 && find() == 2, "contended workers never consume another mesh's offset");
}

void OffsetBoundaries() {
	using namespace stripcache;
	Slot slot;
	Recent recent;
	Key key{32,48,64,1};
	for (U triangles : {8u, 37u, 128u, 511u, 512u, 513u, 4095u, 4096u, 4097u, 8192u, 65535u, 16u}) {
		const U n = triangles < 200 ? 8 : 151;
		List lengths(n,3);
		std::vector<U> expected;
		for (U i = n; i < triangles; ++i) ++lengths[(i*131u)%n];
		U pos=0;
		for (auto length : lengths) {
			for (unsigned t=2; t<length; ++t) expected.push_back(pos+t-2);
			pos+=length;
		}
		slot.Invalidate();
		auto lookup=[&](U t) { return slot.Locate(recent,key.data,key.lengths,key.points,lengths,triangles,t); };
		bool exact=true;
		for (U t=triangles; t>0; --t)
			exact &= lookup(t-1)==expected[t-1];
		Check(exact && lookup(triangles)==Missing, "all offsets across representation changes");
	}
	Check(sizeof(Entry)<=8300, "bounded per-bucket memory");
	Check(sizeof(Recent)<=1088, "one small lookup table per worker");
	List lengths{3,5,7,3,4,19,4,8};
	auto get=[&](U id, U count=37) { return slot.Locate(recent,id,5,6,lengths,count,2); };
	Check(get(4)==4 && get(4)==4, "repeat a small query");
	std::swap(lengths[0], lengths[1]);
	std::thread clear([&] { slot.Invalidate(); });
	clear.join();
	Check(get(4)==2, "foreign-thread invalidation drops the last mesh");
	std::swap(lengths[0], lengths[1]);
	Check(get(8)==4, "bucket collision must still compare the data identity");
	Check(get(8,38)==Missing && get(8,36)==Missing, "refuse length mismatch in either direction");
	lengths[2]=1;
	Check(get(8)==Missing, "partial table is never used");
	lengths[2]=7;
	Check(get(8)==4, "failed table build can recover");
}

void CompactBridges() {
	using namespace stripjoin;
	const List pair{4,4}, src{0,1,2,3,2,3,4,5};
	std::array<std::uint16_t,12> target{};
	auto output=[&](std::size_t n){ return std::span(target).first(n); };
	Check(BuildInto(pair,src,6,4,output)==6 && target[5]==5, "direct write into caller memory");
	target.fill(42);
	auto shortBuffer=[&](std::size_t n) { return std::span(target).first(n-1); };
	Check(BuildInto(pair,src,6,4,shortBuffer)==0 && target[0]==42, "short output untouched");
	Check(BuildInto(pair,src,6,4,[](auto){ return std::span<std::uint16_t>{}; })==0, "allocation refused");
	Check(BuildInto(pair,src,5,4,output)==0 && target[0]==42, "invalid indices leave output untouched");
	auto check=[](const List& lengths, const List& indices, unsigned expected) {
		const auto result=Build(lengths,indices,10,static_cast<U>(indices.size()-2*lengths.size()));
		Check(result.size()==expected && Equivalent(lengths,indices,result), "compact connection keeps every oriented face");
	};
	check({4,4},{0,1,2,3,2,3,4,5},6);
	check({4,4},{0,1,2,3,3,4,5,6},8);
	check({3,4},{0,1,2,2,3,4,5},8);
	check({3,3},{0,1,2,3,4,5},8);
	check({3,5},{0,1,2,3,3,4,5,6},9);
	bool exact=true;
	U state=17;
	for (U n=0; n<3000; ++n) {
		List lengths,indices;
		auto next=[&](){ state=state*1664525u+1013904223u; return state>>16; };
		unsigned max=0;
		for (U i=0;i<2+n%9;++i) {
			const auto len=3+next()%8;
			lengths.push_back(static_cast<std::uint16_t>(len));
			max+=(i ? 2+max%2 : 0)+len;
			for (U j=0;j<len;++j) indices.push_back(static_cast<std::uint16_t>(next()%5));
		}
		const auto result=Build(lengths,indices,5,static_cast<U>(indices.size()-2*lengths.size()));
		exact &= !result.empty() && result.size()<=max && Equivalent(lengths,indices,result);
	}
	Check(exact, "mixed winding and repeated endpoints never cost additional indices");
}

void Join() {
	using namespace stripjoin;
	const List lengths{3,4,3}, points{0,1,2,3,4,5,6,0,2,4};
	const auto original=points;
	auto out=Build(lengths,points,7,4);
	Check(points==original, "never change input");
	Check(out==List{0,1,2,2,2,3,3,4,5,6,6,0,0,2,4}, "preserve winding across odd and even runs");
	Check(Equivalent(lengths, points, out), "same ordered triangles");
	if (!out.empty()) out.back()=3;
	Check(!Equivalent(lengths, points, out), "changed triangle rejected");
	Check(Build(lengths,points,6,4).empty(), "out of range index");
	Check(Build(lengths,points,7,5).empty(), "wrong triangle count");
	Check(Build({lengths.data(),2},points,7,3).empty(), "trailing indices");
	Check(Build(List{2,4},List(6),7,2).empty(), "bad strip");
	Check(Build(List{4},List(4),7,2).empty(), "single strip");
	Check(Build(List{32767,32768},List(65535),7,65531).empty(), "overflow with stitches");
	const List repeated{1,1,1,2,3,4};
	Check(Equivalent(List{3,3},repeated,Build(List{3,3},repeated,5,2)), "degenerates introduce no new faces");
}
}

int main() {
	Lookup();
	OffsetBoundaries();
	CompactBridges();
	PhysicsWorkers();
	Parents();
	Join();
	return Failures();
}
