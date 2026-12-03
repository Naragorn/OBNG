// The cells' script pass against Oblivion.exe's own code (tests/ExeImage.h), in three parts:
//  1. TESObjectCELL::RunScripts 0x004CB8C0 run on fake cells, with RunScript 0x004D7190 replaced by a recorder and
//     the object lock's two functions by returns: the route's walk (WalkCell with the inert references left out)
//     makes the same RunScript calls in the same order - but for the inert references - and returns the same.
//  2. The real RunScript 0x004D7190 on inert fake references: it returns 0 and writes nothing (so leaving its call
//     out, and the recorder's "false" for it in part 1, is what the game does).
//  3. The real InventoryChanges::RunScripts 0x0048E740 on fake inventories without a scripted item: what it leaves
//     in the temporary reference after one call and after several is what Flush's four calls leave.

#include <sys/mman.h>

#include <cstring>
#include <random>
#include <vector>

#include "Check.h"
#include "ExeImage.h"
#include "engine/world/CellScriptsLogic.h"

namespace image = obng::tests::exe_image;
using namespace obng::engine::world::cell_scripts;
using namespace obng::test;

namespace {

constexpr std::uint32_t kWalk = 0x004CB8C0, kRunScript = 0x004D7190, kInventoryScripts = 0x0048E740;
constexpr std::uint32_t kLockEnter = 0x00496EA0, kLockLeave = 0x00496F50, kSetLocation = 0x004D8A30;
constexpr std::uint32_t kPlayer = 0x00B333C4, kTemp = 0x00B34428;
constexpr std::uint32_t kPlainGet3D = 0x00422DE0, kPlainIsActor = 0x0069D990, kPlainBase = 0x004D9B40, kPlainSetParentCell = 0x004D8AA0;

using WalkFn = unsigned char(__thiscall*)(void* cell, std::uint32_t a1, std::uint32_t a2);
using RunScriptFn = unsigned char(__thiscall*)(void* ref);
using InventoryFn = unsigned char(__thiscall*)(void* changes, void* ref);
using Get3DFn = std::uint32_t(__thiscall*)(void* ref);
using IsActorFn = unsigned char(__thiscall*)(void* ref);
using SetParentCellFn = void(__thiscall*)(void* ref, std::uint32_t cell);
using SetLocationFn = void(__thiscall*)(void* ref, std::uint32_t x, std::uint32_t y, std::uint32_t z);

struct Ref {
	std::uint32_t vtable;        // +0x00
	std::uint32_t pad04;
	std::uint32_t flags;         // +0x08
	std::uint32_t pad0C[4];
	std::uint32_t base;          // +0x1C
	std::uint32_t pad20[3];
	std::uint32_t position[3];   // +0x2C
	std::uint32_t pad38;
	std::uint32_t node3D;        // +0x3C
	std::uint32_t cell;          // +0x40
	std::uint32_t extraVtable;   // +0x44: the extra list
	std::uint32_t extraHead;     // +0x48
	std::uint8_t presence[12];   // +0x4C
	std::uint32_t pad58[2];
};
static_assert(offsetof(Ref, base) == 0x1C && offsetof(Ref, position) == 0x2C && offsetof(Ref, node3D) == 0x3C && offsetof(Ref, cell) == 0x40 &&
                  offsetof(Ref, presence) == 0x4C,
              "the reference's fields as read");

struct Node {
	std::uint32_t item;
	std::uint32_t next;
};
struct Cell {
	std::uint8_t pad[0x48];
	Node head;  // +0x48
};
struct Base {
	std::uint32_t vtable;
	std::uint8_t type;  // +0x04
	std::uint8_t pad[3];
};
struct ExtraList {  // an item's: the presence bytes at +0x08
	std::uint32_t vtable;
	std::uint32_t head;
	std::uint8_t presence[12];
};

std::uint32_t g_plainVtable[0x80];
std::uint32_t g_otherVtable[0x80];
std::vector<std::uint32_t> g_runs;     // the recorder's
std::vector<std::uint32_t> g_changes;  // the change notes made on the temporary reference
std::uint32_t g_trueAt = 0, g_moveAt = 0;
int g_virtualCalls = 0;
Ref g_player{};

std::uint32_t H(const void* p) { return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(p)); }
template <class Fn>
Fn Code(std::uint32_t a) { return reinterpret_cast<Fn>(static_cast<std::uintptr_t>(a)); }
template <class Fn>
std::uint32_t F(Fn fn) { return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(fn)); }

unsigned char __fastcall RecordRun(void* ref) {
	g_runs.push_back(H(ref));
	if (H(ref) == g_moveAt) {
		g_player.cell = 0x777;
	}
	return H(ref) == g_trueAt ? 1 : 0;
}
std::uint32_t __fastcall OtherGet3D(void* ref) {
	++g_virtualCalls;
	return static_cast<Ref*>(ref)->node3D;
}
unsigned char __fastcall OtherIsActor(void*) {
	++g_virtualCalls;
	return 1;
}
void __fastcall NoteChange(void*, void*, std::uint32_t flag) { g_changes.push_back(flag); }
void __fastcall Trap(void*) { std::printf("  an unexpected virtual call\n"); std::abort(); }

void WriteCode(std::uint32_t at, const unsigned char* bytes, std::size_t count) {
	std::memcpy(reinterpret_cast<void*>(at), bytes, count);
}
void JumpTo(std::uint32_t at, std::uint32_t target) {
	unsigned char jump[5] = {0xE9, 0, 0, 0, 0};
	const std::uint32_t rel = target - (at + 5);
	std::memcpy(jump + 1, &rel, 4);
	WriteCode(at, jump, sizeof(jump));
}
bool TextWritable(bool on) {
	return mprotect(reinterpret_cast<void*>(image::kTextStart), image::kTextSize, on ? PROT_READ | PROT_WRITE : PROT_READ | PROT_EXEC) == 0;
}

// The route's port over the same fakes.
struct FakePort {
	int flushes = 0, locks = 0;
	void Lock(Handle) { ++locks; }
	void Unlock(Handle) { --locks; }
	Handle PlayerCell() { return g_player.cell; }
	Handle Head(Handle cell) { return cell + 0x48; }
	Handle Item(Handle node) { return reinterpret_cast<Node*>(node)->item; }
	Handle Next(Handle node) { return reinterpret_cast<Node*>(node)->next; }
	bool PlainClass(Handle ref) { return reinterpret_cast<Ref*>(ref)->vtable == H(g_plainVtable); }
	std::uint32_t Flags(Handle ref) { return reinterpret_cast<Ref*>(ref)->flags; }
	Handle Base(Handle ref) { return reinterpret_cast<Ref*>(ref)->base; }
	std::uint8_t TypeOf(Handle base) { return reinterpret_cast<::Base*>(base)->type; }
	std::uint8_t ScriptPresence(Handle ref) { return reinterpret_cast<Ref*>(ref)->presence[2]; }
	bool Has3D(Handle ref) { return Code<Get3DFn>(reinterpret_cast<std::uint32_t*>(reinterpret_cast<Ref*>(ref)->vtable)[0x154 / 4])(reinterpret_cast<void*>(ref)) != 0; }
	void IsActor(Handle ref) { Code<IsActorFn>(reinterpret_cast<std::uint32_t*>(reinterpret_cast<Ref*>(ref)->vtable)[0x190 / 4])(reinterpret_cast<void*>(ref)); }
	void InertSeen(Handle) {}
	void FlushTemp() { ++flushes; }
	bool RunScript(Handle ref) { return RecordRun(reinterpret_cast<void*>(ref)) != 0; }
};

std::mt19937 g_random(20261203);
std::uint32_t Pick(std::uint32_t n) { return g_random() % n; }

struct Scene {
	Cell cell{};
	std::vector<Node> nodes;
	std::vector<Ref> refs;
	std::vector<Base> bases;
};

// A random cell: 0..12 list nodes (the head inline), some without an item, references of every kind.
void Build(Scene& s) {
	const std::uint32_t count = Pick(13);
	s.nodes.assign(count, Node{});
	s.refs.assign(count + 1, Ref{});
	s.bases = {Base{0, 0x18, {}}, Base{0, 0x17, {}}, Base{0, 0x23, {}}, Base{0, 0x24, {}}, Base{0, 0x20, {}}};
	std::memset(&s.cell, 0, sizeof(s.cell));
	for (std::uint32_t i = 0; i <= count; ++i) {
		Ref& r = s.refs[i];
		const bool plain = Pick(4) != 0;
		r.vtable = plain ? H(g_plainVtable) : H(g_otherVtable);
		r.flags = (Pick(8) == 0 ? kFlagDeleted : 0) | (Pick(5) == 0 ? kFlagDisabled : 0) | (g_random() & 0xFFFFF7DFu & 0x0000F0F0u);
		r.base = H(&s.bases[plain ? Pick(5) : 2 + Pick(2)]);
		r.node3D = Pick(4) != 0 ? 0x1234 : 0;
		r.presence[2] = static_cast<std::uint8_t>((Pick(4) == 0 ? kScriptBit : 0) | (g_random() & 0xFB));
		Node& n = i == 0 ? s.cell.head : s.nodes[i - 1];
		n.item = Pick(9) == 0 ? 0 : H(&r);
		n.next = i < count ? H(&s.nodes[i]) : 0;
	}
}

bool TestWalk() {
	Section("The walk against TESObjectCELL::RunScripts 0x004CB8C0");
	int cases = 0, same = 0, leftOut = 0, ended = 0, virtualSame = 0;
	for (int round = 0; round < 20000; ++round) {
		Scene s;
		Build(s);
		FakePort port;
		std::vector<std::uint32_t> ran;  // the references both ways run, to pick an end among them
		for (const Ref& r : s.refs) {
			if (!Inert(port, H(&r))) {
				ran.push_back(H(&r));
			}
		}
		const int behaviour = static_cast<int>(Pick(3));
		g_trueAt = behaviour == 1 && !ran.empty() ? ran[Pick(static_cast<std::uint32_t>(ran.size()))] : 0;
		g_moveAt = behaviour == 2 && !ran.empty() ? ran[Pick(static_cast<std::uint32_t>(ran.size()))] : 0;
		g_player.cell = 0x555;
		g_runs.clear();
		g_virtualCalls = 0;
		const bool original = (Code<WalkFn>(kWalk)(&s.cell, 0, 0) & 1) != 0;
		std::vector<std::uint32_t> want;
		for (std::uint32_t ref : g_runs) {
			if (!Inert(port, ref)) {
				want.push_back(ref);
			}
		}
		leftOut += static_cast<int>(g_runs.size() - want.size());
		const int originalVirtual = g_virtualCalls;
		g_player.cell = 0x555;
		g_runs.clear();
		g_virtualCalls = 0;
		WalkCounts counts;
		const bool route = WalkCell(port, H(&s.cell), true, &counts);
		++cases;
		same += original == route && g_runs == want && port.locks == 0 ? 1 : 0;
		virtualSame += g_virtualCalls == originalVirtual ? 1 : 0;
		ended += original ? 1 : 0;
	}
	std::printf("  %d cells, %d walks ended by a script, %d RunScript calls of inert references left out\n", cases, ended, leftOut);
	Check(same == cases, "the same RunScript calls in the same order but for the inert references, the same result, the lock left");
	Check(virtualSame == cases, "the other classes' Get3D and IsActor called as often as the original calls them");
	Check(ended > 2000 && leftOut > 10000, "the cases cover ended walks and inert references");
	return same == cases;
}

void TestInertRunScript() {
	Section("The real RunScript 0x004D7190 on inert references");
	int cases = 0, quiet = 0;
	FakePort port;
	for (int round = 0; round < 20000; ++round) {
		Base base{0, static_cast<std::uint8_t>(g_random()), {}};
		Ref r{};
		r.vtable = H(g_plainVtable);
		r.flags = g_random();
		r.base = H(&base);
		r.node3D = g_random();
		for (std::uint8_t& b : r.presence) {
			b = static_cast<std::uint8_t>(g_random());
		}
		r.presence[2] &= static_cast<std::uint8_t>(~kScriptBit);
		if (!Inert(port, H(&r))) {
			continue;  // an inventory type, not deleted
		}
		const Ref before = r;
		g_changes.clear();
		const unsigned char result = Code<RunScriptFn>(kRunScript)(&r);
		++cases;
		quiet += (result & 1) == 0 && std::memcmp(&before, &r, sizeof(r)) == 0 && g_changes.empty() ? 1 : 0;
	}
	std::printf("  %d inert references\n", cases);
	Check(cases > 15000 && quiet == cases, "it returns 0, writes nothing to the reference and notes no change");
}

struct TempPort {
	Ref* temp;
	void SetParentCell(Handle cell) { Code<SetParentCellFn>(g_plainVtable[0x194 / 4])(temp, cell); }
	void SetLocation(const std::uint32_t p[3]) { Code<SetLocationFn>(kSetLocation)(temp, p[0], p[1], p[2]); }
	void ClearBase() { temp->base = 0; }
};

void TestInertInventory() {
	Section("The real InventoryChanges::RunScripts 0x0048E740 without a scripted item, against the kept writes");
	int cases = 0, same = 0, notes = 0;
	for (int round = 0; round < 5000; ++round) {
		Ref original{};
		original.vtable = H(g_plainVtable);
		original.base = g_random();  // whatever an earlier item script left
		original.position[0] = g_random();
		Ref replay = original;
		TempWrites writes;
		g_changes.clear();
		const std::uint32_t calls = 1 + Pick(4);
		bool allFalse = true;
		for (std::uint32_t c = 0; c < calls; ++c) {
			// An inventory: 0..3 entries, each with 0..3 extra lists without the script bit.
			std::vector<ExtraList> lists(9);
			std::vector<Node> extraNodes(9);
			std::uint32_t entries[3][3] = {};  // +0 the first extra node, +8 the item
			Node entryNodes[3] = {};
			const std::uint32_t entryCount = Pick(4);
			for (std::uint32_t e = 0; e < entryCount; ++e) {
				const std::uint32_t extras = Pick(4);
				for (std::uint32_t x = 0; x < extras; ++x) {
					for (std::uint8_t& b : lists[e * 3 + x].presence) {
						b = static_cast<std::uint8_t>(g_random());
					}
					lists[e * 3 + x].presence[2] &= static_cast<std::uint8_t>(~kScriptBit);
					extraNodes[e * 3 + x] = Node{H(&lists[e * 3 + x]), x + 1 < extras ? H(&extraNodes[e * 3 + x + 1]) : 0};
				}
				entries[e][0] = extras != 0 ? H(&extraNodes[e * 3]) : 0;
				entryNodes[e] = Node{H(entries[e]), e + 1 < entryCount ? H(&entryNodes[e + 1]) : 0};
			}
			std::uint32_t changes[4] = {entryCount != 0 ? H(&entryNodes[0]) : 0, 0, 0, 0};
			Ref owner{};
			owner.cell = 0x600 + Pick(3);
			owner.position[0] = g_random();
			owner.position[1] = g_random();
			owner.position[2] = g_random();
			*reinterpret_cast<std::uint32_t*>(kTemp) = H(&original);
			allFalse &= (Code<InventoryFn>(kInventoryScripts)(changes, &owner) & 1) == 0;
			writes.Keep(owner.cell, owner.position);
		}
		const std::vector<std::uint32_t> originalNotes = g_changes;
		g_changes.clear();
		TempPort port{&replay};
		Flush(port, writes);
		bool onlyFour = !originalNotes.empty() && !g_changes.empty();
		for (std::uint32_t flag : originalNotes) {
			onlyFour &= flag == 4;
		}
		for (std::uint32_t flag : g_changes) {
			onlyFour &= flag == 4;
		}
		++cases;
		same += allFalse && std::memcmp(&original, &replay, sizeof(Ref)) == 0 ? 1 : 0;
		notes += onlyFour && originalNotes.size() == 2 * calls && g_changes.size() == 2 ? 1 : 0;
	}
	Check(same == cases, "after one call or several the temporary reference is byte for byte what the kept writes leave; every call returns 0");
	Check(notes == cases, "the original notes the change 4 twice a call, the kept writes twice in all - the same flag (the note only ORs it in)");
}

}  // namespace

int main() {
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	std::string where;
	if (!image::Map(&where)) {
		std::printf("SKIPPED: Oblivion.exe not available at %s (set OBNG_ORACLE_EXE)\n", where.c_str());
		return 77;
	}
	const unsigned char walkBytes[] = {0x83, 0xEC, 0x08, 0x55, 0x8B, 0xE9, 0x57, 0x55, 0xB9, 0x80, 0x5C, 0xB3, 0x00};
	const unsigned char runBytes[] = {0x53, 0x56, 0x8B, 0xF1, 0x8B, 0x46, 0x08, 0xC1, 0xE8, 0x05};
	const unsigned char inventoryBytes[] = {0x83, 0xEC, 0x1C, 0x53, 0x55, 0x56, 0x8B, 0x74, 0x24, 0x2C};
	const unsigned char get3DBytes[] = {0x8B, 0x41, 0x3C, 0xC3};
	const unsigned char isActorBytes[] = {0x32, 0xC0, 0xC3};
	const unsigned char baseBytes[] = {0x8B, 0x41, 0x1C, 0xC3};
	if (!image::BytesAre(kWalk, walkBytes, sizeof(walkBytes)) || !image::BytesAre(kRunScript, runBytes, sizeof(runBytes)) ||
	    !image::BytesAre(kInventoryScripts, inventoryBytes, sizeof(inventoryBytes)) || !image::BytesAre(kPlainGet3D, get3DBytes, sizeof(get3DBytes)) ||
	    !image::BytesAre(kPlainIsActor, isActorBytes, sizeof(isActorBytes)) || !image::BytesAre(kPlainBase, baseBytes, sizeof(baseBytes))) {
		std::printf("SKIPPED: %s is not the reference build at the functions under test\n", where.c_str());
		return 77;
	}
	Section("The read facts");
	const std::uint32_t* plain = reinterpret_cast<const std::uint32_t*>(0x00A46C44);
	Check(plain[0x154 / 4] == kPlainGet3D && plain[0x190 / 4] == kPlainIsActor && plain[0x170 / 4] == kPlainBase && plain[0x194 / 4] == kPlainSetParentCell,
	      "the plain class's vtable 0x00A46C44 holds the load, the constant, the base's load and SetParentCell 0x004D8AA0");

	for (std::uint32_t i = 0; i < 0x80; ++i) {
		g_plainVtable[i] = F(&Trap);
		g_otherVtable[i] = F(&Trap);
	}
	g_plainVtable[0x40 / 4] = F(&NoteChange);
	g_plainVtable[0x154 / 4] = kPlainGet3D;
	g_plainVtable[0x170 / 4] = kPlainBase;
	g_plainVtable[0x190 / 4] = kPlainIsActor;
	g_plainVtable[0x194 / 4] = kPlainSetParentCell;
	g_otherVtable[0x154 / 4] = F(&OtherGet3D);
	g_otherVtable[0x190 / 4] = F(&OtherIsActor);
	*reinterpret_cast<std::uint32_t*>(kPlayer) = H(&g_player);

	// Parts 2 and 3 run the real code; part 1 last, with RunScript and the lock replaced.
	TestInertRunScript();
	TestInertInventory();
	const unsigned char ret4[] = {0xC2, 0x04, 0x00};
	if (!TextWritable(true)) {
		std::printf("  the image's code could not be made writable\n");
		return 1;
	}
	WriteCode(kLockEnter, ret4, sizeof(ret4));
	WriteCode(kLockLeave, ret4, sizeof(ret4));
	JumpTo(kRunScript, F(&RecordRun));
	if (!TextWritable(false)) {
		return 1;
	}
	TestWalk();
	return Failures();
}
