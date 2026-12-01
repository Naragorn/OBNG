// [Route] DrawInstancing's learning line (plugin/src/DrawInstancingLearnLogic.h): the notes by kind, the unknown
// vertex programs counted (the first eight distinct ones), the line.

#include "Check.h"
#include "DrawInstancingLearnLogic.h"

#include <string>

namespace di = obng::plugin::draw_instancing;

int main() {
	Section("Notes by kind");
	di::LearnSeen s;
	s.NoteKind(0), s.NoteKind(4), s.NoteKind(4), s.NoteKind(9);
	Check(s.byKind[0] == 1 && s.byKind[4] == 2 && s.byKind[1] == 1, "counted by kind; a kind past the table wraps instead of writing past it");

	Section("Unknown vertex programs");
	s.NoteUnknown(636, 0x53BE5435u);
	s.NoteUnknown(636, 0x53BE5435u);
	s.NoteUnknown(916, 0x93D40FB3u);
	Check(s.programs[0][2] == 2 && s.programs[1][0] == 916 && s.programs[2][2] == 0, "the same program counted once, another in the next slot");
	for (std::uint32_t i = 0; i < 10; ++i) {
		s.NoteUnknown(100 + i, i);
	}
	Check(s.programs[7][0] == 105 && s.programs[7][2] == 1, "eight kept; the ninth distinct and later are not");

	Section("The line");
	s.asked = 12, s.otherShader = 1, s.dxvk = true, s.madeUnstable = 3;
	char line[1000];
	di::FormatLearnSeen(s, line, sizeof(line));
	const std::string t = line;
	Check(t.find("asked at 12 device draws, 1 with another shader") != std::string::npos && t.find("DXVK's 1") != std::string::npos, "the counts");
	Check(t.find("none 1, SLS2003 1, SM3000 0, SM3002 0, SM3004 2, SM3006 0; 3 made") != std::string::npos, "the kinds");
	Check(t.find(" 636/53BE5435 x2 916/93D40FB3 x1 100/00000000 x1") != std::string::npos, "the programs");
	char tiny[16];
	di::FormatLearnSeen(s, tiny, sizeof(tiny));
	Check(std::string(tiny).size() == 15, "a short buffer: cut, not overrun");
	return Failures();
}
