// Every flow of the cells' script pass (src/engine/world/CellScriptsLogic.h): the key, which reference is inert,
// the walk with and without the inert ones (the same RunScript calls in the same order, the same result, through
// a script that ends the walk, moves the player or changes the list), the inventory's "may run" walk, the path of
// one inventory call, and the temporary reference's kept writes.

#include <map>
#include <string>
#include <vector>

#include "Check.h"
#include "engine/world/CellScriptsLogic.h"

using namespace obng::engine::world::cell_scripts;
using namespace obng::test;

namespace {

struct Ref {
	bool plain = true;
	std::uint32_t flags = 0;
	Handle base = 0x100;  // 0x100 a static, 0x117 a container, 0x123 an NPC, 0x124 a creature (the low byte the type)
	std::uint8_t presence = 0;
	bool has3D = true;
};

struct Node {
	Handle item;
	Handle next;
};

// A cell: nodes 1.., references 0x1000.. ; RunScript's behaviour by reference.
struct World {
	std::map<Handle, Node> nodes;
	std::map<Handle, Ref> refs;
	Handle head = 0;
	Handle player = 7;
	std::map<Handle, int> onRun;  // 1: returns true; 2: moves the player; 3: unlinks the next node; 4: adds a node at the head; 5: unlinks its own node
	std::vector<std::string> log;
	int flushes = 0;
	int baseReadsOfDeleted = 0;
	int playerReads = 0;

	Handle Add(const Ref& r) {
		const Handle ref = 0x1000 + static_cast<Handle>(refs.size());
		refs[ref] = r;
		const Handle node = 1 + static_cast<Handle>(nodes.size());
		nodes[node] = Node{ref, 0};
		if (head == 0) {
			head = node;
		} else {
			Handle last = head;
			while (nodes[last].next != 0) {
				last = nodes[last].next;
			}
			nodes[last].next = node;
		}
		return ref;
	}
	Handle NodeOf(Handle ref) {
		for (auto& [id, n] : nodes) {
			if (n.item == ref) {
				return id;
			}
		}
		return 0;
	}

	// The port.
	void Lock(Handle cell) { log.push_back("lock " + std::to_string(cell)); }
	void Unlock(Handle cell) { log.push_back("unlock " + std::to_string(cell)); }
	Handle PlayerCell() {
		++playerReads;
		return player;
	}
	Handle Head(Handle) { return head; }
	Handle Item(Handle node) { return nodes[node].item; }
	Handle Next(Handle node) { return nodes[node].next; }
	bool PlainClass(Handle ref) { return refs[ref].plain; }
	std::uint32_t Flags(Handle ref) { return refs[ref].flags; }
	Handle Base(Handle ref) {
		baseReadsOfDeleted += (refs[ref].flags & kFlagDeleted) != 0 ? 1 : 0;
		return refs[ref].base;
	}
	std::uint8_t TypeOf(Handle base) { return static_cast<std::uint8_t>(base & 0xFF); }
	std::uint8_t ScriptPresence(Handle ref) { return refs[ref].presence; }
	bool Has3D(Handle ref) { return refs[ref].has3D; }
	void IsActor(Handle ref) { log.push_back("actor? " + std::to_string(ref)); }
	void InertSeen(Handle ref) { log.push_back("inert " + std::to_string(ref)); }
	void FlushTemp() { ++flushes; log.push_back("flush"); }
	bool RunScript(Handle ref) {
		log.push_back("run " + std::to_string(ref));
		// An inert reference's RunScript does nothing (the oracle test runs the game's own on them).
		const int what = onRun.count(ref) != 0 && !Inert(*this, ref) ? onRun[ref] : 0;
		if (what == 2) {
			player = 8;
		} else if (what == 3) {
			const Handle me = NodeOf(ref);
			const Handle next = nodes[me].next;
			if (next != 0) {
				nodes[me].next = nodes[next].next;
			}
		} else if (what == 4) {
			const Handle fresh = 0x2000;
			refs[fresh] = Ref{};
			nodes[900] = Node{fresh, head};
			head = 900;
		} else if (what == 5) {
			const Handle me = NodeOf(ref);
			for (auto& [id, n] : nodes) {
				if (n.next == me) {
					n.next = nodes[me].next;
				}
			}
		}
		return what == 1;
	}
};

std::vector<std::string> Runs(const World& w, bool withInert = true) {
	std::vector<std::string> runs;
	World reader = w;
	for (const std::string& line : w.log) {
		if (line.rfind("run ", 0) == 0 && (withInert || !Inert(reader, static_cast<Handle>(std::stoul(line.substr(4)))))) {
			runs.push_back(line);
		}
	}
	return runs;
}

// The same world walked the original's way and the route's: the RunScript calls - but for the inert references' -
// and the result must agree.
bool SameBothWays(const World& world, bool* result = nullptr, WalkCounts* skipped = nullptr) {
	World a = world;
	World b = world;
	WalkCounts ca;
	WalkCounts cb;
	const bool ra = WalkCell(a, 5, false, &ca);
	const bool rb = WalkCell(b, 5, true, &cb);
	if (result != nullptr) {
		*result = rb;
	}
	if (skipped != nullptr) {
		*skipped = cb;
	}
	return ra == rb && Runs(a, false) == Runs(b) && a.player == b.player && ca.references == cb.references && ca.inert == cb.inert;
}

struct Inventory {
	// entries[i] = the extra lists' presence bytes; 0xFF marks a null list, an empty vector no extra list at all.
	std::vector<std::vector<int>> entries;
	std::vector<bool> nullEntry;
	Handle FirstEntry(Handle) { return entries.empty() ? 0 : 0x10000; }
	Handle FirstExtra(Handle entry) { return entries[entry - 0x20000].empty() ? 0 : 0x30000 + ((entry - 0x20000) << 8); }
	Handle Item(Handle node) {
		if (node < 0x20000) {
			const std::uint32_t i = node - 0x10000;
			return nullEntry.size() > i && nullEntry[i] ? 0 : 0x20000 + i;
		}
		const std::uint32_t entry = (node - 0x30000) >> 8;
		const std::uint32_t i = (node - 0x30000) & 0xFF;
		return entries[entry][i] == 0xFF ? 0 : 0x40000 + (entry << 8) + i;
	}
	Handle Next(Handle node) {
		if (node < 0x20000) {
			const std::uint32_t i = node - 0x10000 + 1;
			return i < entries.size() ? 0x10000 + i : 0;
		}
		const std::uint32_t entry = (node - 0x30000) >> 8;
		const std::uint32_t i = ((node - 0x30000) & 0xFF) + 1;
		return i < entries[entry].size() ? 0x30000 + (entry << 8) + i : 0;
	}
	std::uint8_t ListScriptPresence(Handle list) {
		return static_cast<std::uint8_t>(entries[(list - 0x40000) >> 8][(list - 0x40000) & 0xFF]);
	}
};

struct TempPort {
	std::vector<std::string> calls;
	void SetParentCell(Handle cell) { calls.push_back("cell " + std::to_string(cell)); }
	void SetLocation(const std::uint32_t p[3]) { calls.push_back("at " + std::to_string(p[0]) + " " + std::to_string(p[1]) + " " + std::to_string(p[2])); }
	void ClearBase() { calls.push_back("base 0"); }
};

void TestInert() {
	Section("The key");
	Check(ModeOf(0) == Mode::Off && ModeOf(1) == Mode::Verify && ModeOf(2) == Mode::On && ModeOf(3) == Mode::Off && ModeOf(-1) == Mode::Off,
	      "1 verifies, 2 is on, anything else off");

	Section("Which reference is inert");
	Check(IsInventoryType(0x17) && IsInventoryType(0x23) && IsInventoryType(0x24) && !IsInventoryType(0x16) && !IsInventoryType(0x22) &&
	          !IsInventoryType(0x25) && !IsInventoryType(0),
	      "containers, NPCs and creatures carry an inventory, nothing else");
	World w;
	const Handle plain = w.Add(Ref{});
	const Handle scripted = w.Add(Ref{true, 0, 0x100, kScriptBit, true});
	const Handle otherBits = w.Add(Ref{true, 0, 0x100, static_cast<std::uint8_t>(~kScriptBit), true});
	const Handle container = w.Add(Ref{true, 0, 0x117, 0, true});
	const Handle npc = w.Add(Ref{false, 0, 0x123, 0, true});
	const Handle otherClass = w.Add(Ref{false, 0, 0x100, 0, true});
	const Handle deletedContainer = w.Add(Ref{true, kFlagDeleted, 0x117, kScriptBit, true});
	const Handle deletedOtherClass = w.Add(Ref{false, kFlagDeleted, 0x100, 0, true});
	const Handle noBase = w.Add(Ref{true, 0, 0, 0, false});
	Check(Inert(w, plain), "the plain class, no inventory type, no script: inert");
	Check(!Inert(w, scripted), "with the script bit: not");
	Check(Inert(w, otherBits), "other presence bits do not count");
	Check(!Inert(w, container) && !Inert(w, npc), "an inventory type: not");
	Check(!Inert(w, otherClass), "another class (its Get3D and IsActor not known): not");
	Check(Inert(w, deletedContainer) && w.baseReadsOfDeleted == 0, "deleted and plain: inert whatever else, its base not read");
	Check(!Inert(w, deletedOtherClass), "deleted but another class: not");
	Check(!Inert(w, noBase), "no base: left to the original");
}

void TestWalk() {
	Section("The walk: an empty cell");
	{
		World w;
		WalkCounts c;
		Check(!WalkCell(w, 5, true, &c) && c.references == 0 && c.run == 0, "nothing run, false");
		Check(w.log.size() == 3 && w.log[0] == "lock 5" && w.log[1] == "flush" && w.log[2] == "unlock 5", "the lock taken and left, the kept writes made before the leave");
	}

	Section("The walk: inert references left out, the others in the original's sequence");
	{
		World w;
		const Handle a = w.Add(Ref{});                                   // inert
		const Handle b = w.Add(Ref{true, 0, 0x117, 0, true});            // a container
		const Handle c = w.Add(Ref{true, 0, 0x100, kScriptBit, true});   // scripted
		const Handle d = w.Add(Ref{true, 0, 0x117, 0, false});           // a container without 3D: not run
		const Handle e = w.Add(Ref{true, kFlagDisabled, 0x117, 0, false});  // disabled: run
		const Handle f = w.Add(Ref{false, 0, 0x123, 0, true});           // an NPC
		w.nodes[w.NodeOf(a)].item = a;
		World original = w;
		WalkCounts co;
		WalkCounts cr;
		const bool ro = WalkCell(original, 5, false, &co);
		const bool rr = WalkCell(w, 5, true, &cr);
		Check(!ro && !rr, "both false");
		const std::vector<std::string> wantOriginal = {"run " + std::to_string(a), "run " + std::to_string(b), "run " + std::to_string(c),
		                                               "run " + std::to_string(e), "run " + std::to_string(f)};
		const std::vector<std::string> wantRoute = {"run " + std::to_string(b), "run " + std::to_string(c), "run " + std::to_string(e),
		                                            "run " + std::to_string(f)};
		Check(Runs(original) == wantOriginal, "the original's way runs every reference with 3D or disabled");
		Check(Runs(w) == wantRoute, "the route leaves out the inert one only");
		Check(co.references == 6 && co.inert == 1 && co.run == 5 && cr.references == 6 && cr.inert == 1 && cr.run == 4, "the counts");
		Check(original.playerReads == 6 && w.playerReads == 5, "the player's cell read once at the start and after each run that returned false - not after a reference left out");
		(void)d;
		bool flushedBeforeScripted = false;
		for (std::size_t i = 1; i < w.log.size(); ++i) {
			flushedBeforeScripted |= w.log[i] == "run " + std::to_string(c) && w.log[i - 1] == "flush";
		}
		Check(flushedBeforeScripted, "before a reference with its own script runs, the temporary reference's kept writes are made");
		Check(w.flushes == 2, "that and the walk's end: no flush before a reference without a script");
		bool inertNoted = false;
		for (const std::string& line : original.log) {
			inertNoted |= line == "inert " + std::to_string(a);
		}
		Check(inertNoted, "the original's way notes the inert reference it visits (the verify mode's check)");
	}

	Section("The walk: null items");
	{
		World w;
		w.Add(Ref{true, 0, 0x117, 0, true});
		w.Add(Ref{true, 0, 0x117, 0, true});
		w.nodes[1].item = 0;  // the head slot empty
		bool result = true;
		WalkCounts c;
		Check(SameBothWays(w, &result, &c) && !result && c.references == 1 && c.run == 1, "an empty head slot is passed over");
		World v;
		v.Add(Ref{true, 0, 0x117, 0, true});
		v.Add(Ref{true, 0, 0x117, 0, true});
		v.Add(Ref{true, 0, 0x117, 0, true});
		v.nodes[2].item = 0;
		Check(SameBothWays(v, &result, &c) && c.references == 2 && c.run == 2, "an empty later node too");
	}

}

void TestWalkEnds() {
	Section("The walk: a script that ends it");
	{
		World w;
		w.Add(Ref{});
		const Handle b = w.Add(Ref{true, 0, 0x117, 0, true});
		w.Add(Ref{});
		const Handle d = w.Add(Ref{true, 0, 0x117, 0, true});
		w.onRun[b] = 1;
		bool result = false;
		WalkCounts c;
		Check(SameBothWays(w, &result, &c) && result && c.run == 1, "RunScript true: the walk ends with 1, later references not run");
		w.onRun[b] = 2;
		Check(SameBothWays(w, &result, &c) && result && c.run == 1, "the player in another cell after a run: the walk ends with 1");
		w.onRun[b] = 0;
		w.onRun[d] = 2;
		Check(SameBothWays(w, &result, &c) && result && c.run == 2, "at the last reference too");
		World last = w;
		WalkCounts cl;
		WalkCell(last, 5, true, &cl);
		Check(last.log[last.log.size() - 2] == "flush" && last.log.back() == "unlock 5", "an ended walk still makes the kept writes and leaves the lock");
	}

	Section("The walk: a script that changes the list");
	{
		for (int what = 3; what <= 5; ++what) {
			World w;
			w.Add(Ref{});
			const Handle b = w.Add(Ref{true, 0, 0x117, 0, true});
			w.Add(Ref{true, 0, 0x100, kScriptBit, true});
			w.Add(Ref{});
			w.Add(Ref{true, 0, 0x117, 0, true});
			w.onRun[b] = what;
			bool result = true;
			Check(SameBothWays(w, &result) && !result,
			      what == 3 ? "the next node unlinked: the walk stands on it already, both ways the same"
			                : what == 4 ? "a node added at the head: behind the walk, both ways the same" : "its own node unlinked: both ways the same");
		}
	}

	Section("The walk: the next node taken out of the list ends the walk");
	{
		World w;
		w.Add(Ref{});
		const Handle b = w.Add(Ref{true, 0, 0x117, 0, true});
		const Handle c = w.Add(Ref{true, 0, 0x117, 0, true});
		w.Add(Ref{true, 0, 0x117, 0, true});
		w.onRun[b] = 3;
		w.refs[b].presence = kScriptBit;
		WalkCounts counts;
		const bool result = WalkCell(w, 5, false, &counts);
		bool ranUnlinked = false;
		for (const std::string& line : w.log) {
			ranUnlinked = ranUnlinked || line == "run " + std::to_string(c);
		}
		Check(!result && counts.cut == 1 && !ranUnlinked, "the unlinked reference is not visited, the walk counted as cut");
		Check(w.log.back() == "unlock 5", "the lock is left");
		World plain;
		plain.Add(Ref{});
		plain.Add(Ref{true, 0, 0x117, 0, true});
		WalkCounts none;
		WalkCell(plain, 5, false, &none);
		Check(none.cut == 0, "an unchanged list is walked to its end");
	}

	Section("The walk: every mix of four references, both ways the same");
	{
		const Ref kinds[] = {Ref{}, Ref{true, 0, 0x117, 0, true}, Ref{true, 0, 0x100, kScriptBit, true}, Ref{true, 0, 0x117, 0, false},
		                     Ref{true, kFlagDeleted, 0x117, 0, true}, Ref{false, 0, 0x100, 0, true}, Ref{true, kFlagDisabled, 0x100, 0, false}};
		const int n = static_cast<int>(sizeof(kinds) / sizeof(kinds[0]));
		int cases = 0;
		int same = 0;
		for (int code = 0; code < n * n * n * n; ++code) {
			for (int behaviour = 0; behaviour < 3; ++behaviour) {
				World w;
				int rest = code;
				for (int i = 0; i < 4; ++i) {
					const Handle ref = w.Add(kinds[rest % n]);
					rest /= n;
					if (i == 1 && behaviour != 0) {
						w.onRun[ref] = behaviour;
					}
				}
				++cases;
				same += SameBothWays(w) ? 1 : 0;
			}
		}
		Check(cases == 7203 && same == cases, "7 kinds in 4 places, with a second reference that ends the walk or moves the player");
	}
}

void TestInventory() {
	Section("The inventory: may a script run");
	Inventory none;
	Check(!MayRunItemScript(none, 1), "no entry node: no");
	Inventory plain{{{0, 0}, {}, {0}}, {}};
	Check(!MayRunItemScript(plain, 1), "entries with extra lists without the bit, and one without a list: no");
	Inventory third{{{0}, {0, 0, kScriptBit}}, {}};
	Check(MayRunItemScript(third, 1), "the bit in the second entry's third list: yes");
	Inventory otherBits{{{0xFB}}, {}};
	Check(!MayRunItemScript(otherBits, 1), "other presence bits: no");
	Inventory nullEntryFirst{{{kScriptBit}, {kScriptBit}}, {true, false}};
	Check(!MayRunItemScript(nullEntryFirst, 1), "a null entry ends the walk as the original's (what is behind it is not looked at)");
	Inventory nullEntryLater{{{kScriptBit}, {0}}, {false, true}};
	Check(MayRunItemScript(nullEntryLater, 1), "a bit before a null entry: yes");
	Inventory nullList{{{0xFF, kScriptBit}, {0}}, {}};
	Check(!MayRunItemScript(nullList, 1), "a null list ends that entry's walk; the next entry is still looked at");
	Inventory nullListThenBit{{{0xFF, 0}, {kScriptBit}}, {}};
	Check(MayRunItemScript(nullListThenBit, 1), "and its bit found");

	Section("The path of one inventory call");
	InventoryFacts inert{true, true, false, false, true, false, false};
	Check(PathOf(inert) == InventoryPath::Keep, "on, in a walk, a reference in a cell, the plain temporary reference, no script anywhere: kept");
	InventoryFacts f = inert;
	f.on = false;
	Check(PathOf(f) == InventoryPath::Original, "the part off: the original");
	f = inert;
	f.inWalk = false;
	Check(PathOf(f) == InventoryPath::Original, "outside a walk (RunScript's other callers): the original");
	f = inert;
	f.refNull = true;
	Check(PathOf(f) == InventoryPath::Original, "no reference: the original (it returns at once)");
	f = inert;
	f.cellNull = true;
	Check(PathOf(f) == InventoryPath::Original, "no cell: the original (it writes nothing)");
	f = inert;
	f.tempPlain = false;
	Check(PathOf(f) == InventoryPath::Original, "a temporary reference of another class: the original");
	f = inert;
	f.refHasScript = true;
	Check(PathOf(f) == InventoryPath::Original, "the reference's own script runs next: the original, so the temporary reference is as it expects");
	f = inert;
	f.mayRun = true;
	Check(PathOf(f) == InventoryPath::Original, "an item script may run: the original");

	Section("The temporary reference's kept writes");
	{
		TempPort port;
		TempWrites writes;
		Check(!Flush(port, writes) && port.calls.empty(), "nothing kept: nothing written");
		const std::uint32_t first[3] = {1, 2, 3};
		const std::uint32_t second[3] = {4, 5, 6};
		writes.Keep(70, first);
		Check(Flush(port, writes) && port.calls == std::vector<std::string>({"cell 70", "at 1 2 3", "cell 0", "base 0"}),
		      "one kept call: the original's four writes in its order");
		Check(!Flush(port, writes) && port.calls.size() == 4, "made once");
		writes.Keep(70, first);
		writes.Keep(71, second);
		port.calls.clear();
		Check(Flush(port, writes) && port.calls == std::vector<std::string>({"cell 71", "at 4 5 6", "cell 0", "base 0"}),
		      "several in a row: the last one's (what the original leaves behind)");
		Check(writes.keptCalls == 3 && !writes.kept, "the calls kept are counted");
	}
}

void TestSummary() {
	Section("The summary");
	Counts last;
	last.frames = 100;
	last.references = 5000;
	last.scriptRuns = 7;
	Counts now = last;
	now.frames += 10;
	now.walks += 250;
	now.references += 20000;
	now.inert += 15000;
	now.run += 4000;
	now.inventoryCalls += 3000;
	now.inventoryKept += 2900;
	now.flushes += 40;
	now.inertChecked += 15000;
	now.inventoryChecked += 2900;
	now.scriptRuns += 30;
	const Counts w = Window(now, last);
	Check(w.frames == 10 && w.walks == 250 && w.references == 20000 && w.inert == 15000 && w.run == 4000 && w.inventoryCalls == 3000 &&
	          w.inventoryKept == 2900 && w.flushes == 40 && w.inertChecked == 15000 && w.inertMismatches == 0 && w.inventoryChecked == 2900 &&
	          w.inventoryMismatches == 0 && w.scriptRuns == 30,
	      "a window is the totals' difference");
	char line[700];
	FormatSummary(w, Mode::On, true, line, sizeof(line));
	std::printf("    %s\n", line);
	const std::string on(line);
	Check(on.find("Route: cell scripts (on) - 10 frames, a frame 25.0 walks, 2000 references, 1500 of them inert and left out (75 %), 400 RunScript calls; "
	              "300 inventory calls, 290 of them not made, their writes of the temporary reference made 4.0 times") == 0,
	      "on: a frame's numbers");
	FormatSummary(w, Mode::On, false, line, sizeof(line));
	Check(std::string(line).find("(on, the inventory's part off)") != std::string::npos, "the inventory's part off is named");
	Counts bad = w;
	bad.inertMismatches = 2;
	bad.inventoryMismatches = 1;
	FormatSummary(bad, Mode::Verify, true, line, sizeof(line));
	std::printf("    %s\n", line);
	const std::string verify(line);
	Check(verify.find("Route: cell scripts (verify) - 10 frames") == 0 && verify.find("3.0 scripts run") != std::string::npos &&
	          verify.find("15000 inert visits checked, 2 MISMATCHES; 2900 of 3000 inventory calls predicted to run nothing, 1 MISMATCHES") !=
	              std::string::npos,
	      "verify: the checks and their mismatches");
	FormatSummary(Counts{}, Mode::On, true, line, sizeof(line));
	Check(std::string(line).find("0 frames, a frame 0.0 walks, 0 references, 0 of them inert and left out (0 %)") != std::string::npos,
	      "an empty window divides by nothing");
	char small[24];
	FormatSummary(w, Mode::On, true, small, sizeof(small));
	Check(std::string(small).size() < sizeof(small), "a small buffer is not overrun");
}

}  // namespace

int main() {
	TestInert();
	TestWalk();
	TestWalkEnds();
	TestInventory();
	TestSummary();
	return Failures();
}
