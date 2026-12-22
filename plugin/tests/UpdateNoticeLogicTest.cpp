// What the update notice decides (plugin/src/UpdateNoticeLogic.h).

#include "Check.h"
#include "UpdateNoticeLogic.h"

using namespace obng::plugin::update_notice;

namespace {

void Versions() {
	Section("ParseVersion: x.y.z with or without a v, nothing else");
	Check(ParseVersion("v0.1.5") == Version{0, 1, 5} && ParseVersion("0.1.5") == Version{0, 1, 5} && ParseVersion("V10.20.30") == Version{10, 20, 30},
	      "tags as they are written");
	for (const char* bad : {"", "v", "0.1", "0.1.", "0..5", ".1.5", "0.1.5.1", "0.1.5-beta1", "v0.1.x", "vv0.1.5", "0.1.5 ", "0.1.1234567"}) {
		Check(!ParseVersion(bad), bad);
	}
	Check(Text(Version{0, 12, 3}) == "0.12.3", "written without the v");
}

void Tags() {
	Section("TagName: out of GitHub's answer");
	Check(TagName(R"({"url":"x","tag_name":"v0.1.6","name":"OBNG 0.1.6"})") == "v0.1.6", "as GitHub writes it");
	Check(TagName("{\"tag_name\" :\n \"v1.0.0\"}") == "v1.0.0", "with white space");
	Check(TagName(R"({"tag_name":"v0.1.6","body":"\"tag_name\":\"v9.9.9\""})") == "v0.1.6", "a release text that quotes the key");
	for (const char* bad : {"", "{}", R"({"message":"Not Found"})", R"({"tag_name")", R"({"tag_name":)", R"({"tag_name":null})", R"({"tag_name":"v0.1)",
	                        R"({"tag_name":"v0\u002e1"})", R"({"tag_name":""})"}) {
		Check(TagName(bad).empty(), bad);
	}
}

void Verdicts() {
	Section("Judge: newer, unless skipped");
	Check(Judge("v0.1.6", "0.1.5", "") == Verdict::Newer, "a later patch");
	Check(Judge("v0.1.10", "0.1.9", "") == Verdict::Newer && Judge("v0.2.0", "0.1.9", "") == Verdict::Newer, "compared as numbers, the first part first");
	Check(Judge("v0.1.5", "0.1.5", "") == Verdict::UpToDate, "the same");
	Check(Judge("v0.1.5", "0.2.0", "") == Verdict::UpToDate, "a build ahead of the release");
	Check(Judge("v0.1.6", "0.1.5", "0.1.6") == Verdict::Skipped, "the skipped one");
	Check(Judge("v0.1.7", "0.1.5", "0.1.6") == Verdict::Newer, "one after the skipped one");
	Check(Judge("v0.1.6", "0.1.5", "rubbish") == Verdict::Newer, "an unreadable skip file skips nothing");
	Check(Judge("nightly", "0.1.5", "") == Verdict::Unreadable && Judge("v0.1.6", "", "") == Verdict::Unreadable, "an unreadable tag or version");
}

void Box() {
	Section("The box");
	Check(BoxText(Version{0, 1, 6}, Version{0, 1, 5}) == "OBNG 0.1.6 is out. You have 0.1.5.\n\nYou can download it from Nexus Mods or GitHub.", "its text");

	const auto steps = [](Opening& o, UInt32 menu, UInt32 count) {
		UInt32 opened = 0;
		for (UInt32 i = 0; i < count; ++i) {
			opened += o.Step(menu) ? 1u : 0u;
		}
		return opened;
	};
	Opening a;
	Check(steps(a, 0, 1000) == 0 && steps(a, 0x3EF, 1000) == 0, "never in the game or a loading screen");
	Check(steps(a, kMenuIdMain, kSettleSteps - 1) == 0 && steps(a, 0x3F3, 1) == 0, "another window comes up first");
	Check(steps(a, kMenuIdMain, kSettleSteps - 1) == 0 && steps(a, kMenuIdMain, 1) == 1, "it opens once the menu has been on top for long enough");
	Check(steps(a, kMenuIdMain, 1000) == 0, "once a start");
}

void Default() {
	Section("OnByDefault: an INI without the key");
	Check(OnByDefault("C:\\Oblivion\\Data\\OBSE\\Plugins\\OBNG.ini") && OnByDefault(""), "a player's");
	Check(!OnByDefault("C:\\Oblivion\\Data\\OBSE\\Plugins\\OBNG-test.ini"), "a harness run's");
}

}  // namespace

int main() {
	Versions();
	Tags();
	Verdicts();
	Box();
	Default();
	return Failures();
}
