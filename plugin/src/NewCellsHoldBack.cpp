#include "NewCellsHoldBack.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

#include "StepHooks.h"
#include "engine/world/NewCellsHoldBackLogic.h"

namespace obng::plugin {

namespace {

namespace hb = obng::engine::world::new_cells_hold_back;

// NiNode's vtable 0x00A7E38C (SceneUpdate.h; read again 2027-01-01 in .rdata): 39 slots, +0x98 the last, behind them a
// string; the object locator for dynamic_cast in the word before it. OnVisible at +0x7C is 0x0070AB40, __thiscall(node,
// culler), RET 4. NiRefObject: the count at +4, the deleting destructor in slot 0.
constexpr UInt32 kNiNodeVtable = 0x00A7E38C;
constexpr UInt32 kSlots = 39, kOnVisibleSlot = 0x7C / 4;
constexpr UInt32 kNiNodeOnVisible = 0x0070AB40;

LogFn g_log = nullptr;
UInt32 g_cellsAFrame = 0;  // 0: off
UInt32 g_table[1 + kSlots];  // the locator, then the slots
hb::Held g_held;             // the main thread's alone, as the counts
hb::Counts g_counts;

UInt32* Words(UInt32 address) {
	return reinterpret_cast<UInt32*>(static_cast<std::uintptr_t>(address));
}

UInt32 HeldTable() {
	return static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&g_table[1]));
}

void __fastcall NotVisible(void* /*node*/, void*, void* /*culler*/) {}

void Draw(UInt32 root) {
	UInt32* words = Words(root);
	if (words[0] == HeldTable()) {
		words[0] = kNiNodeVtable;
	}
	if (InterlockedDecrement(reinterpret_cast<volatile LONG*>(words + 1)) == 0) {
		using DeleteFn = void(__thiscall*)(void* object, UInt32 flags);
		reinterpret_cast<DeleteFn>(static_cast<std::uintptr_t>(Words(words[0])[0]))(words, 1);
	}
}

void DrawAll() {
	while (const UInt32 root = g_held.Next()) {
		Draw(root);
	}
}

void Step() {
	for (UInt32 i = 0; i < g_cellsAFrame; ++i) {
		const UInt32 root = g_held.Next();
		if (root == 0) {
			return;
		}
		Draw(root);
	}
}

}  // namespace

void NewCellsLoadBegins(bool goesOn) {
	if (g_cellsAFrame != 0 && !goesOn) {
		DrawAll();  // a second move before the first one's cells are through: theirs are drawn now
		g_held.Begin();
	}
}

void NewCellAttached(void* root) {
	if (g_cellsAFrame == 0) {
		return;
	}
	UInt32* words = static_cast<UInt32*>(root);
	if (words[0] != kNiNodeVtable) {
		++g_counts.otherClass;
		return;
	}
	if (!g_held.Keep(static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(root)))) {
		++g_counts.drawnAtOnce;
		return;
	}
	InterlockedIncrement(reinterpret_cast<volatile LONG*>(words + 1));
	words[0] = HeldTable();
	++g_counts.held;
}

void NewCellsLoadEnds() {
	if (g_cellsAFrame == 0) {
		return;
	}
	++g_counts.loads;
	g_counts.most = g_held.Size() > g_counts.most ? g_held.Size() : g_counts.most;
	if (g_held.TooMany()) {
		++g_counts.whole;
		DrawAll();
	}
}

bool NewCellsHeldBack() {
	return g_held.Size() != 0;
}

void InstallNewCellsHoldBack(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	const int cells = static_cast<int>(GetPrivateProfileIntA("Route", "NewCellsHoldBack", hb::Shipped(), iniPath));
	if (cells <= 0) {
		return;
	}
	std::memcpy(g_table, Words(kNiNodeVtable - 4), sizeof(g_table));
	if (g_table[1 + kOnVisibleSlot] != kNiNodeOnVisible) {
		log("Route: new cells held back - not installed: NiNode's OnVisible is %08X, not the game's", g_table[1 + kOnVisibleSlot]);
		return;
	}
	g_table[1 + kOnVisibleSlot] = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&NotVisible));
	if (!AddStepHook(&Step, "the new cells' first draw", log)) {
		log("Route: new cells held back - not installed: no step hook");
		return;
	}
	g_log = log;
	g_cellsAFrame = static_cast<UInt32>(cells);
	log("Route: new cells held back (on) - the cells a grid's move attaches are drawn from the next frame on, %u a frame", g_cellsAFrame);
}

void LogNewCellsHoldBackSummary() {
	if (g_cellsAFrame == 0 || g_counts.loads == 0) {
		return;
	}
	g_log("Route: new cells held back (on) - since the start %llu loads of the grid: %llu cells drawn in a later frame, the most at once %zu; %llu drawn at "
	      "once (%llu whole grids), %llu of another class",
	      g_counts.loads, g_counts.held, g_counts.most, g_counts.drawnAtOnce, g_counts.whole, g_counts.otherClass);
}

}  // namespace obng::plugin
