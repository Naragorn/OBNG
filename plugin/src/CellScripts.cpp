// [Route] CellScripts: see CellScripts.h and src/engine/world/CellScriptsLogic.h.
#include "CellScripts.h"

#include <windows.h>

#include <cstring>

#include "Memory.h"
#include "StepHooks.h"
#include "Types.h"
#include "engine/world/CellScriptsLogic.h"

namespace obng::plugin {

namespace {

namespace cs = obng::engine::world::cell_scripts;

// Read 2026-12-03 in the instructions (objdump of Oblivion.exe 1.2.0.416; the ranges in CellScriptsLogic.h):
constexpr UInt32 kWalk = 0x004CB8C0;                              // TESObjectCELL::RunScripts(a1, a2): thiscall, ret 8, al
constexpr UInt32 kSiteInterior = 0x00440347;                      // TES::RunScripts' call for an interior, arguments (0, 0)
constexpr UInt8 kSiteInteriorBytes[] = {0xE8, 0x74, 0xB5, 0x08, 0x00};
constexpr UInt32 kSiteExterior = 0x004403E4;                      // ... for each attached cell of the grid, (0, 0)
constexpr UInt8 kSiteExteriorBytes[] = {0xE8, 0xD7, 0xB4, 0x08, 0x00};
constexpr UInt32 kRunScript = 0x004D7190;                         // TESObjectREFR::RunScript: thiscall, ret, al
constexpr UInt32 kInventoryScripts = 0x0048E740;                  // InventoryChanges::RunScripts(ref): thiscall, ret 4, al
constexpr UInt32 kSiteInventory = 0x004D71DC;                     // its call in RunScript
constexpr UInt8 kSiteInventoryBytes[] = {0xE8, 0x5F, 0x75, 0xFB, 0xFF};
constexpr UInt32 kScriptRun = 0x004FBE00;                         // Script::Run: thiscall, four arguments, ret 10h
constexpr UInt8 kScriptRunBytes[] = {0x56, 0x8B, 0xF1, 0x8B, 0x4C, 0x24, 0x14};  // push esi; mov esi,ecx; mov ecx,[esp+14h]
constexpr UInt32 kObjectLock = 0x00B35C80;                        // the lock object the walk enters for the cell (0x004CB8C8)
constexpr UInt32 kLockEnter = 0x00496EA0;                         // thiscall(lock; cell)
constexpr UInt32 kLockLeave = 0x00496F50;
constexpr UInt32 kPlayer = 0x00B333C4;                            // the player; its cell at +0x40 (0x004CB8D7, 0x006ECC80)
constexpr UInt32 kTempReference = 0x00B34428;                     // the reference item scripts run on (0x0048E7A8)
constexpr UInt32 kPlainVtable = 0x00A46C44;                       // TESObjectREFR's: +0x154 0x00422DE0 (mov eax,[ecx+3Ch]), +0x190 0x0069D990
                                                                  // (xor al,al), +0x170 0x004D9B40 (mov eax,[ecx+1Ch]), +0x194 0x004D8AA0
constexpr UInt32 kSetLocation = 0x004D8A30;                       // SetLocationOnReference: thiscall(ref; three dwords), ret 0Ch
constexpr UInt32 kCellList = 0x48;                                // the cell's reference list: the head node inline (item +0, next +4)
constexpr UInt32 kRefFlags = 0x08, kRefBase = 0x1C, kRefPosition = 0x2C, kRefCell = 0x40;
constexpr UInt32 kRefScriptPresence = 0x4E;                       // the extra list at +0x44, its presence bytes at +0x08, byte 2
constexpr UInt32 kListScriptPresence = 0x0A;                      // an item's extra list: the same byte
constexpr UInt32 kBaseType = 0x04;
constexpr UInt32 kSlotGet3D = 0x154, kSlotIsActor = 0x190, kSlotSetParentCell = 0x194;

using WalkFn = bool(__fastcall*)(void* cell, void* edx, UInt32 a1, UInt32 a2);
using RunScriptFn = bool(__fastcall*)(void* ref, void* edx);
using InventoryFn = bool(__fastcall*)(void* changes, void* edx, UInt32 ref);
using ScriptRunFn = bool(__fastcall*)(void* script, void* edx, UInt32 ref, UInt32 events, UInt32 container, UInt32 flag);
using LockFn = void(__fastcall*)(void* lock, void* edx, UInt32 cell);
using Get3DFn = UInt32(__fastcall*)(void* ref, void* edx);
using IsActorFn = bool(__fastcall*)(void* ref, void* edx);
using SetParentCellFn = void(__fastcall*)(void* ref, void* edx, UInt32 cell);
using SetLocationFn = void(__fastcall*)(void* ref, void* edx, UInt32 x, UInt32 y, UInt32 z);

cs::Mode g_mode = cs::Mode::Off;
bool g_inventoryPart = true;
cs::Counts g_counts;       // totals; the main thread writes them
cs::Counts g_lastCounts;   // the summary's thread: the totals at its last line
cs::TempWrites g_temp;
UInt32 g_walkedRef = 0;    // the reference the route's walk runs now, until its inventory call came
UInt32 g_inertRef = 0;     // the verify mode: the inert reference whose visit is checked
ScriptRunFn g_scriptRun = nullptr;
LogFn g_log = nullptr;
LONG g_mismatchLines = 0;

template <class T>
T At(UInt32 address) {
	return *reinterpret_cast<const volatile T*>(static_cast<std::uintptr_t>(address));
}
template <class Fn>
Fn Code(UInt32 address) {
	return reinterpret_cast<Fn>(static_cast<std::uintptr_t>(address));
}
void* Object(UInt32 handle) {
	return reinterpret_cast<void*>(static_cast<std::uintptr_t>(handle));
}
UInt32 Handle(const void* object) {
	return static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(object));
}

struct TempPort {
	UInt32 temp;
	void SetParentCell(UInt32 cell) { Code<SetParentCellFn>(At<UInt32>(At<UInt32>(temp) + kSlotSetParentCell))(Object(temp), nullptr, cell); }
	void SetLocation(const std::uint32_t p[3]) { Code<SetLocationFn>(kSetLocation)(Object(temp), nullptr, p[0], p[1], p[2]); }
	void ClearBase() { *reinterpret_cast<volatile UInt32*>(static_cast<std::uintptr_t>(temp + kRefBase)) = 0; }  // 0x006C5420's one store
};

void FlushTempNow() {
	TempPort port{At<UInt32>(kTempReference)};
	g_counts.flushes += cs::Flush(port, g_temp) ? 1u : 0u;
}

void Mismatch(const char* what, UInt32 ref) {
	if (InterlockedIncrement(&g_mismatchLines) <= 10) {
		g_log("Route: cell scripts (verify) - MISMATCH: %s; reference %08X (form %08X, base type %02X)", what, ref, At<UInt32>(ref + 0x0C),
		      At<UInt32>(ref + kRefBase) != 0 ? At<UInt8>(At<UInt32>(ref + kRefBase) + kBaseType) : 0xFF);
	}
}

struct GamePort {
	void Lock(UInt32 cell) { Code<LockFn>(kLockEnter)(Object(kObjectLock), nullptr, cell); }
	void Unlock(UInt32 cell) { Code<LockFn>(kLockLeave)(Object(kObjectLock), nullptr, cell); }
	UInt32 PlayerCell() { return At<UInt32>(At<UInt32>(kPlayer) + kRefCell); }
	UInt32 Head(UInt32 cell) { return cell + kCellList; }
	UInt32 Item(UInt32 node) { return At<UInt32>(node); }
	UInt32 Next(UInt32 node) { return At<UInt32>(node + 4); }
	bool PlainClass(UInt32 ref) { return At<UInt32>(ref) == kPlainVtable; }
	UInt32 Flags(UInt32 ref) { return At<UInt32>(ref + kRefFlags); }
	UInt32 Base(UInt32 ref) { return At<UInt32>(ref + kRefBase); }
	UInt8 TypeOf(UInt32 base) { return At<UInt8>(base + kBaseType); }
	UInt8 ScriptPresence(UInt32 ref) { return At<UInt8>(ref + kRefScriptPresence); }
	bool Has3D(UInt32 ref) { return Code<Get3DFn>(At<UInt32>(At<UInt32>(ref) + kSlotGet3D))(Object(ref), nullptr) != 0; }
	void IsActor(UInt32 ref) { Code<IsActorFn>(At<UInt32>(At<UInt32>(ref) + kSlotIsActor))(Object(ref), nullptr); }
	void InertSeen(UInt32 ref) { g_inertRef = ref; }
	void FlushTemp() { FlushTempNow(); }
	bool RunScript(UInt32 ref) {
		if (g_inertRef != ref) {
			g_walkedRef = ref;
			const bool result = Code<RunScriptFn>(kRunScript)(Object(ref), nullptr);
			g_walkedRef = 0;
			return result;
		}
		// The verify mode: an inert reference's visit must run nothing and change nothing of what made it inert.
		g_inertRef = 0;
		const std::uint64_t runs = g_counts.scriptRuns;
		const UInt32 flags = Flags(ref);
		const UInt8 presence = ScriptPresence(ref);
		const bool result = Code<RunScriptFn>(kRunScript)(Object(ref), nullptr);
		++g_counts.inertChecked;
		if (result || g_counts.scriptRuns != runs || Flags(ref) != flags || ScriptPresence(ref) != presence) {
			++g_counts.inertMismatches;
			Mismatch(result ? "an inert reference's RunScript returned true" : g_counts.scriptRuns != runs ? "a script ran in an inert reference's visit"
			                                                                                               : "an inert reference's flags or script bit changed in its visit",
			         ref);
		}
		return result;
	}
};

struct InventoryPort {
	UInt32 FirstEntry(UInt32 changes) { return At<UInt32>(changes); }
	UInt32 FirstExtra(UInt32 entry) { return At<UInt32>(entry); }
	UInt32 Item(UInt32 node) { return At<UInt32>(node); }
	UInt32 Next(UInt32 node) { return At<UInt32>(node + 4); }
	UInt8 ListScriptPresence(UInt32 list) { return At<UInt8>(list + kListScriptPresence); }
};

bool __fastcall CellWalk(void* cell, void* /*edx*/, UInt32 a1, UInt32 a2) {
	if (a1 != 0 || a2 != 0) {
		return Code<WalkFn>(kWalk)(cell, nullptr, a1, a2);  // not the frame's pass as read: the original
	}
	GamePort port;
	cs::WalkCounts walk;
	const bool result = cs::WalkCell(port, Handle(cell), g_mode == cs::Mode::On, &walk);
	++g_counts.walks;
	g_counts.references += walk.references;
	g_counts.inert += walk.inert;
	g_counts.run += walk.run;
	return result;
}

// The verify mode's check of one inventory call predicted to run nothing: the original ran; what it left.
void CheckInertInventory(UInt32 ref, bool result, std::uint64_t runsBefore) {
	const UInt32 temp = At<UInt32>(kTempReference);
	++g_counts.inventoryChecked;
	const bool same = !result && g_counts.scriptRuns == runsBefore && At<UInt32>(temp + kRefCell) == 0 && At<UInt32>(temp + kRefBase) == 0 &&
	                  At<UInt32>(temp + kRefPosition) == At<UInt32>(ref + kRefPosition) &&
	                  At<UInt32>(temp + kRefPosition + 4) == At<UInt32>(ref + kRefPosition + 4) &&
	                  At<UInt32>(temp + kRefPosition + 8) == At<UInt32>(ref + kRefPosition + 8);
	if (!same) {
		++g_counts.inventoryMismatches;
		Mismatch(result ? "an inventory call predicted to run nothing returned true"
		                : g_counts.scriptRuns != runsBefore ? "a script ran in an inventory call predicted to run nothing"
		                                                    : "the temporary reference is not as the kept writes would leave it",
		         ref);
	}
}

bool __fastcall InventoryScripts(void* changes, void* /*edx*/, UInt32 ref) {
	++g_counts.inventoryCalls;
	cs::InventoryFacts facts;
	facts.on = g_inventoryPart;
	facts.inWalk = ref != 0 && ref == g_walkedRef;
	g_walkedRef = 0;  // only the walked reference's own first call: a walk inside a script is the original's
	facts.refNull = ref == 0;
	if (facts.on && facts.inWalk) {
		const UInt32 temp = At<UInt32>(kTempReference);
		facts.cellNull = At<UInt32>(ref + kRefCell) == 0;
		facts.tempPlain = temp != 0 && At<UInt32>(temp) == kPlainVtable;
		facts.refHasScript = (At<UInt8>(ref + kRefScriptPresence) & cs::kScriptBit) != 0;
		InventoryPort port;
		facts.mayRun = !facts.cellNull && facts.tempPlain && !facts.refHasScript && cs::MayRunItemScript(port, Handle(changes));
	}
	const cs::InventoryPath path = cs::PathOf(facts);
	if (g_mode == cs::Mode::Verify) {
		const std::uint64_t runs = g_counts.scriptRuns;
		const bool result = Code<InventoryFn>(kInventoryScripts)(changes, nullptr, ref);
		if (path == cs::InventoryPath::Keep) {
			CheckInertInventory(ref, result, runs);
		}
		return result;
	}
	if (path == cs::InventoryPath::Keep) {
		const std::uint32_t position[3] = {At<UInt32>(ref + kRefPosition), At<UInt32>(ref + kRefPosition + 4), At<UInt32>(ref + kRefPosition + 8)};
		g_temp.Keep(At<UInt32>(ref + kRefCell), position);
		++g_counts.inventoryKept;
		return false;
	}
	FlushTempNow();
	return Code<InventoryFn>(kInventoryScripts)(changes, nullptr, ref);
}

bool __fastcall ScriptRunCounted(void* script, void* /*edx*/, UInt32 ref, UInt32 events, UInt32 container, UInt32 flag) {
	++g_counts.scriptRuns;  // the script pass's thread; another thread's run is a count apart at worst
	return g_scriptRun(script, nullptr, ref, events, container, flag);
}

void BeforeStep() {
	++g_counts.frames;
}

bool PatchCallSite(UInt32 site, const UInt8* bytes, UInt32 length, const void* target, const char* what, LogFn log) {
	if (!Verify(site, bytes, length)) {
		char have[32];
		DescribeBytes(site, have, sizeof(have));
		log("Route: cell scripts - %s at %08X reads %s, not the game's own bytes", what, site, have);
		return false;
	}
	UInt8 patch[5] = {0xE8, 0, 0, 0, 0};
	const UInt32 rel = Handle(target) - (site + 5);
	std::memcpy(patch + 1, &rel, 4);
	if (!SafeWrite(site, patch, sizeof(patch))) {
		log("Route: cell scripts - %s at %08X could not be patched", what, site);
		return false;
	}
	return true;
}

}  // namespace

void InstallCellScripts(const char* iniPath, LogFn log) {
	const cs::Mode mode = cs::ModeOf(static_cast<int>(GetPrivateProfileIntA("Route", "CellScripts", 0, iniPath)));
	if (mode == cs::Mode::Off || g_mode != cs::Mode::Off) {
		return;
	}
	g_log = log;
	// The verify mode predicts the inventory's part always; on, a key leaves it out.
	g_inventoryPart = mode == cs::Mode::Verify || GetPrivateProfileIntA("Route", "CellScriptsInventory", 1, iniPath) != 0;
	const bool sites = Verify(kSiteInterior, kSiteInteriorBytes, sizeof(kSiteInteriorBytes)) &&
	                   Verify(kSiteExterior, kSiteExteriorBytes, sizeof(kSiteExteriorBytes)) &&
	                   Verify(kSiteInventory, kSiteInventoryBytes, sizeof(kSiteInventoryBytes));
	if (!sites) {
		log("Route: cell scripts - one of the three call sites does not read the game's own bytes; the pass stays as it is");
		return;
	}
	if (mode == cs::Mode::Verify &&
	    !InstallEntryDetour("Script::Run 0x004FBE00 (cell scripts: the verify mode's count)", kScriptRun, kScriptRunBytes, sizeof(kScriptRunBytes),
	                        reinterpret_cast<const void*>(&ScriptRunCounted), reinterpret_cast<void**>(&g_scriptRun), log, DetourRole::Shadow)) {
		return;
	}
	g_mode = mode;  // before the patches: the routes read it
	if (!PatchCallSite(kSiteInventory, kSiteInventoryBytes, sizeof(kSiteInventoryBytes), reinterpret_cast<const void*>(&InventoryScripts), "the inventory's call", log) ||
	    !PatchCallSite(kSiteInterior, kSiteInteriorBytes, sizeof(kSiteInteriorBytes), reinterpret_cast<const void*>(&CellWalk), "the interior's call", log) ||
	    !PatchCallSite(kSiteExterior, kSiteExteriorBytes, sizeof(kSiteExteriorBytes), reinterpret_cast<const void*>(&CellWalk), "the grid's call", log)) {
		// A site patched before the failing one keeps working: each route is whole by itself (the inventory's
		// keeps nothing without the walk; a walk without the inventory's route only leaves inert references out).
		log("Route: cell scripts - not every call site was patched; what was patched stays on");
	}
	AddStepHook(&BeforeStep, "the cell scripts' frame count", log);
	if (mode == cs::Mode::Verify) {
		log("Route: cell scripts (verify) - the frame's script pass runs the original's sequence; every reference and inventory predicted to "
		    "do nothing is checked against what it did");
	} else {
		log("Route: cell scripts (on) - the frame's script pass leaves out the references that have nothing to run%s",
		    g_inventoryPart ? " and the inventories without a scripted item" : "; the inventory's part is off");
	}
}

void LogCellScriptsSummary() {
	if (g_mode == cs::Mode::Off || g_log == nullptr) {
		return;
	}
	char line[700];
	const cs::Counts now = g_counts;  // read beside the main thread: a frame apart at worst
	cs::FormatSummary(cs::Window(now, g_lastCounts), g_mode, g_inventoryPart, line, sizeof(line));
	g_lastCounts = now;
	g_log("%s", line);
}

}  // namespace obng::plugin
