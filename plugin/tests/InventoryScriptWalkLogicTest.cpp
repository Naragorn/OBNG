// [Fix] InventoryScriptWalk (plugin/src/InventoryScriptWalkLogic.h): after an item script ran, whether the walk
// over the inventory would follow a pointer the script took out of the lists - each kept pointer lost alone and
// together, the counts that make the walk divert itself, a broken list - and what each mode does about it.

#include "Check.h"
#include "InventoryScriptWalkLogic.h"

#include <cstdint>
#include <map>
#include <string>

namespace iw = obng::plugin::inventory_script_walk;
namespace cf = obng::plugin::crash_fix;

namespace {

struct Memory {
	std::map<std::uint32_t, std::uint32_t> words;
	std::uint32_t operator()(std::uint32_t address) const {
		const auto found = words.find(address);
		return found != words.end() ? found->second : 0;
	}
	void Set(std::uint32_t address, std::uint32_t value) { words[address] = value; }
	void Node(std::uint32_t node, std::uint32_t item, std::uint32_t next) {
		Set(node + iw::kNodeItem, item);
		Set(node + iw::kNodeNext, next);
	}
};

constexpr std::uint32_t kChanges = 0x100;  // the InventoryChanges: +0 its list's head node
// Three stacks A, B, C in the nodes 0x1000 (the head), 0x1010, 0x1020. B (0x2B00) has two extra lists in the nodes
// 0x5000, 0x5010; its first one carries the script the walk just ran.
constexpr std::uint32_t kHead = 0x1000, kNodeB = 0x1010, kNodeC = 0x1020;
constexpr std::uint32_t kItemA = 0x2A00, kItemB = 0x2B00, kItemC = 0x2C00, kItemD = 0x2D00;
constexpr std::uint32_t kInner1 = 0x5000, kInner2 = 0x5010;

Memory Inventory() {
	Memory m;
	m.Set(kChanges + iw::kChangesList, kHead);
	m.Node(kHead, kItemA, kNodeB);
	m.Node(kNodeB, kItemB, kNodeC);
	m.Node(kNodeC, kItemC, 0);
	m.Set(kItemB + iw::kItemExtras, kInner1);
	m.Node(kInner1, 0x7001, kInner2);
	m.Node(kInner2, 0x7002, 0);
	return m;
}

// The walk at B's first extra list: three stacks, two extra lists.
iw::Kept AtB() {
	iw::Kept k;
	k.changes = kChanges;
	k.outerNode = kNodeB;
	k.item = kItemB;
	k.innerNode = kInner1;
	k.outerCount = 3;
	k.innerCount = 2;
	return k;
}

}  // namespace

int main() {
	Section("Nothing changed: the walk goes on as it does");
	{
		const Memory m = Inventory();
		Check(iw::Check(m, AtB()) == iw::Verdict::kNothingLost, "nothing lost");
	}

	Section("The number of stacks changed: the walk starts over by itself, nothing to do");
	{
		Memory m = Inventory();
		m.Node(kNodeC, kItemC, 0x1030);
		m.Node(0x1030, kItemD, 0);  // a fourth stack added
		Check(iw::Check(m, AtB()) == iw::Verdict::kCountChanged, "count changed");
		Memory n = Inventory();
		n.Node(kNodeB, kItemC, 0);  // B removed (its stack freed): two stacks, and the count says so
		Check(iw::Check(n, AtB()) == iw::Verdict::kCountChanged, "a removal the count shows is the walk's own case");
	}

	Section("The script removed its own stack and added another: the kept stack is gone");
	{
		Memory m = Inventory();
		m.Node(kNodeB, kItemD, kNodeC);  // B's node now holds the new stack D; B is freed
		Check(iw::Check(m, AtB()) == iw::Verdict::kItemLost, "the stack is lost (the walk would read it)");
	}

	Section("The head stack removed (its node keeps the second's stack, the second node freed) and one added");
	{
		// The list's removal of its head copies node 2 into the head and frees node 2: B moves into the head node,
		// B's old node 0x1010 is freed. A new stack D is added at the end: three stacks again.
		Memory m = Inventory();
		m.Node(kHead, kItemB, kNodeC);
		m.Node(kNodeC, kItemC, 0x1040);
		m.Node(0x1040, kItemD, 0);
		Check(iw::Check(m, AtB()) == iw::Verdict::kOuterLost, "the kept node is lost (the walk would follow it)");
	}

	Section("The stack's extra lists: one removed and one added keeps the count, the kept node is gone");
	{
		Memory m = Inventory();
		m.Set(kItemB + iw::kItemExtras, kInner2);  // the first extra list's node freed
		m.Node(kInner2, 0x7002, 0x5020);
		m.Node(0x5020, 0x7003, 0);
		Check(iw::Check(m, AtB()) == iw::Verdict::kInnerLost, "the inner node is lost (the walk would follow it)");
	}

	Section("The kept extra list node gone, but its count changed: the walk leaves the stack without reading it");
	{
		Memory m = Inventory();
		m.Set(kItemB + iw::kItemExtras, kInner2);  // only the second extra list stays
		Check(iw::Check(m, AtB()) == iw::Verdict::kNothingLost, "not read, so not lost");
		m.Node(kHead, kItemB, kNodeC);              // and the outer node gone as well (head removal, one added)
		m.Node(kNodeC, kItemC, 0x1040);
		m.Node(0x1040, kItemD, 0);
		Check(iw::Check(m, AtB()) == iw::Verdict::kOuterLost, "then the outer node is what the walk follows next");
	}

	Section("A stack without extra lists left");
	{
		Memory m = Inventory();
		m.Set(kItemB + iw::kItemExtras, 0);
		Check(iw::Check(m, AtB()) == iw::Verdict::kNothingLost, "a changed count: not read");
		iw::Kept k = AtB();
		k.innerCount = 0;
		Check(iw::Check(m, k) == iw::Verdict::kInnerLost, "the same count of none: the kept node is not in it");
	}

	Section("Empty nodes are not counted, as the game counts");
	{
		Memory m = Inventory();
		m.Node(kNodeC, kItemC, 0x1050);
		m.Node(0x1050, 0, 0);  // a node without a stack
		Check(iw::Check(m, AtB()) == iw::Verdict::kNothingLost, "three stacks still");
		Check(iw::Count(m, kHead) == 3 && iw::Count(m, 0) == 0, "the count");
	}

	Section("A list that loops: too long, no change made");
	{
		Memory m = Inventory();
		m.Node(kNodeC, kItemC, kHead);
		Check(iw::Check(m, AtB()) == iw::Verdict::kTooLong, "cut");
		Memory n = Inventory();
		n.Node(kInner2, 0x7002, kInner1);
		Check(iw::Check(n, AtB()) == iw::Verdict::kTooLong, "an inner loop is cut too");
	}

	Section("Which verdicts send the walk back to the head, and what each mode does");
	{
		Check(iw::Restarts(iw::Verdict::kItemLost) && iw::Restarts(iw::Verdict::kInnerLost) && iw::Restarts(iw::Verdict::kOuterLost),
		      "the three lost pointers");
		Check(!iw::Restarts(iw::Verdict::kNothingLost) && !iw::Restarts(iw::Verdict::kCountChanged) && !iw::Restarts(iw::Verdict::kTooLong),
		      "the rest do not");
		Check(iw::Decide(cf::Mode::kFix, iw::Verdict::kOuterLost) == iw::Action::kRestart, "fixed: the walk starts over");
		Check(iw::Decide(cf::Mode::kLog, iw::Verdict::kOuterLost) == iw::Action::kLog, "log only: the line");
		Check(iw::Decide(cf::Mode::kOff, iw::Verdict::kItemLost) == iw::Action::kNone, "off: nothing");
		Check(iw::Decide(cf::Mode::kFix, iw::Verdict::kNothingLost) == iw::Action::kNone &&
		          iw::Decide(cf::Mode::kFix, iw::Verdict::kCountChanged) == iw::Action::kNone,
		      "nothing lost: nothing");
		Check(iw::Decide(cf::Mode::kFix, iw::Verdict::kTooLong) == iw::Action::kLog, "a broken list: logged, not touched");
		Check(iw::kImpossibleCount > iw::kMostNodes, "the count the restart writes is one no list can have");
	}

	Section("The names and the summary line");
	{
		Check(std::string(iw::VerdictName(iw::Verdict::kOuterLost)) == "the kept stack node was freed" &&
		          std::string(iw::VerdictName(iw::Verdict::kItemLost)) == "the kept stack was freed" &&
		          std::string(iw::VerdictName(iw::Verdict::kInnerLost)) == "the kept extra list node was freed",
		      "the lost pointers' names");
		iw::Counts c;
		c.runs = 40;
		c.lost = 2;
		c.restarted = 2;
		char line[384];
		iw::FormatSummary(c, cf::Mode::kFix, line, sizeof(line));
		const std::string s(line);
		Check(s.find("inventory script walk (fixed)") != std::string::npos && s.find("40 item scripts run") != std::string::npos &&
		          s.find("2 left a kept pointer freed") != std::string::npos && s.find("2 walks started over") != std::string::npos,
		      "mode and counts");
	}

	return Failures();
}
