#include "CellAttachOnce.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

#include "GridLoadSpread.h"
#include "Memory.h"
#include "NewCellsHoldBack.h"
#include "StepHooks.h"
#include "engine/loading/PlayGateLogic.h"
#include "engine/scene/SceneUpdate.h"
#include "engine/world/CellAttachOnceLogic.h"

namespace obng::plugin {

namespace {

namespace cao = obng::engine::world::cell_attach_once;
namespace su = obng::engine::scene::scene_update;
namespace sue = obng::engine::scene::scene_update::engine;

// Read 2027-01-01 in Oblivion.exe 1.2.416 (objdump). TES::GridArrayLoad, __thiscall(tes), RET: `sub esp,18h;
// mov eax,[00B06A2C]`. The land's root at TES +0x10 (`mov ecx,[ebp+10h]` at 0x00444675 and 0x0044467D).
constexpr UInt32 kGridLoad = 0x00444340;
constexpr UInt8 kGridLoadBytes[] = {0x83, 0xEC, 0x18, 0xA1, 0x2C, 0x6A, 0xB0, 0x00};
// NiAVObject::UpdateProperties and UpdateEffects, __thiscall(node), RET; Update, __thiscall(node, float, bool), RET 8.
constexpr UInt32 kUpdateProperties = 0x00707610, kUpdateEffects = 0x00707980, kUpdate = 0x00707370;
constexpr UInt32 kUpdateReferences = 0x004CB790;  // TESObjectCELL::UpdateReferences3DandProcess, __thiscall(cell), RET
constexpr UInt32 kAttachProperties = 0x004D642F;  // AttachToWorld: mov ecx,edi (the root) before it
constexpr UInt32 kRootProperties = 0x00444669;    // GridArrayLoad, loop 2: mov ecx,edi (the root) before it
constexpr UInt32 kLandProperties = 0x00444678, kLandEffects = 0x00444680;
constexpr UInt32 kRootUpdate = 0x004D5C1D;        // AttachModels, a buffered cell: mov ecx,esi (the root) before it
constexpr UInt32 kReferencesCall = 0x004D5C24;    // the next call after it
// TESObjectREFR::UpdateReference3D: mov ecx,[esi+3Ch] (the node), esi the reference, kept over the call
// (mov edx,[esi] at 0x004DC20C behind it).
constexpr UInt32 kReferenceUpdate = 0x004DC207;
constexpr UInt32 kIsActorSlot = 0x190;  // mov eax,[edx+190h]; call eax; test al,al at 0x004DC21A
constexpr UInt32 kReferences = 0x04;    // NiRefObject's count

using NodeFn = void(__thiscall*)(void* node);
using UpdateFn = void(__thiscall*)(void* node, float time, UInt32 controllers);
using GridLoadFn = void(__thiscall*)(void* tes);
using IsActorFn = bool(__thiscall*)(void* reference);
using DeleteFn = void(__thiscall*)(void* object, UInt32 flags);

LogFn g_log = nullptr;
cao::Mode g_mode = cao::Mode::Off;
void* g_gridLoad = nullptr;
DWORD g_mainThread = 0;
obng::engine::loading::play_gate::Gate g_gate;
double g_ticksPerMs = 1.0;
// The main thread's alone, like the counts (read by the summary without a lock: a count may be one behind).
bool g_loading = false;        // inside a load of the grid in play
void* g_land = nullptr;        // the land's root with an update owed
UInt32 g_freshRoot = 0;        // the cell's root just updated, until its references' updates are through
cao::Owed g_owed;
cao::Counts g_counts;

UInt32 HandleOf(const void* pointer) {
	return static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(pointer));
}

template <class Fn>
Fn At(UInt32 address) {
	return reinterpret_cast<Fn>(static_cast<std::uintptr_t>(address));
}

double NowMs() {
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	return static_cast<double>(now.QuadPart) / g_ticksPerMs;
}

bool Mine() {
	return g_loading && GetCurrentThreadId() == g_mainThread;
}

void Hold(void* node) {
	InterlockedIncrement(reinterpret_cast<volatile LONG*>(static_cast<UInt8*>(node) + kReferences));
}

void LetGo(void* node) {
	if (InterlockedDecrement(reinterpret_cast<volatile LONG*>(static_cast<UInt8*>(node) + kReferences)) == 0) {
		reinterpret_cast<DeleteFn>(**static_cast<void***>(node))(node, 1);
	}
}

// Mode 2: how many of a new cell's geometries have no property state yet, or another one than the update gives them.
// NiGeometry's state at +0xAC, its ten properties from +8 to +2F (tes4decomp NiGeometry.h, NiPropertyState.h).
// Told by the vtable's UpdatePropertiesDownward: a light shares the kind's other slots and has no state.
constexpr UInt32 kGeometryState = 0xAC, kStateProperties = 0x08, kStateKinds = 10;
constexpr UInt32 kSlotPropertiesDownward = 0x6C, kGeometryPropertiesDownward = 0x00722B30;
struct StateSeen {
	UInt32 geometry;
	UInt32 properties[kStateKinds];
};
StateSeen* g_states = nullptr;
constexpr UInt32 kMostStates = 8192;

UInt32 LookAtStates(UInt32 node, UInt32 count) {
	const sue::Tree tree;
	const su::Kind kind = node != 0 ? tree.KindOf(node) : su::Kind::Other;
	if (kind == su::Kind::Node) {
		for (UInt32 i = 0; i < tree.SlotCount(node); ++i) {
			count = LookAtStates(tree.ChildAt(node, i), count);
		}
	} else if (node != 0 && sue::Slot(node, kSlotPropertiesDownward) == kGeometryPropertiesDownward && count < kMostStates) {
		const UInt32 state = sue::Dword(node, kGeometryState);
		g_states[count].geometry = node;
		g_counts.noState += state == 0 ? 1u : 0u;
		for (UInt32 i = 0; i < kStateKinds; ++i) {
			g_states[count].properties[i] = state == 0 ? 0 : sue::Dword(state, kStateProperties + 4 * i);
		}
		++count;
	}
	return count;
}

void CheckStates(void* root) {
	const UInt32 count = LookAtStates(HandleOf(root), 0);
	At<NodeFn>(kUpdateProperties)(root);
	g_counts.geometries += count;
	for (UInt32 i = 0; i < count; ++i) {
		const UInt32 state = sue::Dword(g_states[i].geometry, kGeometryState);
		bool same = state != 0;
		for (UInt32 k = 0; same && k < kStateKinds; ++k) {
			same = sue::Dword(state, kStateProperties + 4 * k) == g_states[i].properties[k];
		}
		g_counts.otherState += same ? 0u : 1u;
	}
}

// In AttachToWorld: the root's first UpdateProperties. Its second comes in the same load.
void __fastcall AttachProperties(void* root, void*) {
	if (Mine() && g_owed.Keep(HandleOf(root))) {
		Hold(root);
		++g_counts.rootsLeftOut;
		return;
	}
	At<NodeFn>(kUpdateProperties)(root);
}

void __fastcall RootProperties(void* root, void*) {
	if (g_mode == cao::Mode::Check && Mine()) {
		CheckStates(root);
	} else {
		At<NodeFn>(kUpdateProperties)(root);
	}
	if (Mine()) {
		const std::size_t before = g_owed.Size();
		g_owed.Paid(HandleOf(root));
		NewCellAttached(root);  // the cell is done: loop 2 comes here once for each new one
		if (g_owed.Size() != before) {
			LetGo(root);
		}
	}
}

void __fastcall LandProperties(void* land, void*) {
	if (Mine()) {
		g_land = land;
		++g_counts.landLeftOut;
		return;
	}
	At<NodeFn>(kUpdateProperties)(land);
}

void __fastcall LandEffects(void* land, void*) {
	if (Mine() && g_land == land) {
		return;
	}
	At<NodeFn>(kUpdateEffects)(land);
}


void __fastcall UpdateReferences(void* cell, void*) {
	At<NodeFn>(kUpdateReferences)(cell);
	g_freshRoot = 0;
}

UInt32 ParentOf(UInt32 node) {
	return sue::Dword(node, sue::kParentOffset);
}

bool LeaveOut(void* node, void* reference) {
	const UInt32 handle = HandleOf(node);
	if ((*reinterpret_cast<IsActorFn**>(reference))[kIsActorSlot / 4](reference)) {
		++g_counts.updatesActor;
		return false;
	}
	if (!cao::Under(handle, g_freshRoot, &ParentOf)) {
		++g_counts.updatesElsewhere;
		return false;
	}
	su::Transform expected;
	su::Compose(sue::TransformAt(ParentOf(handle), sue::kWorldTransformOffset), sue::TransformAt(handle, sue::kLocalTransformOffset), expected);
	if (!cao::InPlace(expected, sue::TransformAt(handle, sue::kWorldTransformOffset))) {
		++g_counts.updatesNotInPlace;
		return false;
	}
	return true;
}

// Mode 2: the places and bounds of a subtree before and after an update that would have been left out.
constexpr UInt32 kMostChecked = 16384;
struct Seen {
	UInt32 node;
	su::Transform world;
	su::Bound bound;
};
Seen* g_seen = nullptr;  // mode 2 only

UInt32 Look(UInt32 node, UInt32 count) {
	if (node == 0 || count == kMostChecked) {
		return count;
	}
	g_seen[count] = {node, sue::TransformAt(node, sue::kWorldTransformOffset), sue::BoundAt(node, sue::kWorldBoundOffset)};
	++count;
	const sue::Tree tree;
	if (tree.KindOf(node) == su::Kind::Node) {
		for (UInt32 i = 0; i < tree.SlotCount(node); ++i) {
			count = Look(tree.ChildAt(node, i), count);
		}
	}
	return count;
}

void Checked(void* node, float time, UInt32 controllers) {
	UInt32 count = Look(HandleOf(node), 0);
	// The way up too: its bounds are merged anew by the update.
	for (UInt32 up = ParentOf(HandleOf(node)); up != 0 && count < kMostChecked; up = ParentOf(up)) {
		g_seen[count++] = {up, sue::TransformAt(up, sue::kWorldTransformOffset), sue::BoundAt(up, sue::kWorldBoundOffset)};
	}
	At<UpdateFn>(kUpdate)(node, time, controllers);
	++g_counts.checked;
	for (UInt32 i = 0; i < count; ++i) {
		const su::Bound bound = sue::BoundAt(g_seen[i].node, sue::kWorldBoundOffset);
		float off = cao::Off(bound.radius, g_seen[i].bound.radius);
		for (int k = 0; k < 3; ++k) {
			const float axis = cao::Off(bound.center[k], g_seen[i].bound.center[k]);
			off = axis > off ? axis : off;
		}
		++g_counts.checkedNodes;
		g_counts.farthest = off > g_counts.farthest ? off : g_counts.farthest;
		if (!cao::InPlace(g_seen[i].world, sue::TransformAt(g_seen[i].node, sue::kWorldTransformOffset)) || !(off <= cao::kBoundWithin)) {
			++g_counts.changedNodes;
		}
	}
}

// In AttachModels, for a cell that waited in the buffer: the whole tree once more, then the references' updates. A root
// whose properties are owed had its first Update right behind them, in this load.
void __fastcall RootUpdate(void* root, void*, float time, UInt32 controllers) {
	const bool mine = Mine();
	if (mine && g_owed.Has(HandleOf(root))) {
		++g_counts.wholeLeftOut;
		if (g_mode == cao::Mode::Check) {
			Checked(root, time, controllers);
		}
	} else {
		At<UpdateFn>(kUpdate)(root, time, controllers);
	}
	g_freshRoot = mine ? HandleOf(root) : 0;
}

void __fastcall ReferenceUpdate(void* node, void* reference, float time, UInt32 controllers) {
	if (g_freshRoot != 0 && Mine() && LeaveOut(node, reference)) {
		++g_counts.updatesLeftOut;
		if (g_mode == cao::Mode::Check) {
			Checked(node, time, controllers);
		}
		return;
	}
	At<UpdateFn>(kUpdate)(node, time, controllers);
}

// The call's own edx is free for a __thiscall: it carries the reference, which the caller holds in esi.
__declspec(naked) void ReferenceUpdateThunk() {
	__asm {
		mov edx, esi
		jmp ReferenceUpdate
	}
}

void __fastcall GridLoad(void* tes, void*) {
	g_loading = g_mainThread != 0 && GetCurrentThreadId() == g_mainThread && !g_loading && g_gate.InPlay(NowMs());
	const bool mine = g_loading;
	if (mine) {
		GridLoadSpreadBegins(tes);
		NewCellsLoadBegins(GridLoadGoesOn());
	}
	reinterpret_cast<GridLoadFn>(g_gridLoad)(tes);
	if (!mine) {
		return;
	}
	g_loading = false;
	g_freshRoot = 0;
	++g_counts.loads;
	while (void* root = reinterpret_cast<void*>(static_cast<std::uintptr_t>(g_owed.Take()))) {
		At<NodeFn>(kUpdateProperties)(root);
		LetGo(root);
		++g_counts.rootsAtEnd;
	}
	if (g_land != nullptr) {
		At<NodeFn>(kUpdateProperties)(g_land);
		At<NodeFn>(kUpdateEffects)(g_land);
		g_land = nullptr;
		++g_counts.landAtEnd;
	}
	NewCellsLoadEnds();
	GridLoadSpreadEnds(tes);
}

void Step() {
	g_mainThread = GetCurrentThreadId();
	g_gate.Step(NowMs());
}

struct Call {
	UInt32 site, original;
	const void* mine;
};

const Call kCalls[] = {
    {kAttachProperties, kUpdateProperties, reinterpret_cast<const void*>(&AttachProperties)},
    {kRootProperties, kUpdateProperties, reinterpret_cast<const void*>(&RootProperties)},
    {kLandProperties, kUpdateProperties, reinterpret_cast<const void*>(&LandProperties)},
    {kLandEffects, kUpdateEffects, reinterpret_cast<const void*>(&LandEffects)},
    {kRootUpdate, kUpdate, reinterpret_cast<const void*>(&RootUpdate)},
    {kReferencesCall, kUpdateReferences, reinterpret_cast<const void*>(&UpdateReferences)},
    {kReferenceUpdate, kUpdate, reinterpret_cast<const void*>(&ReferenceUpdateThunk)},
};

void CallBytes(const Call& call, UInt32 target, UInt8 (&out)[5]) {
	const UInt32 rel = target - (call.site + 5);
	out[0] = 0xE8;
	std::memcpy(out + 1, &rel, 4);
}

}  // namespace

void InstallCellAttachOnce(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	const cao::Mode mode = cao::ModeOf(static_cast<int>(GetPrivateProfileIntA("Route", "CellAttachOnce", cao::Shipped(), iniPath)));
	if (mode == cao::Mode::Off) {
		return;
	}
	for (const Call& call : kCalls) {
		UInt8 expected[5];
		CallBytes(call, call.original, expected);
		if (!Verify(call.site, expected, sizeof(expected))) {
			log("Route: cell attach once - the call at %08X is not the game's own; not installed", call.site);
			return;
		}
	}
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	if (!AddStepHook(&Step, "the cells' attach", log)) {
		log("Route: cell attach once - not installed: no step hook");
		return;
	}
	// The load's entry first: without it nothing is ever left out, and a call patched alone is the game's.
	if (!InstallEntryDetour("TES::GridArrayLoad 0x00444340 (cell attach once)", kGridLoad, kGridLoadBytes, sizeof(kGridLoadBytes),
	                        reinterpret_cast<const void*>(&GridLoad), &g_gridLoad, log, DetourRole::Route)) {
		log("Route: cell attach once - not installed: the grid's load is not free");
		return;
	}
	if (mode == cao::Mode::Check) {
		g_seen = new Seen[kMostChecked];
		g_states = new StateSeen[kMostStates];
	}
	g_log = log;
	g_mode = mode;
	for (const Call& call : kCalls) {
		UInt8 patch[5];
		CallBytes(call, HandleOf(call.mine), patch);
		if (!SafeWrite(call.site, patch, sizeof(patch))) {
			log("Route: cell attach once - the call at %08X could not be written; that one stays the game's", call.site);
		}
	}
	log("Route: cell attach once (%s) - in a grid's move each new cell's properties are worked out once, the land's once for all of them, and "
	    "a reference that stands in place after its cell's update is %s",
	    mode == cao::Mode::Route ? "route" : "check", mode == cao::Mode::Route ? "not updated a second time" : "updated again and compared");
}

void LogCellAttachOnceSummary() {
	const cao::Counts c = g_counts;
	if (g_mode == cao::Mode::Off || c.loads == 0) {
		return;
	}
	g_log("Route: cell attach once (%s) - since the start %llu loads of the grid: %llu roots' first properties left out (%llu made at the end), the land's "
	      "%llu times (%llu made); %llu roots' second updates left out; %llu references' updates left out, made for %llu actors, %llu not in place, %llu elsewhere",
	      g_mode == cao::Mode::Route ? "route" : "check", c.loads, c.rootsLeftOut, c.rootsAtEnd, c.landLeftOut, c.landAtEnd, c.wholeLeftOut, c.updatesLeftOut,
	      c.updatesActor, c.updatesNotInPlace, c.updatesElsewhere);
	if (g_mode == cao::Mode::Check) {
		g_log("Route: cell attach once (check) - %llu updates compared, %llu of %llu nodes changed by them; the farthest a bound moved: %.4f units; "
		      "%llu geometries of the new cells: %llu had no property state before the cell's update, %llu another one",
		      c.checked, c.changedNodes, c.checkedNodes, static_cast<double>(c.farthest), c.geometries, c.noState, c.otherState);
	}
}

}  // namespace obng::plugin
