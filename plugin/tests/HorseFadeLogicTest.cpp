// [Fix] HorseFade (plugin/src/HorseFadeLogic.h): what a destroyed reference does to the horse fade pointer in each
// mode - the faded horse itself, another reference, no pointer set - and the summary line.

#include "Check.h"
#include "HorseFadeLogic.h"

#include <string>

namespace hf = obng::plugin::horse_fade;
namespace cf = obng::plugin::crash_fix;

int main() {
	constexpr std::uint32_t kHorse = 0x12340000;
	constexpr std::uint32_t kOther = 0x22220000;

	Section("The faded horse destroyed: logged in mode 1, cleared in mode 2");
	Check(hf::Decide(cf::Mode::kLog, kHorse, kHorse) == hf::Action::kLog, "log only: the line, the pointer stays");
	Check(hf::Decide(cf::Mode::kFix, kHorse, kHorse) == hf::Action::kClear, "fixed: the pointer cleared");
	Check(hf::Decide(cf::Mode::kOff, kHorse, kHorse) == hf::Action::kNone, "off: nothing");

	Section("Another reference destroyed: the pointer is not touched");
	Check(hf::Decide(cf::Mode::kFix, kHorse, kOther) == hf::Action::kNone && hf::Decide(cf::Mode::kLog, kHorse, kOther) == hf::Action::kNone,
	      "neither mode");

	Section("No horse fading: nothing to do, even for a null reference");
	Check(hf::Decide(cf::Mode::kFix, 0, kOther) == hf::Action::kNone, "no pointer set");
	Check(hf::Decide(cf::Mode::kFix, 0, 0) == hf::Action::kNone, "a null reference never matches a cleared pointer");

	Section("The summary line");
	{
		hf::Counts c;
		c.references = 900;
		c.cases = 1;
		c.cleared = 1;
		char line[256];
		hf::FormatSummary(c, cf::Mode::kFix, line, sizeof(line));
		const std::string s(line);
		Check(s.find("horse fade (fixed)") != std::string::npos && s.find("900 references destroyed") != std::string::npos &&
		          s.find("1 was the fading horse") != std::string::npos && s.find("1 pointer cleared") != std::string::npos,
		      "mode and counts");
	}

	return Failures();
}
