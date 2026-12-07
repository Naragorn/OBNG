// [Fix] TrapListener (plugin/src/TrapListenerLogic.h): the mode from the INI, where a reference stands in a
// listener's lists (as a trap, as a target, both, nowhere, a broken list), what each mode does with it, the list of
// live listeners and the log gate shared by the crash fixes.

#include "Check.h"
#include "TrapListenerLogic.h"

#include <cstdint>
#include <map>
#include <string>

namespace tl = obng::plugin::trap_listener;
namespace cf = obng::plugin::crash_fix;

namespace {

// The game's memory as the fix reads it: unset addresses read 0.
struct Memory {
	std::map<std::uint32_t, std::uint32_t> words;
	std::uint32_t operator()(std::uint32_t address) const {
		const auto found = words.find(address);
		return found != words.end() ? found->second : 0;
	}
	void Set(std::uint32_t address, std::uint32_t value) { words[address] = value; }
};

constexpr std::uint32_t kListener = 0x1000;

// A trap node at `node` for `ref`, followed by `next`, with the first target node `targets`.
void Trap(Memory& m, std::uint32_t node, std::uint32_t ref, std::uint32_t next, std::uint32_t targets) {
	m.Set(node + tl::kNext, next);
	m.Set(node + tl::kRef, ref);
	m.Set(node + tl::kTargets, targets);
}

void Target(Memory& m, std::uint32_t node, std::uint32_t ref, std::uint32_t next) {
	m.Set(node + tl::kNext, next);
	m.Set(node + tl::kRef, ref);
}

// Two traps: 0x2000 (the log 0xA0) hits the actors 0xB0 and 0xC0; 0x2100 (the rock 0xA1) hits 0xB0.
Memory TwoTraps() {
	Memory m;
	m.Set(kListener + tl::kTraps, 0x2000);
	Trap(m, 0x2000, 0xA0, 0x2100, 0x3000);
	Target(m, 0x3000, 0xB0, 0x3100);
	Target(m, 0x3100, 0xC0, 0);
	Trap(m, 0x2100, 0xA1, 0, 0x3200);
	Target(m, 0x3200, 0xB0, 0);
	return m;
}

}  // namespace

int main() {
	Section("The mode from the INI");
	Check(cf::ModeFromIni(0) == cf::Mode::kOff && cf::ModeFromIni(1) == cf::Mode::kLog && cf::ModeFromIni(2) == cf::Mode::kFix, "0, 1, 2");
	Check(cf::ModeFromIni(3) == cf::Mode::kOff && cf::ModeFromIni(-1) == cf::Mode::kOff, "anything else is off");
	Check(std::string(cf::ModeName(cf::Mode::kOff)) == "off" && std::string(cf::ModeName(cf::Mode::kLog)) == "log only" &&
	          std::string(cf::ModeName(cf::Mode::kFix)) == "fixed",
	      "the names");

	Section("The log gate: the first eight cases, then each doubling");
	Check(!cf::Logs(0), "no case, no line");
	Check(cf::Logs(1) && cf::Logs(8), "the first eight");
	Check(!cf::Logs(9) && !cf::Logs(15) && cf::Logs(16) && !cf::Logs(17) && cf::Logs(32) && cf::Logs(1024) && !cf::Logs(1000), "then 16, 32, ...");

	Section("Find: a reference listed nowhere");
	{
		const Memory m = TwoTraps();
		const tl::Found f = tl::Find(m, kListener, 0xD0);
		Check(!f.Any() && f.asTrap == 0 && f.asTarget == 0 && f.firstTrap == 0 && !f.cut, "nothing found");
	}

	Section("Find: an actor listed as a target under two traps");
	{
		const Memory m = TwoTraps();
		const tl::Found f = tl::Find(m, kListener, 0xB0);
		Check(f.Any() && f.asTarget == 2 && f.asTrap == 0 && f.firstTrap == 0, "two target nodes, no trap node");
		Check(tl::Find(m, kListener, 0xC0).asTarget == 1, "the second actor under the first trap");
	}

	Section("Find: a trap's own reference");
	{
		const Memory m = TwoTraps();
		const tl::Found f = tl::Find(m, kListener, 0xA1);
		Check(f.Any() && f.asTrap == 1 && f.asTarget == 0 && f.firstTrap == 0x2100, "the second trap node, named");
	}

	Section("Find: a reference that is a trap and a target at once");
	{
		Memory m = TwoTraps();
		Target(m, 0x3200, 0xA0, 0);  // the rock hits the log's own reference
		const tl::Found f = tl::Find(m, kListener, 0xA0);
		Check(f.asTrap == 1 && f.asTarget == 1 && f.firstTrap == 0x2000, "both counted");
	}

	Section("Find: no listener, no reference, an empty listener");
	{
		const Memory m = TwoTraps();
		Check(!tl::Find(m, 0, 0xB0).Any(), "no listener");
		Check(!tl::Find(m, kListener, 0).Any(), "no reference: a null target is never looked for");
		Memory empty;
		Check(!tl::Find(empty, kListener, 0xB0).Any() && !tl::Find(empty, kListener, 0xB0).cut, "no traps");
	}

	Section("Find: a list that loops is cut, not walked for ever");
	{
		Memory m;
		m.Set(kListener + tl::kTraps, 0x2000);
		Trap(m, 0x2000, 0xA0, 0x2000, 0);  // the node is its own next
		const tl::Found f = tl::Find(m, kListener, 0xA0);
		Check(f.cut, "cut");
		Memory t;
		t.Set(kListener + tl::kTraps, 0x2000);
		Trap(t, 0x2000, 0xA0, 0, 0x3000);
		Target(t, 0x3000, 0xB0, 0x3000);  // a target loop
		Check(tl::Find(t, kListener, 0xB0).cut, "a target list that loops is cut too");
	}

	Section("Decide: what each mode does");
	{
		tl::Found none;
		tl::Found listed;
		listed.asTarget = 1;
		Check(tl::Decide(cf::Mode::kOff, listed) == tl::Action::kNone, "off: nothing");
		Check(tl::Decide(cf::Mode::kLog, none) == tl::Action::kNone && tl::Decide(cf::Mode::kFix, none) == tl::Action::kNone,
		      "nothing listed: nothing in any mode");
		Check(tl::Decide(cf::Mode::kLog, listed) == tl::Action::kLog, "log only: the line, the list stays");
		Check(tl::Decide(cf::Mode::kFix, listed) == tl::Action::kRemove, "fixed: taken out");
		tl::Found trap;
		trap.asTrap = 1;
		Check(tl::Decide(cf::Mode::kFix, trap) == tl::Action::kRemove, "a trap's own reference is taken out too");
	}

	Section("Listeners: made and ended");
	{
		tl::Listeners l;
		Check(l.Add(0x100) && l.Add(0x200) && l.Count() == 2, "two made");
		Check(l.Add(0x100) && l.Count() == 2, "the same one twice is kept once");
		Check(!l.Add(0), "a null listener is not kept");
		std::uint32_t out[4] = {};
		Check(l.Snapshot(out, 4) == 2 && ((out[0] == 0x100 && out[1] == 0x200) || (out[0] == 0x200 && out[1] == 0x100)), "the snapshot");
		Check(l.Remove(0x100) && l.Count() == 1, "one ended");
		Check(!l.Remove(0x100) && !l.Remove(0x999), "an unknown one ends without harm");
		Check(l.Snapshot(out, 4) == 1 && out[0] == 0x200, "the other stays");
		Check(l.Snapshot(out, 0) == 0, "a snapshot into no room copies none");
	}

	Section("Listeners: beyond the capacity a listener is counted, not kept");
	{
		tl::Listeners l;
		bool all = true;
		for (std::uint32_t i = 1; i <= tl::Listeners::kCapacity; ++i) {
			all = l.Add(i * 0x10) && all;
		}
		Check(all && l.Count() == tl::Listeners::kCapacity, "the capacity filled");
		Check(!l.Add(0xFFFF0) && l.Overflow() == 1 && l.Count() == tl::Listeners::kCapacity, "one more: refused and counted");
		Check(l.Remove(0x10) && l.Add(0xFFFF0), "after one ended there is room again");
	}

	Section("The summary line");
	{
		tl::Counts c;
		c.made = 3;
		c.ended = 1;
		c.references = 500;
		c.cases = 2;
		c.asTarget = 2;
		c.removed = 2;
		char line[512];
		tl::FormatSummary(c, cf::Mode::kFix, 2, line, sizeof(line));
		const std::string s(line);
		Check(s.find("trap listener (fixed)") != std::string::npos && s.find("2 live listeners (3 made, 1 ended)") != std::string::npos &&
		          s.find("500 references destroyed, 2 still listed") != std::string::npos && s.find("2 taken out") != std::string::npos,
		      "mode, listeners, cases and removals");
	}

	return Failures();
}
