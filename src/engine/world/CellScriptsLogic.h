#pragma once

// The cells' script pass, every frame (TES::RunScripts 0x004402F0 -> TESObjectCELL::RunScripts 0x004CB8C0 for
// every attached cell -> TESObjectREFR::RunScript 0x004D7190 for every reference with 3D or disabled): the same
// computation without the calls that do nothing. Class A. Read 2026-12-03 in the instructions
// (0x004CB8C0 - 0x004CB972, 0x004D7190 - 0x004D7234, 0x0048E740 - 0x0048E999, 0x0041E210 - 0x0041E245):
//
// - The walk takes the object lock for the cell, reads the player's cell, and for each list node (cell +0x48: the
//   item at +0, the next node at +4, read before the visit) with an item: with 3D (vtable +0x154) or the disabled
//   flag (form flags 0x800) it calls IsActor (vtable +0x190, the result unused with the two arguments 0 the frame's
//   callers pass) and RunScript; a true result ends the walk with 1; else the player's cell is read again and a
//   change ends the walk with 1.
// - RunScript returns 0 at once for a deleted reference (flags 0x20). For a base of type 0x17, 0x23 or 0x24
//   (container, NPC, creature) it runs the inventory's scripts (InventoryChanges::RunScripts 0x0048E740); then the
//   reference's own script if its extra list has one - found by BaseExtraList::GetExtraData 0x0041E210, which tests
//   the type's presence bit (list +0x08, byte type >> 3, bit type & 7; ExtraScript 0x12: byte 2, bit 2) and returns
//   0 before anything else when it is clear.
//
// So a reference of the plain class (its Get3D 0x00422DE0 a load, its IsActor 0x0069D990 a constant) that is
// deleted, or whose base is no inventory type and whose script bit is clear, is visited for nothing: no write, a
// false result, and a player's cell no code ran to change. The walk here leaves those out and is the original's
// sequence for every other reference.
//
// The inventory's scripts: with no item whose extra list has the script bit the original still counts the item
// list twice and writes the temporary reference [0x00B34428] (T): SetParentCell(cell) (vtable +0x194; a change
// note 4 through vtable +0x40 when the cell differs), SetLocationOnReference 0x004D8A30 (the position's three
// dwords at +0x2C and a change note 4), then SetParentCell(0) and the base (+0x1C) cleared. What is left after k
// such calls is the last one's: T's position the last reference's, its cell and base 0, the change note made
// (ChangesMap::AddChange 0x00452C20 only ORs the flag into the form's entry). The rebuild keeps the last one
// and makes those four calls once - before the next script that could look (an item script, or the walked
// reference's own) and at the walk's end - so T is in the original's state whenever a script of this pass runs.

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace obng::engine::world::cell_scripts {

using Handle = std::uint32_t;

enum class Mode : std::uint8_t { Off, Verify, On };

constexpr Mode ModeOf(int key) {
	return key == 1 ? Mode::Verify : key == 2 ? Mode::On : Mode::Off;
}

inline constexpr std::uint32_t kFlagDeleted = 0x20;    // RunScript's first test (0x004D7194 - 0x004D719E)
inline constexpr std::uint32_t kFlagDisabled = 0x800;  // the walk's test beside the 3D (0x004CB910 - 0x004CB918)
inline constexpr std::uint8_t kScriptBit = 0x04;       // ExtraScript 0x12 in the presence bytes: byte 2, bit 2

// The base types whose references carry an inventory (0x004D71B3 - 0x004D71BE).
constexpr bool IsInventoryType(std::uint8_t formType) {
	return formType == 0x17 || formType == 0x23 || formType == 0x24;
}

// A reference the original's visit does nothing for. Port: PlainClass(ref) - the class whose Get3D and IsActor
// are known to be a load and a constant -, Flags(ref), Base(ref) and TypeOf(base) (read only for a reference not
// deleted, as the original; a reference without a base is never inert - the original reads the base only of the
// references it runs, and what it does with none is left to it), ScriptPresence(ref) - the extra list's presence
// byte 2.
template <class Port>
bool Inert(Port& port, Handle ref) {
	if (!port.PlainClass(ref)) {
		return false;
	}
	if ((port.Flags(ref) & kFlagDeleted) != 0) {
		return true;
	}
	const Handle base = port.Base(ref);
	return base != 0 && !IsInventoryType(port.TypeOf(base)) && (port.ScriptPresence(ref) & kScriptBit) == 0;
}

struct WalkCounts {
	std::uint32_t references = 0;  // list nodes with an item
	std::uint32_t inert = 0;       // of them inert (left out when skipping)
	std::uint32_t run = 0;         // RunScript calls
	std::uint32_t cut = 0;         // walks ended because a script took the next node out of the list
};

// Whether `node` is still a node of the list that begins at `head`: found by walking from the head, never by
// reading `node` itself (a node a script unlinked is freed).
template <class Port>
bool StillInList(Port& port, Handle head, Handle node) {
	for (Handle at = head; at != 0; at = port.Next(at)) {
		if (at == node) {
			return true;
		}
	}
	return false;
}

// TESObjectCELL::RunScripts(0, 0) over a port. skipInert = false is the original's sequence call for call (the
// verify mode and the oracle); true leaves the inert references out. Port beyond Inert's: Lock(cell),
// Unlock(cell), PlayerCell(), Head(cell) - the first list node -, Item(node), Next(node), Has3D(ref),
// IsActor(ref), RunScript(ref), FlushTemp() - the kept writes of the temporary reference made now -,
// InertSeen(ref) - the verify mode's note before an inert reference's visit.
template <class Port>
bool WalkCell(Port& port, Handle cell, bool skipInert, WalkCounts* counts) {
	port.Lock(cell);
	const Handle start = port.PlayerCell();
	bool result = false;
	Handle node = port.Head(cell);
	while (node != 0) {
		const Handle ref = port.Item(node);
		node = port.Next(node);  // before the visit: a script may unlink the node it stands on
		if (ref == 0) {
			continue;
		}
		++counts->references;
		const bool inert = Inert(port, ref);
		counts->inert += inert ? 1u : 0u;
		if (inert && skipInert) {
			continue;
		}
		if (!port.Has3D(ref) && (port.Flags(ref) & kFlagDisabled) == 0) {
			continue;
		}
		if (inert) {
			port.InertSeen(ref);
		}
		port.IsActor(ref);
		if ((port.ScriptPresence(ref) & kScriptBit) != 0) {
			port.FlushTemp();  // its own script runs inside RunScript: the temporary reference as the original has it
		}
		++counts->run;
		if (port.RunScript(ref)) {
			result = true;
			break;
		}
		if (port.PlayerCell() != start) {
			result = true;
			break;
		}
		// The original reads the next node before the visit and goes on there whatever the script did; a script
		// that took that node out of the list leaves it freed (the crash Engine Crash Fixes' CellScriptWalk
		// answers in the game's own walk, 2026-12-09). Here the walk of this cell ends for the frame instead.
		if (node != 0 && !StillInList(port, port.Head(cell), node)) {
			++counts->cut;
			break;
		}
	}
	port.FlushTemp();
	port.Unlock(cell);
	return result;
}

// Whether InventoryChanges::RunScripts could run a script: an item's extra list with the script bit. A superset
// of the original's own condition (it also wants the script's flag and type): true sends the call to the
// original. The walk is the original's - a null entry ends it, a null extra list ends an entry's (0x0048E7F6,
// 0x0048E836). Port: FirstEntry(changes), FirstExtra(entry), Item(node), Next(node), ListScriptPresence(list).
template <class Port>
bool MayRunItemScript(Port& port, Handle changes) {
	for (Handle node = port.FirstEntry(changes); node != 0; node = port.Next(node)) {
		const Handle entry = port.Item(node);
		if (entry == 0) {
			break;
		}
		for (Handle extra = port.FirstExtra(entry); extra != 0; extra = port.Next(extra)) {
			const Handle list = port.Item(extra);
			if (list == 0) {
				break;
			}
			if ((port.ListScriptPresence(list) & kScriptBit) != 0) {
				return true;
			}
		}
	}
	return false;
}

// What the route does with one call of InventoryChanges::RunScripts.
enum class InventoryPath : std::uint8_t {
	Original,  // the original call, the kept writes made before it
	Keep,      // nothing run; the temporary reference's writes kept for later
};

struct InventoryFacts {
	bool on = false;             // the route's inventory part
	bool inWalk = false;         // inside a walk of the route (it makes the kept writes at its end)
	bool refNull = false;        // the original returns 0 before anything
	bool cellNull = false;       // the reference has no cell: the original returns 0 after its counts
	bool tempPlain = false;      // the temporary reference is of the plain class (its SetParentCell 0x004D8AA0 read)
	bool refHasScript = false;   // the reference's own script runs right after this call
	bool mayRun = false;         // MayRunItemScript
};

constexpr InventoryPath PathOf(const InventoryFacts& f) {
	return f.on && f.inWalk && !f.refNull && !f.cellNull && f.tempPlain && !f.refHasScript && !f.mayRun ? InventoryPath::Keep
	                                                                                                     : InventoryPath::Original;
}

// The temporary reference's kept writes: the last inert call's cell and position.
struct TempWrites {
	bool kept = false;
	Handle cell = 0;
	std::uint32_t position[3] = {};  // the three dwords as stored, not as numbers
	std::uint32_t keptCalls = 0;     // the calls the kept writes stand for (a count for the summary)

	constexpr void Keep(Handle cell_, const std::uint32_t position_[3]) {
		kept = true;
		cell = cell_;
		position[0] = position_[0];
		position[1] = position_[1];
		position[2] = position_[2];
		++keptCalls;
	}
};

// Makes the kept writes, if any: the four calls an inert original call makes on the temporary reference. Port:
// SetParentCell(cell), SetLocation(position), ClearBase(). True when writes were made.
template <class Port>
bool Flush(Port& port, TempWrites& writes) {
	if (!writes.kept) {
		return false;
	}
	writes.kept = false;
	port.SetParentCell(writes.cell);
	port.SetLocation(writes.position);
	port.SetParentCell(0);
	port.ClearBase();
	return true;
}

// ---- The summary ------------------------------------------------------------------

struct Counts {
	std::uint64_t frames = 0;
	std::uint64_t walks = 0;
	std::uint64_t references = 0;
	std::uint64_t inert = 0;
	std::uint64_t run = 0;                 // RunScript calls made
	std::uint64_t inventoryCalls = 0;      // InventoryChanges::RunScripts calls reaching the route
	std::uint64_t inventoryKept = 0;       // of them not made (their writes kept)
	std::uint64_t flushes = 0;             // times kept writes were made
	// The verify mode's: the original runs everything, each prediction is checked.
	std::uint64_t inertChecked = 0;        // inert references the original visited
	std::uint64_t inertMismatches = 0;     // ... whose visit ran a script, returned true or changed the reference
	std::uint64_t inventoryChecked = 0;    // inventory calls predicted to run nothing
	std::uint64_t inventoryMismatches = 0; // ... that ran a script, returned true or left the temporary reference otherwise
	std::uint64_t scriptRuns = 0;          // Script::Run entries (the verify mode counts them)
};

// The counts since `last`: the totals only grow (the main thread writes them, the summary's thread reads).
constexpr Counts Window(const Counts& now, const Counts& last) {
	Counts w;
	w.frames = now.frames - last.frames;
	w.walks = now.walks - last.walks;
	w.references = now.references - last.references;
	w.inert = now.inert - last.inert;
	w.run = now.run - last.run;
	w.inventoryCalls = now.inventoryCalls - last.inventoryCalls;
	w.inventoryKept = now.inventoryKept - last.inventoryKept;
	w.flushes = now.flushes - last.flushes;
	w.inertChecked = now.inertChecked - last.inertChecked;
	w.inertMismatches = now.inertMismatches - last.inertMismatches;
	w.inventoryChecked = now.inventoryChecked - last.inventoryChecked;
	w.inventoryMismatches = now.inventoryMismatches - last.inventoryMismatches;
	w.scriptRuns = now.scriptRuns - last.scriptRuns;
	return w;
}

// "Route: cell scripts (on) - ..." a window's line; per frame where a frame count is known.
inline int FormatSummary(const Counts& c, Mode mode, bool inventoryPart, char* out, std::size_t capacity) {
	const double frames = c.frames != 0 ? static_cast<double>(c.frames) : 1.0;
	const double share = c.references != 0 ? 100.0 * static_cast<double>(c.inert) / static_cast<double>(c.references) : 0.0;
	if (mode == Mode::Verify) {
		return std::snprintf(out, capacity,
		                     "Route: cell scripts (verify) - %llu frames, a frame %.1f walks, %.0f references, %.0f of them inert (%.0f %%), "
		                     "%.0f RunScript calls, %.1f scripts run; %llu inert visits checked, %llu MISMATCHES; %llu of %llu inventory calls "
		                     "predicted to run nothing, %llu MISMATCHES",
		                     static_cast<unsigned long long>(c.frames), static_cast<double>(c.walks) / frames,
		                     static_cast<double>(c.references) / frames, static_cast<double>(c.inert) / frames, share,
		                     static_cast<double>(c.run) / frames, static_cast<double>(c.scriptRuns) / frames,
		                     static_cast<unsigned long long>(c.inertChecked), static_cast<unsigned long long>(c.inertMismatches),
		                     static_cast<unsigned long long>(c.inventoryChecked), static_cast<unsigned long long>(c.inventoryCalls),
		                     static_cast<unsigned long long>(c.inventoryMismatches));
	}
	return std::snprintf(out, capacity,
	                     "Route: cell scripts (on%s) - %llu frames, a frame %.1f walks, %.0f references, %.0f of them inert and left out (%.0f %%), "
	                     "%.0f RunScript calls; %.0f inventory calls, %.0f of them not made, their writes of the temporary reference made %.1f times",
	                     inventoryPart ? "" : ", the inventory's part off", static_cast<unsigned long long>(c.frames),
	                     static_cast<double>(c.walks) / frames, static_cast<double>(c.references) / frames, static_cast<double>(c.inert) / frames,
	                     share, static_cast<double>(c.run) / frames, static_cast<double>(c.inventoryCalls) / frames,
	                     static_cast<double>(c.inventoryKept) / frames, static_cast<double>(c.flushes) / frames);
}

}  // namespace obng::engine::world::cell_scripts
