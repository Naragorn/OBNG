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
	Check(Build(List{3,3},List{1,1,1,2,3,4},5,2).size()==9, "degenerates preserved");
}
}

int main() {
	Lookup();
	PhysicsWorkers();
	Parents();
	Join();
	return Failures();
}
