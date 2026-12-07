// [Route] CreatureAnimPreload (plugin/src/CreatureAnimPreloadLogic.h): the mode from the INI, the skeleton's leaf
// name, which kind of queue a creature's call is, what the call passes for "force the KF list", the counts and the
// summary line.

#include "Check.h"
#include "CreatureAnimPreloadLogic.h"

#include <cstring>
#include <string>

namespace cap = obng::plugin::creature_anim_preload;

namespace {

cap::Query Q(bool dead, bool creature, bool force, bool leafSkeleton, bool cached) {
	cap::Query q;
	q.dead = dead;
	q.creature = creature;
	q.force = force;
	q.leafIsSkeleton = leafSkeleton;
	q.cached = cached;
	return q;
}

}  // namespace

int main() {
	Section("The mode from the INI");
	Check(cap::ModeFromIni(0) == cap::Mode::kOff && cap::ModeFromIni(1) == cap::Mode::kObserve && cap::ModeFromIni(2) == cap::Mode::kForce, "0, 1, 2");
	Check(cap::ModeFromIni(3) == cap::Mode::kOff && cap::ModeFromIni(-1) == cap::Mode::kOff, "anything else is off");

	Section("The leaf name the game tests: _strnicmp(after the last backslash, \"Skeleton\", 8)");
	Check(cap::LeafIsSkeleton("Creatures\\Horse\\Skeleton.nif"), "Skeleton.nif");
	Check(cap::LeafIsSkeleton("creatures\\horse\\SKELETON.NIF"), "any case");
	Check(cap::LeafIsSkeleton("Creatures\\Horse\\SkeletonBeast.nif"), "a longer name that starts with it");
	Check(!cap::LeafIsSkeleton("Creatures\\Horse\\Horse.nif"), "another leaf");
	Check(!cap::LeafIsSkeleton("Creatures\\Skeleton\\Horse.nif"), "the folder is not the leaf");
	Check(!cap::LeafIsSkeleton("Skeleton.nif"), "no backslash: the game's test fails without one");
	Check(!cap::LeafIsSkeleton("Creatures\\Horse\\Skelet"), "a short leaf");
	Check(!cap::LeafIsSkeleton("") && !cap::LeafIsSkeleton(nullptr), "empty and null");
	Check(cap::LeafIsSkeleton("a\\b\\Skeleton"), "exactly eight characters");

	Section("Which kind of queue a call is");
	Check(cap::Classify(Q(false, false, false, true, true)) == cap::Kind::kNotCreature, "not a creature's call: the game's own");
	Check(cap::Classify(Q(true, true, false, true, true)) == cap::Kind::kDead, "a dead creature takes the Idle / Death branch");
	Check(cap::Classify(Q(true, true, true, true, false)) == cap::Kind::kDead, "dead wins over force");
	Check(cap::Classify(Q(false, true, true, true, true)) == cap::Kind::kForcedByCaller, "the caller already forces");
	Check(cap::Classify(Q(false, true, false, false, true)) == cap::Kind::kNoSkeletonLeaf, "a model that is not a skeleton: the game never queues it");
	Check(cap::Classify(Q(false, true, false, false, false)) == cap::Kind::kNoSkeletonLeaf, "not cached either: still not a skeleton");
	Check(cap::Classify(Q(false, true, false, true, false)) == cap::Kind::kFirstSight, "the skeleton is not cached: the game queues the files");
	Check(cap::Classify(Q(false, true, false, true, true)) == cap::Kind::kReturning, "the skeleton is cached: the game queues nothing");

	Section("What the call passes for \"force\"");
	const cap::Kind kinds[] = {cap::Kind::kNotCreature, cap::Kind::kDead, cap::Kind::kForcedByCaller, cap::Kind::kNoSkeletonLeaf, cap::Kind::kFirstSight, cap::Kind::kReturning};
	for (cap::Kind kind : kinds) {
		Check(cap::ForceArgument(cap::Mode::kOff, kind, false) == 0 && cap::ForceArgument(cap::Mode::kOff, kind, true) == 1, "off: the game's own value");
		Check(cap::ForceArgument(cap::Mode::kObserve, kind, false) == 0 && cap::ForceArgument(cap::Mode::kObserve, kind, true) == 1, "observe: the game's own value");
	}
	Check(cap::ForceArgument(cap::Mode::kForce, cap::Kind::kReturning, false) == 1, "force: a returning creature's files are queued");
	Check(cap::ForceArgument(cap::Mode::kForce, cap::Kind::kFirstSight, false) == 0, "force: a first sight needs nothing more");
	Check(cap::ForceArgument(cap::Mode::kForce, cap::Kind::kDead, false) == 0, "force: a dead creature's call stays");
	Check(cap::ForceArgument(cap::Mode::kForce, cap::Kind::kNoSkeletonLeaf, false) == 0, "force: a model that is no skeleton stays as the game queued it (not at all)");
	Check(cap::ForceArgument(cap::Mode::kForce, cap::Kind::kNotCreature, false) == 0, "force: another caller's call stays");
	Check(cap::ForceArgument(cap::Mode::kForce, cap::Kind::kForcedByCaller, true) == 1, "force: a forcing caller keeps forcing");

	Section("The counts");
	{
		cap::Counts c;
		for (cap::Kind kind : kinds) {
			cap::Note(c, kind, false);
		}
		cap::Note(c, cap::Kind::kReturning, true);
		cap::Note(c, cap::Kind::kReturning, true);
		Check(c.calls == 8, "eight calls");
		Check(c.notCreature == 1 && c.dead == 1 && c.forcedByCaller == 1 && c.noSkeletonLeaf == 1 && c.firstSight == 1 && c.returning == 3, "by kind");
		Check(c.forced == 2, "two of the returning calls had the force put in");
	}

	Section("The summary line");
	{
		cap::Counts c;
		for (int i = 0; i < 4; ++i) {
			cap::Note(c, cap::Kind::kReturning, i < 3);
		}
		cap::Note(c, cap::Kind::kFirstSight, false);
		char line[400];
		const int n = cap::FormatSummary(c, cap::Mode::kForce, line, sizeof(line));
		const std::string text(line);
		Check(n > 0 && static_cast<size_t>(n) == text.size(), "written whole");
		Check(text.find("creature anim preload (force)") != std::string::npos, "names the mode");
		Check(text.find("5 creature queues") != std::string::npos, "the queues");
		Check(text.find("1 first sight") != std::string::npos && text.find("4 returning") != std::string::npos, "first sights and returns");
		Check(text.find("3 forced") != std::string::npos, "forced");
		char small[16];
		const int cut = cap::FormatSummary(c, cap::Mode::kObserve, small, sizeof(small));
		Check(cut > 0 && std::strlen(small) == sizeof(small) - 1, "a short buffer is cut, not overrun");
		cap::FormatSummary(c, cap::Mode::kObserve, line, sizeof(line));
		Check(std::string(line).find("(observe)") != std::string::npos, "observe is named");
	}

	Section("The addresses");
	Check(cap::kCallSite == 0x0043DDC0 && cap::kQueueAnimations == 0x0043D000, "the call site and its target");
	{
		unsigned char bytes[5];
		cap::CallSiteBytes(bytes);
		const unsigned int distance = static_cast<unsigned int>(bytes[1]) | static_cast<unsigned int>(bytes[2]) << 8 | static_cast<unsigned int>(bytes[3]) << 16 |
		                              static_cast<unsigned int>(bytes[4]) << 24;
		Check(bytes[0] == 0xE8 && cap::kCallSite + 5 + distance == cap::kQueueAnimations, "the call at the site reaches 0x0043D000");
	}
	return Failures();
}
