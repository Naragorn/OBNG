// Every flow of the alpha geometry index (plugin/src/AlphaGeometryIndexLogic.h).

#include "AlphaGeometryIndexLogic.h"
#include "Check.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

using namespace obng::plugin::alpha_geometry_index;

namespace {

// The original's search: the first node left whose geometry is the item (0x007AD041 - 0x007AD0FA).
struct Node {
	std::uint32_t node;
	std::uint32_t geometry;
	bool removed;
};

std::uint32_t Walk(std::vector<Node>& list, std::uint32_t item) {
	for (Node& n : list) {
		if (!n.removed && n.geometry == item) {
			n.removed = true;
			return n.node;
		}
	}
	return 0;
}

}  // namespace

int main() {
	Section("FadeGoesFirst: while the group is farther than the item; NaN never");
	{
		Check(FadeGoesFirst(10.0f, 5.0f), "the group farther: first");
		Check(!FadeGoesFirst(5.0f, 10.0f) && !FadeGoesFirst(5.0f, 5.0f), "nearer or equal: not");
		Check(!FadeGoesFirst(std::nanf(""), 5.0f) && !FadeGoesFirst(5.0f, std::nanf("")), "NaN either side: not (fcompp unordered skips)");
	}

	Section("PathOf: the item's draw");
	{
		Check(PathOf(false, true, 0, 0) == ItemPath::kImmediate, "no shade property, effects on: drawn at once");
		Check(PathOf(false, false, 0, 0) == ItemPath::kNothing, "no shade property, effects off: nothing");
		Check(PathOf(true, false, -1, 0) == ItemPath::kImmediate, "typeless outside mode 6: drawn at once");
		Check(PathOf(true, true, -1, 6) == ItemPath::kNothing, "typeless in mode 6: nothing");
		Check(PathOf(true, false, 3, 6) == ItemPath::kPass, "a typed property: its pass");
	}

	Section("ConstantsOf: what the pass's shader enables");
	{
		Check(ConstantsOf(false, 3) == Constants::kNone, "no shader: nothing");
		Check(ConstantsOf(true, 1) == Constants::kShadowLight && ConstantsOf(true, 5) == Constants::kShadowLight, "1 - 5: ShadowLightShader's");
		Check(ConstantsOf(true, 0) == Constants::kNone && ConstantsOf(true, 6) == Constants::kNone, "0 and 6: nothing");
		Check(ConstantsOf(true, 0x1B) == Constants::kLighting30, "0x1B: Lighting30Shader's");
	}

	Section("PassIndex: the walk's answers, item after item");
	{
		static PassIndex index;
		std::vector<Node> list = {{101, 7, false}, {102, 9, false}, {103, 7, false}, {104, 8, false}, {105, 9, false}, {106, 7, false}};
		index.Clear();
		bool added = true;
		for (const Node& n : list) {
			added = index.Add(n.node, n.geometry) && added;
		}
		Check(added, "added");
		Check(index.Count() == 6, "six nodes");
		const std::uint32_t items[] = {9, 7, 7, 5, 9, 9, 8, 7, 7};
		bool same = true;
		for (std::uint32_t item : items) {
			const std::uint32_t walked = Walk(list, item);
			const std::uint32_t taken = index.Take(item);
			same = same && walked == taken;
		}
		Check(same, "every item: the index takes the node the walk finds, 0 where it finds none");
		index.Clear();
		Check(index.Take(7) == 0 && index.Count() == 0, "cleared: nothing left");
		index.Add(201, 7);
		Check(index.Take(7) == 201 && index.Take(7) == 0, "a new generation keeps no old bucket");
	}

	Section("PassIndex: many geometries collide and stay apart; the limit");
	{
		static PassIndex index;
		index.Clear();
		bool all = true;
		for (std::uint32_t i = 0; i < PassIndex::kMaxNodes; ++i) {
			all = index.Add(1000 + i, 0x10000u * (i % 3000) + 4) && all;
		}
		Check(all, "kMaxNodes nodes over 3000 geometries added");
		Check(!index.Add(1, 1), "one over the limit: refused");
		Check(index.Take(4) == 1000 && index.Take(4) == 1000 + 3000 && index.Take(4) == 1000 + 6000 && index.Take(4) == 0, "a geometry's nodes in order");
		Check(index.Take(0x10000u * 2999 + 4) == 1000 + 2999, "the last bucket");
	}

	Section("OriginalThisFrame: the alternations");
	{
		Check(!OriginalThisFrame(0, true, 1), "no alternation: never the original");
		Check(OriginalThisFrame(1, true, 2) && !OriginalThisFrame(1, false, 3), "by window: the window decides");
		Check(OriginalThisFrame(2, false, 7) && !OriginalThisFrame(2, true, 8), "by frame: odd frames the original, whatever the window");
	}

	Section("FormatSummary");
	{
		Counts c;
		c.frames = 100;
		c.calls = 300;
		c.items = 3000;
		c.listNodes = 60000;
		c.passesDrawn = 2400;
		c.walkSteps = 0;
		c.mismatches = 2;
		c.ticks[1] = 50000;
		c.timedCalls[1] = 300;
		c.heavyCalls[0] = 4;
		c.heavyTicks[0] = 20000;
		c.heavyCalls[1] = 2;
		c.heavyTicks[1] = 2000;
		char line[600];
		FormatSummary(c, Mode::kIndexed, false, 1000.0, line, sizeof(line));
		const std::string text(line);
		Check(text.find("(indexed) - 100 frames, 3.0 calls a frame; a call: 10.0 items, 200.0 particle passes listed, 8.0 drawn") != std::string::npos, "the means");
		Check(text.find("calls over 100 passes: original 4 at 5000.0 us, rebuilt 2 at 1000.0 us") != std::string::npos, "the heavy calls apart");
		Check(text.find("mismatches 2") != std::string::npos && text.find("original 0.000, rebuilt 0.500") != std::string::npos, "mismatches and ms a frame");
		FormatSummary(Counts{}, Mode::kVerify, true, 0.0, line, sizeof(line));
		Check(std::string(line).find("(verify, the original in this window) - 0 frames") != std::string::npos, "empty and alternating");
	}
	return Failures();
}
