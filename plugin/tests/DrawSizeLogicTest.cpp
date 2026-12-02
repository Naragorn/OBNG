// [Probe] DrawSizeCensus and [Route] OcclusionCullSmall (plugin/src/DrawSizeLogic.h): a bound's radius on screen,
// its size class, the rule that leaves a small draw out, the alternation, the counts and the summary line.

#include "Check.h"
#include "DrawSizeLogic.h"

#include <cmath>
#include <string>

namespace sz = obng::plugin::draw_size;

int main() {
	Section("The focal length in pixels: the projection's x scale times half the eye's width");
	Check(std::fabs(sz::FocalPixels(0.8f, 4036) - 1614.4f) < 0.01f, "0.8 at 4036 px");

	Section("A bound's radius on screen");
	{
		const float eye[3] = {0, 0, 0};
		const float far[3] = {0, 1000, 0};
		Check(std::fabs(sz::ScreenRadius(far, 10.0f, eye, 1600.0f) - 16.0f) < 0.001f, "radius 10 at 1000 units with focal 1600: 16 px");
		const float diagonal[3] = {300, 400, 0};
		Check(std::fabs(sz::ScreenRadius(diagonal, 5.0f, eye, 1000.0f) - 10.0f) < 0.001f, "the distance is the straight one (500)");
		const float moved[3] = {100, 0, 0};
		const float eyeMoved[3] = {100, -200, 0};
		Check(std::fabs(sz::ScreenRadius(moved, 2.0f, eyeMoved, 1000.0f) - 10.0f) < 0.001f, "relative to the camera's place");
		const float near[3] = {0, 5, 0};
		Check(sz::ScreenRadius(near, 10.0f, eye, 1600.0f) == sz::kHuge, "the camera inside the bound: as large as can be");
		Check(sz::ScreenRadius(far, 1000.0f, eye, 1600.0f) == sz::kHuge, "the camera on the bound's surface: the same");
		Check(sz::ScreenRadius(far, 0.0f, eye, 1600.0f) == sz::kHuge, "no radius: never small");
		Check(sz::ScreenRadius(far, 10.0f, eye, 0.0f) == sz::kHuge, "no focal length: never small");
		Check(sz::ScreenRadius(far, std::nanf(""), eye, 1600.0f) == sz::kHuge, "a NaN radius: never small");
	}

	Section("The size classes: under 1, 2, 4, 8, 16, 32, 64, 128 px and the rest");
	Check(sz::kClasses == 9, "nine classes");
	Check(sz::Class(0.0f) == 0 && sz::Class(0.99f) == 0, "under 1");
	Check(sz::Class(1.0f) == 1 && sz::Class(1.99f) == 1, "an edge belongs to the class above");
	Check(sz::Class(3.9f) == 2 && sz::Class(4.0f) == 3 && sz::Class(127.9f) == 7, "the middle ones");
	Check(sz::Class(128.0f) == 8 && sz::Class(sz::kHuge) == 8, "the rest");

	Section("The rule");
	Check(sz::Small(3.0f, 4.0f, false, false, true), "under the limit, drawn, plain: left out");
	Check(!sz::Small(4.0f, 4.0f, false, false, true), "at the limit: drawn");
	Check(!sz::Small(3.0f, 0.0f, false, false, true), "limit 0: off");
	Check(!sz::Small(3.0f, 4.0f, true, false, true), "skinned: drawn");
	Check(!sz::Small(3.0f, 4.0f, false, true, true), "far LOD: drawn");
	Check(!sz::Small(3.0f, 4.0f, false, false, false), "left out by the culler already: not the rule's");

	Section("The counts");
	{
		sz::State s;
		s.Set(4.0f, false);
		Check(s.Limit() == 4.0f, "the limit as set");
		Check(s.Note(3.0f, false, false, true), "a small one is left out");
		Check(!s.Note(3.0f, true, false, true), "a small skinned one is not");
		Check(!s.Note(50.0f, false, false, true), "a large one is not");
		Check(!s.Note(0.5f, false, false, false), "one the culler left out is counted as hidden");
		s.NoteNear(true, true);
		s.NoteNear(true, false);
		s.NoteNear(false, false);
		s.NoteNear(false, true);
		Check(s.Total().nearSkinnedDrawn == 1 && s.Total().nearSkinnedHidden == 1 && s.Total().nearHidden == 2, "near: skinned drawn and hidden, every hidden");
		s.Pass();
		const sz::Counts& c = s.Total();
		Check(c.passes == 1 && c.drawn[2] == 2 && c.drawn[6] == 1 && c.hidden[0] == 1 && c.skinned == 1 && c.small == 1, "by class, the skinned, the rule's");
		s.NextWindow();
		Check(s.Limit() == 4.0f, "no alternation: the limit stays");
	}

	Section("The alternation: the first window without the rule, then in turn");
	{
		sz::State s;
		s.Set(8.0f, true);
		Check(s.Limit() == 0.0f && !s.Note(3.0f, false, false, true), "the first window draws everything");
		s.NextWindow();
		Check(s.Limit() == 8.0f && s.Note(3.0f, false, false, true), "the second leaves the small out");
		s.NextWindow();
		Check(s.Limit() == 0.0f, "the third draws everything again");
		s.Set(0.0f, true);
		s.NextWindow();
		Check(s.Limit() == 0.0f, "a limit of 0 never turns on");
	}

	Section("A window and its line");
	{
		sz::Counts last;
		last.passes = 10;
		last.drawn[0] = 100;
		sz::Counts now = last;
		now.passes = 110;
		now.drawn[0] = 1300;
		now.hidden[0] = 310;
		now.drawn[8] = 8020;
		now.skinned = 6100;
		now.small = 41250;
		now.nearSkinnedDrawn = 400;
		now.nearSkinnedHidden = 3;
		now.nearHidden = 5;
		last.nearSkinnedDrawn = 100;
		const sz::Counts w = sz::Window(now, last);
		Check(w.passes == 100 && w.drawn[0] == 1200 && w.hidden[0] == 310 && w.drawn[8] == 8020 && w.skinned == 6100 && w.small == 41250, "the differences");
		char line[900];
		sz::FormatSummary(w, 4.0f, line, sizeof(line));
		const std::string text(line);
		Check(text.find("(limit 4 px) - 100 passes") != std::string::npos, "the limit and the passes");
		Check(text.find("under 1 px 12.0 (3.1)") != std::string::npos, "the first class");
		Check(text.find("under 128 px 0.0 (0.0), 128 px and more 80.2 (0.0)") != std::string::npos, "the last two classes");
		Check(text.find("skinned 61.0 of the drawn; the rule left out 412.5 a pass") != std::string::npos, "the skinned and the rule's");
		Check(w.nearSkinnedDrawn == 300 && w.nearSkinnedHidden == 3 && w.nearHidden == 5, "the near ones' differences");
		Check(text.find("; within 150 units of the eye: skinned 0.03 hidden of 3.03, all hidden 0.05 a pass (3 skinned, 5 all in the window)") != std::string::npos,
		      "the near ones, a pass and in the window");
		char tiny[40];
		Check(sz::FormatSummary(w, 4.0f, tiny, sizeof(tiny)) > 0 && std::string(tiny).size() < sizeof(tiny), "a short buffer is not overrun");
		sz::FormatSummary(sz::Counts{}, 0.0f, line, sizeof(line));
		Check(std::string(line).find("0 passes") != std::string::npos, "an empty window: no division by zero");
	}
	return Failures();
}
