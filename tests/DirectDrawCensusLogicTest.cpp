// The census of the direct draws (plugin/src/DirectDrawCensusLogic.h): groups, runs, registers apart, the line.

#include "../plugin/src/DirectDrawCensusLogic.h"
#include "Check.h"

#include <memory>
#include <string>

using namespace obng::plugin::direct_draw_census;

namespace {
std::unique_ptr<Draw> Make(std::uint32_t data, std::uint32_t program = 1, std::uint32_t texture = 1, std::uint32_t alpha = 84) {
	auto d = std::make_unique<Draw>();
	d->shaderClass = 0xA9, d->data = data, d->vertexProgram = program, d->pixelProgram = 7, d->textures[0] = texture, d->alphaReference = alpha;
	return d;
}
}  // namespace

int main() {
	Section("Which passes");
	Census c;
	Check(c.Due(0) && c.Due(kEvery) && !c.Due(1) && !c.Due(kEvery - 1), "one in ninety");

	Section("The groups");
	c.Begin();
	c.Note(*Make(1));
	auto moved = Make(1);
	moved->vertex[3][0] = 5.0f;
	c.Note(*moved);                // the first's group, one register apart
	c.Note(*Make(2));              // other data
	c.Note(*Make(1, 1, 1, 90));    // the first's group but for the alpha reference; a run of its own
	c.Note(*Make(1, 1, 2));        // other texture
	c.Note(*Make(1, 2));           // other program
	auto strips = Make(1);
	strips->strips = true;
	strips->shaderClass = 0xB0;
	c.Note(*strips);               // another class
	c.End();
	Check(c.Classes() == 2 && c.Sum(1).draws == 1 && c.Sum(1).strips, "the class apart");
	const ClassSum& s = c.Sum(0);
	Check(s.draws == 6 && s.byData == 2 && s.byPrograms == 3 && s.byTextures == 4 && s.byAlpha == 5, "six draws in 2, 3, 4 and 5 groups");
	Check(s.runs == 5 && s.largest == 3, "five runs in draw order, the largest group three");
	Check(s.vertexDiffers[3] == 1 && s.vertexDiffers[0] == 0 && s.pixelDiffers[0] == 0, "one register apart, once");

	Section("The line");
	char line[2048];
	c.Format(0, line, sizeof(line));
	const std::string text = line;
	Check(text.find("class 000000A9 shapes, 1 passes; a pass 6 draws; groups by data 2, and programs 3, and textures 4 (runs in draw order 5, largest 3), and "
	                "alpha reference 5;") != std::string::npos,
	      "the numbers");
	Check(text.find("vertex: c3 50; pixel:") != std::string::npos, "one of the two members apart from their first");
	char tight[40];
	c.Format(0, tight, sizeof(tight));
	Check(std::strlen(tight) < sizeof(tight), "a line too long is cut, not written past");

	Section("The next window starts empty");
	c.NextWindow();
	c.Begin();
	c.End();
	Check(c.Classes() == 0, "nothing noted");
	return Failures();
}
