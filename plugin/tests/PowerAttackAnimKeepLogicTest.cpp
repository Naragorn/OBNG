// [Route] PowerAttackAnimKeep (plugin/src/PowerAttackAnimKeepLogic.h): the mode from the INI, the group range the
// loading purge keeps, what ReleaseKF's delete flag becomes for each kind of entry, the set of names seen, the counts
// and the summary line.

#include "Check.h"
#include "PowerAttackAnimKeepLogic.h"

#include <cstdio>
#include <string>

namespace pa = obng::plugin::power_attack_anim_keep;

int main() {
	Section("The mode from the INI");
	Check(pa::ModeFromIni(0) == pa::Mode::kOff && pa::ModeFromIni(1) == pa::Mode::kObserve && pa::ModeFromIni(2) == pa::Mode::kKeep, "0, 1, 2");
	Check(pa::ModeFromIni(3) == pa::Mode::kOff && pa::ModeFromIni(-1) == pa::Mode::kOff, "anything else is off");

	Section("The groups the loading purge keeps at count 0: 0x16 .. 0x1A");
	Check(!pa::IsPowerAttackGroup(0x15) && pa::IsPowerAttackGroup(0x16) && pa::IsPowerAttackGroup(0x1A) && !pa::IsPowerAttackGroup(0x1B), "the edges");
	Check(!pa::IsPowerAttackGroup(0) && !pa::IsPowerAttackGroup(0xFF) && !pa::IsPowerAttackGroup(0x100 + 0x16), "far outside, and only the low byte is a type");

	Section("What kind of release a call is");
	Check(pa::Classify(false, true, 0x16) == pa::Verdict::kNoDelete, "no delete asked: the game only decrements");
	Check(pa::Classify(false, false, 0) == pa::Verdict::kNoDelete, "no delete asked, no group");
	Check(pa::Classify(true, false, 0x16) == pa::Verdict::kNoGroup, "a delete asked for an entry without a group: the purge keeps none of those either");
	Check(pa::Classify(true, true, 0x01) == pa::Verdict::kOtherGroup, "another group");
	Check(pa::Classify(true, true, 0x15) == pa::Verdict::kOtherGroup && pa::Classify(true, true, 0x1B) == pa::Verdict::kOtherGroup, "just outside");
	Check(pa::Classify(true, true, 0x16) == pa::Verdict::kPowerAttack && pa::Classify(true, true, 0x18) == pa::Verdict::kPowerAttack &&
	          pa::Classify(true, true, 0x1A) == pa::Verdict::kPowerAttack,
	      "a power attack");

	Section("What the call passes for \"delete if unreferenced\"");
	const pa::Verdict verdicts[] = {pa::Verdict::kNoDelete, pa::Verdict::kNoGroup, pa::Verdict::kOtherGroup, pa::Verdict::kPowerAttack};
	for (pa::Verdict v : verdicts) {
		Check(pa::DeleteArgument(pa::Mode::kOff, v, true) == 1 && pa::DeleteArgument(pa::Mode::kOff, v, false) == 0, "off: the game's own value");
		Check(pa::DeleteArgument(pa::Mode::kObserve, v, true) == 1 && pa::DeleteArgument(pa::Mode::kObserve, v, false) == 0, "observe: the game's own value");
	}
	Check(pa::DeleteArgument(pa::Mode::kKeep, pa::Verdict::kPowerAttack, true) == 0, "keep: a power attack is not deleted");
	Check(pa::DeleteArgument(pa::Mode::kKeep, pa::Verdict::kOtherGroup, true) == 1, "keep: another group is deleted as before");
	Check(pa::DeleteArgument(pa::Mode::kKeep, pa::Verdict::kNoGroup, true) == 1, "keep: an entry without a group is deleted as before");
	Check(pa::DeleteArgument(pa::Mode::kKeep, pa::Verdict::kNoDelete, false) == 0, "keep: no delete stays none");

	Section("Whether the game would have deleted: the count before its decrement is 1");
	Check(!pa::WouldDelete(0) && pa::WouldDelete(1) && !pa::WouldDelete(2) && !pa::WouldDelete(-1), "only 1 goes to 0");

	Section("The names seen");
	{
		pa::NameSet set;
		Check(set.Count() == 0 && !set.Has("Meshes\\Characters\\_1stperson\\a.kf"), "empty");
		Check(set.Add("Meshes\\Characters\\_1stperson\\a.kf") == pa::AddResult::kNew && set.Count() == 1, "a new name");
		Check(set.Add("meshes\\characters\\_1STPERSON\\A.KF") == pa::AddResult::kKnown && set.Count() == 1, "the same name in another case is known");
		Check(set.Has("MESHES\\CHARACTERS\\_1STPERSON\\A.KF"), "found in any case");
		Check(set.Add("Meshes\\Characters\\_1stperson\\b.kf") == pa::AddResult::kNew && set.Count() == 2, "another name");
		Check(!set.Has("Meshes\\Characters\\_1stperson\\c.kf"), "an unseen name is not in it");
		Check(set.Add("") == pa::AddResult::kNew && set.Has(""), "the empty name is a name");
		Check(set.Add(nullptr) == pa::AddResult::kIgnored && !set.Has(nullptr), "null is ignored");
	}
	{
		pa::NameSet set;
		int added = 0;
		for (int i = 0; i < static_cast<int>(pa::kNamesMax) + 5; ++i) {
			char name[64];
			std::snprintf(name, sizeof(name), "Meshes\\x\\%d.kf", i);
			const pa::AddResult r = set.Add(name);
			added += r == pa::AddResult::kNew ? 1 : 0;
			if (i >= static_cast<int>(pa::kNamesMax)) {
				Check(r == pa::AddResult::kFull, "a full set says so");
			}
		}
		Check(added == static_cast<int>(pa::kNamesMax) && set.Count() == pa::kNamesMax, "it holds kNamesMax names");
		Check(set.Has("Meshes\\x\\0.kf") && !set.Has("Meshes\\x\\99999.kf"), "what it holds is found, the rest is not");
	}

	Section("The counts");
	{
		pa::Counts c;
		pa::Note(c, pa::Verdict::kNoDelete, 1);
		pa::Note(c, pa::Verdict::kNoGroup, 1);
		pa::Note(c, pa::Verdict::kOtherGroup, 1);
		pa::Note(c, pa::Verdict::kPowerAttack, 1);
		pa::Note(c, pa::Verdict::kPowerAttack, 3);
		Check(c.releases == 5 && c.noDelete == 1 && c.noGroup == 1 && c.otherGroup == 1 && c.powerAttack == 2, "by verdict");
		Check(c.powerAtZero == 1, "one of the two was the last reference");
	}

	Section("The summary line");
	{
		pa::Counts c;
		pa::Note(c, pa::Verdict::kPowerAttack, 1);
		pa::Note(c, pa::Verdict::kPowerAttack, 1);
		pa::Note(c, pa::Verdict::kOtherGroup, 1);
		c.names = 1;
		c.again = 1;
		char line[400];
		const int n = pa::FormatSummary(c, pa::Mode::kObserve, line, sizeof(line));
		const std::string text(line);
		Check(n > 0 && static_cast<size_t>(n) == text.size(), "written whole");
		Check(text.find("power attack anim keep (observe)") != std::string::npos, "names the mode");
		Check(text.find("2 power-attack") != std::string::npos && text.find("2 of them the last reference") != std::string::npos, "the counts");
		Check(text.find("1 file name") != std::string::npos, "the distinct names");
		Check(text.find("loaded again") != std::string::npos, "observe: reloads");
		pa::FormatSummary(c, pa::Mode::kKeep, line, sizeof(line));
		Check(std::string(line).find("(keep)") != std::string::npos && std::string(line).find("kept") != std::string::npos, "keep: kept entries");
		Check(std::string(line).find("found again") != std::string::npos, "keep: reused");
		char small[16];
		const int cut = pa::FormatSummary(c, pa::Mode::kKeep, small, sizeof(small));
		Check(cut > 0 && std::string(small).size() == sizeof(small) - 1, "a short buffer is cut");
	}

	Section("The addresses");
	Check(pa::kReleaseKF == 0x00438540 && pa::kGroupTypeGetter == 0x0051AC70, "the entry and the group's type getter");
	return Failures();
}
