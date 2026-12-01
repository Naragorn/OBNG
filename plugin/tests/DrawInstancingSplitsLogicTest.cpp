// Every flow of the draw instancing's splits line (plugin/src/DrawInstancingSplitsLogic.h).

#include "Check.h"
#include "DrawInstancingSplitsLogic.h"

#include <string>

using namespace obng::plugin::draw_instancing;

namespace {

Key KeyOf(std::uint32_t data, std::uint32_t pass) {
	Key k;
	k.w[kWordData] = data;
	k.w[kWordPass] = pass;
	return k;
}

}  // namespace

int main() {
	Section("PairSet: new once, then the kept value; emptied by Clear; full says new and counts");
	{
		static PairSet<4> s;
		Check(s.Insert(1, 2, 7) == PairSet<4>::kNew, "a new pair");
		Check(s.Insert(1, 2, 9) == 7, "seen again: the value it was kept with");
		Check(s.Insert(2, 1, 8) == PairSet<4>::kNew, "the pair's order counts");
		Check(s.Insert(3, 3, 0) == PairSet<4>::kNew && s.full == 1, "half full: reported new, not kept, counted");
		Check(s.Insert(3, 3, 0) == PairSet<4>::kNew && s.full == 2, "still not kept");
		Check(s.Insert(1, 2, 0) == 7, "the kept ones are still found");
		s.Clear();
		Check(s.Insert(1, 2, 5) == PairSet<4>::kNew && s.Insert(1, 2, 0) == 5, "after Clear: empty, kept anew");
	}

	Section("Splits per flush: groups by pass and mesh, and the words that split them");
	{
		static Pending p;
		Key a = KeyOf(10, 1);
		Key b = KeyOf(10, 1);
		b.w[kWordLights] = 5;
		Key c = KeyOf(10, 1);
		c.w[kWordMaterial] = 6;
		c.w[kWordLights] = 5;
		Key d = KeyOf(20, 1);
		p.Add(a, 1, 1);
		p.Add(a, 2, 2);
		p.Add(b, 3, 3);
		p.Add(b, 4, 4);
		p.Add(b, 5, 5);
		p.Add(c, 6, 6);
		p.Add(d, 7, 7);
		static Splits s;
		s.NewFrame();
		s.Add(p);
		Check(s.counts.records == 7 && s.counts.groups == 4 && s.counts.meshGroups == 2, "seven records, four groups, two meshes");
		Check(s.counts.differs[kWordLights] == 4 && s.counts.differs[kWordMaterial] == 1 && s.counts.differs[kWordData] == 0, "lights split four records off, the material one");
		s.Add(p);
		Check(s.counts.records == 14 && s.counts.meshGroups == 4 && s.counts.differs[kWordLights] == 8, "a second flush adds up (the meshes found anew)");
		Check(s.counts.frameGroups == 4 && s.counts.frameMeshGroups == 2 && s.counts.frameDataGroups == 2, "the same groups again in the frame: not counted twice");
		char line[900];
		FormatSplits(s.counts, 4, line, sizeof(line));
		const std::string text(line);
		Check(text.find("lights 8") != std::string::npos && text.find("material 2") != std::string::npos, "the line names the words");
		Check(text.find("over the frame (flushes taken together) 4 groups, by pass and mesh 2, by mesh alone 2;") != std::string::npos, "the line has the frame's counts");
		Check(text.find("ran full") == std::string::npos, "no full set, no warning");
		Check(text.find("(counted in one frame of 4)") != std::string::npos, "the line says which frames it counted");
		p.Clear();
	}

	Section("Splits per frame: the flushes and the pass ids taken out");
	{
		static Pending first;
		static Pending second;
		first.Add(KeyOf(10, 1), 1, 1);
		first.Add(KeyOf(10, 1), 2, 2);
		first.Add(KeyOf(10, 2), 3, 3);
		first.Add(KeyOf(20, 1), 4, 4);
		second.Add(KeyOf(10, 1), 5, 5);
		second.Add(KeyOf(30, 1), 6, 6);
		static Splits s;
		s.NewFrame();
		s.Add(first);
		s.Add(second);
		Check(s.counts.groups == 5 && s.counts.meshGroups == 5, "per flush: five groups");
		Check(s.counts.frameGroups == 4, "over the frame: mesh 10 in pass 1 is one group across both flushes");
		Check(s.counts.frameMeshGroups == 4, "by pass and mesh: the same four");
		Check(s.counts.frameDataGroups == 3, "by mesh alone: 10's two passes are one");
		s.NewFrame();
		s.Add(second);
		Check(s.counts.frameGroups == 6 && s.counts.frameDataGroups == 5, "a new frame finds its groups anew");
	}

	Section("Splits: a frame with more groups than its set keeps says so");
	{
		static Pending p;
		static Splits s;
		s.NewFrame();
		for (std::uint32_t flush = 0; flush < 5; ++flush) {
			for (std::uint32_t m = 0; m < 1000; ++m) {
				p.Add(KeyOf(flush * 1000 + m, 1), m, m);
			}
			s.Add(p);
			p.Clear();
		}
		Check(s.counts.groups == 5000 && s.counts.full > 0, "5000 meshes in a frame: the frame's sets ran full");
		Check(s.counts.frameGroups == 5000, "each reported new: the count is a ceiling, as the line says");
		char line[900];
		FormatSplits(s.counts, 4, line, sizeof(line));
		Check(std::string(line).find("(a set ran full: too high)") != std::string::npos, "the line warns");
	}

	return Failures();
}
