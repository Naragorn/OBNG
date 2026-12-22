#include "Check.h"
#include "NifFixture.h"
#include "engine/io/NifMerge.h"

#include <limits>
#include <set>

namespace {
using merge::Sphere;

// Keep each set of vertices inside its own translated source sphere.
void Move(Bytes& bytes, const Geometry& geo, Sphere bound) {
	const auto write = [&](const std::uint8_t* at, const void* src, unsigned n) {
		std::memcpy(bytes.data() + (at - bytes.data()), src, n);
	};
	write(geo.bounds.data(), bound.data(), 16);
	for (unsigned i = 0; i < geo.count; ++i) {
		const auto* at = geo.streams[0].data() + i * 12;
		float point[3];
		std::memcpy(point, at, 12);
		for (unsigned j = 0; j < 3; ++j) point[j] = bound[j] + point[j] * 0.125f;
		write(at, point, 12);
	}
}

MergedModel Pair(Sphere a, Sphere b, bool strip = false) {
	auto bytes = Scene(true, false, false, 4, strip);
	const SceneData s(bytes);
	Move(bytes, s.blocks[2].geo, a);
	Move(bytes, s.blocks[4].geo, b);
	const auto original = bytes;
	auto out = Merge(bytes);
	Check(original == bytes, "source still byte identical");
	return out;
}

void Locality(bool strip) {
	const Sphere start{0,0,0,2};
	Check(Pair(start, {100,0,0,2}, strip).bytes.empty(), "distant siblings keep separate culling");
	Check(Pair(start, {0,0,0,0.5f}, strip).bytes.empty(), "small nested detail stays separate");
	Check(Pair(start, {0.5f,0,0,2}, strip).bytes.empty(), "reject over 25 percent weighted area growth");
	Check(Pair(start, {0,0,0,0}, strip).bytes.empty(), "zero-radius bound is ineligible");
	const Sphere close{0.24f,0.32f,0,2};
	auto merged = Pair(start, close, strip);
	Check(merged.removed == 1, "close siblings remain eligible");
	if (merged.bytes.empty()) return;
	const SceneData result(merged.bytes);
	const auto b = merge::ReadSphere(result.blocks[2].geo.bounds);
	Check(b[3] <= 2.20001f && b[3] >= 2.2f, "tight diagonal radius");
	for (auto src : {start,close})
		Check(merge::Distance(b, src) + src[3] <= b[3], "sphere contains both inputs");
}

void Mixed() {
	auto bytes = Scene();
	SceneData s(bytes);
	Move(bytes, s.blocks[2].geo, {0,0,0,2});
	Move(bytes, s.blocks[4].geo, {100,0,0,2});
	// Duplicate shape and data records in the parsed test scene only.
	for (unsigned id : {1u,3u}) {
		auto shape = s.blocks[id];
		auto data = s.blocks[shape.data];
		const auto next = static_cast<unsigned>(s.blocks.size());
		s.blocks[0].children.push_back(next);
		shape.data = next + 1;
		s.blocks.push_back(shape);
		s.blocks.push_back(data);
		s.users.insert(s.users.end(), {0,1});
		s.parent.insert(s.parent.end(), {0,None});
	}
	auto groups = merge::PlanGroups(s);
	Check(groups.size() == 2, "interleaved neighbors survive an outlier");
	if (groups.size() == 2) {
		Check(groups[0].shapes == merge::Group{1,6} && groups[1].shapes == merge::Group{3,8},
		      "retain child order within local groups");
	}
}

void Limits() {
	const merge::Coverage big{{0,0,0,2},4000,1000,2};
	const merge::Coverage small{{0,0,0,1},1,1,1};
	Check(merge::Combine(big, small).Cost() > merge::MaxGrowth, "tiny detail protected despite few triangles");
	const merge::Coverage edge{{0,0,0,1.5f},9,5,1};
	Check(edge.Cost() == merge::MaxGrowth, "inclusive growth limits");
	const Sphere a{65536,0,0,1}, b{65536.0078125f,0,0,1};
	const auto bound = merge::Enclose(a, b);
	Check(merge::Distance(a, bound) + 1 <= bound[3] && merge::Distance(b, bound) + 1 <= bound[3],
	      "rounded center still encloses both spheres");
}

void BoundedSearch() {
	auto bytes = Scene();
	SceneData s(bytes);
	std::array<Sphere, 20> bounds{};
	merge::Group candidates;
	for (unsigned i = 0; i < bounds.size(); ++i) {
		// Nested spheres spaced by a factor of three cannot share a cluster.
		bounds[i] = {0,0,0,std::pow(3.f, static_cast<float>(i / 2)) * 2};
		auto shape = s.blocks[1];
		auto data = s.blocks[2];
		data.geo.bounds = View(reinterpret_cast<const std::uint8_t*>(bounds[i].data()), 16);
		auto id = static_cast<unsigned>(s.blocks.size());
		shape.data = id + 1;
		s.blocks.push_back(shape);
		s.blocks.push_back(data);
		candidates.push_back(id);
	}
	merge::Clusters out;
	merge::Split(s, candidates, out);
	std::set<unsigned> emitted;
	for (const auto& cluster : out) {
		Check(cluster.shapes.size() == 2, "eviction emits one pair");
		for (auto id : cluster.shapes) emitted.insert(id);
	}
	Check(out.size() == 10 && emitted.size() == 20, "bounded search never duplicates or loses a pair");
}
}  // namespace

int main() {
	Locality(false);
	Locality(true);
	Mixed();
	Limits();
	BoundedSearch();
	Check(Pair({0,0,0,2}, {std::numeric_limits<float>::infinity(),0,0,2}).bytes.empty(), "nonfinite rejected");
	return Failures();
}
