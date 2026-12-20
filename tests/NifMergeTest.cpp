#include "Check.h"
#include "NifFixture.h"
#include "engine/io/NifMerge.h"

#include <limits>

namespace {
void Merged(bool strip, unsigned tangent) {
	auto src = Scene(true, false, false, tangent, strip);
	const auto original = src;
	const auto out = Merge(src);
	Check(src == original, "input never mutated");
	Check(out.removed == 1 && out.groups == 1 && !out.bytes.empty(), "one sibling consolidated");
	if (out.bytes.empty()) return;
	SceneData s(out.bytes);
	Check(s.blocks.size() == (tangent ? 5 : 4) && s.blocks[0].children == std::vector<unsigned>{1}, "no orphan donor blocks");
	Check(s.blocks[1].props == std::vector<unsigned>{3} && s.blocks[3].type == "NiMaterialProperty", "material reference rebased");
	const auto& geo = s.blocks[2].geo;
	Check(geo.count == 8 && geo.streams.size() == 2, "all positions and UVs preserved");
	Check(geo.streams[1][26] == 0x80 && geo.streams[1][58] == 0, "UV seam not welded");
	using List = std::vector<std::uint16_t>;
	if (strip) {
		Check(geo.strips == std::vector<unsigned>{10} && geo.indices == List{0,1,2,3,3,4,4,5,6,7}, "one strip with degenerate bridge");
	} else {
		Check(geo.triangles == 4 && geo.indices == List{0,1,2,2,1,3,4,5,6,6,5,7}, "triangle order and rebasing exact");
	}
	if (tangent) {
		const auto& extra = s.blocks[4].extra;
		Check(extra.size() == 192 && !extra[0] && extra[48] == 1 && !extra[96] && extra[144] == 1,
		      "external tangent and binormal streams concatenated separately");
	}
	Check(Merge(out.bytes).bytes.empty(), "one group reaches fixed point");
}
}  // namespace

int main() {
	unsigned copied = 0, originals = 0;
	auto rejectCopy = [&] { ++copied; return false; };
	auto fallback = [&] { ++originals; return true; };
	Check(merge::Submit(false, rejectCopy, fallback) == merge::Result::Original && !copied && originals == 1, "no candidate uses original once");
	Check(merge::Submit(true, rejectCopy, fallback) == merge::Result::Retry && copied == 1 && originals == 2, "failed copy retries original once");
	Check(merge::Submit(true, [] { return true; }, fallback) == merge::Result::Merged && originals == 2, "accepted copy skips original");
	Check(merge::Submit(true, rejectCopy, [] { return false; }) == merge::Result::Failed, "original failure propagated");
	for (bool strips : {true,false}) for (unsigned tangents : {0u,4u}) Merged(strips, tangents);
	Check(Merge(Scene(false,true)).bytes.empty() && Merge(Scene(false,false,true)).bytes.empty(), "bad indices and skins refused");
	Check(Merge(Scene(false,false,false,1)).bytes.empty(), "different tangent layouts");
	Check(Merge(Scene(false,false,false,3)).bytes.empty(), "shared extra not removed");
	auto src = Scene();
	SceneData s(src);
	auto altered = [&](std::size_t offset, std::uint32_t val) {
		auto v = src;
		std::memcpy(v.data() + offset, &val, 4);
		return Merge(v).bytes.empty();
	};
	auto start = s.blocks[1].transform.data() - src.data();
	Check(altered(start, 0x3f800000), "distinct transforms protected");
	Check(altered(start + 56, 0), "different properties");
	Check(altered(start + 60, 4), "collision link refused");
	Check(altered(s.blocks[5].end - 4, 0x3f000000), "material opacity");
	Check(altered(s.blocks[2].geo.countAt + 5, 0x7fc00000), "non-finite vertex");
	Check(altered(s.blocks[4].geo.bounds.data() - src.data() + 12, 0xbf800000), "negative radius");
	Check(!merge::Fits(65535,1,4,4,false) && !merge::Fits(2,2,65530,4,true), "combined vertex and strip limits");
	Check(!merge::Fits(4,4,196605,3,false), "combined triangle limit");
	auto odd = std::vector<std::uint16_t>{0,1,2};
	const std::uint16_t next[] = {0,1,2};
	merge::JoinStrip(odd, next, 3);
	Check(odd == std::vector<std::uint16_t>{0,1,2,2,2,3,3,4,5}, "odd strip keeps second winding");
	bool rejected = true;
	for (unsigned i = 0; i < src.size(); ++i) rejected &= Merge(View(src).first(i)).bytes.empty();
	Check(rejected, "refuse all truncated copies");
	return Failures();
}
