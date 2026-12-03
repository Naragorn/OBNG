# The cells' script pass: what the game visits every frame, and what of it does nothing

Every frame the game walks every reference of every attached cell to run its scripts. This file holds what the walk
does call by call, which visits can do nothing, and OBNG's route for it (`[Route] CellScripts`,
plugin/src/CellScripts.cpp, src/engine/world/CellScriptsLogic.h). Marks as in AGENTS.md: read, measured, derived,
unverified. Names are tes4decomp-public's (OR PDB names), addresses 1.2.0416's; every offset the route uses was read
in the instructions with objdump (2026-12-03).

## The walk (read)

- **Read.** `TES::RunScripts` 0x004402F0 calls `TESObjectCELL::RunScripts` 0x004CB8C0 with the arguments (0, 0) at
  two sites: 0x00440347 for an interior and 0x004403E4 for each attached cell of the exterior grid.
- **Read.** `TESObjectCELL::RunScripts` (thiscall cell; a1, a2; `ret 8`; 0x004CB8C0 - 0x004CB972): enters the object
  lock 0x00B35C80 for the cell (0x00496EA0), reads the player's cell (`[[0x00B333C4]+0x40]`), walks the list at cell
  `+0x48` (a node: the item at `+0`, the next node at `+4`, read before the visit; a null item passed over). With
  a1 == 0 a reference is visited only with 3D (vtable `+0x154`) or the disabled flag (form flags bit 11). The visit:
  `IsActor` (vtable `+0x190`, its result unused with a2 == 0), then `TESObjectREFR::RunScript` 0x004D7190 (the call at
  0x004CB933). A true result ends the walk with 1; otherwise the player's cell is read again, and a change ends the
  walk with 1. The lock is left through 0x00496F50.
- **Read.** `TESObjectREFR::RunScript` (0x004D7190 - 0x004D7234): a deleted reference (flags bit 5) returns 0 at once.
  The base (vtable `+0x170`) and its type (byte `+4`): for 0x17, 0x23 and 0x24 (container, NPC, creature) with a
  container the inventory's scripts run - `InventoryChanges::RunScripts` 0x0048E740, the call at 0x004D71DC. Then the
  reference's own script: `GetScript` 0x0041E900 on the extra list (`+0x44`) and `Script::Run` 0x004FBE00.
- **Read.** `BaseExtraList::GetExtraData` 0x0041E210 tests the type's presence bit first (list `+0x08`, byte
  `type >> 3`, bit `type & 7`) and returns 0 without a lock when it is clear. ExtraScript is type 0x12: byte 2,
  mask 0x04 - for a reference the byte at `+0x4E`.
- **Read.** The plain reference class's vtable 0x00A46C44: `+0x154` is 0x00422DE0 (`mov eax,[ecx+0x3C]; ret`), `+0x190`
  is 0x0069D990 (`xor al,al; ret`), `+0x170` is 0x004D9B40 (`mov eax,[ecx+0x1C]; ret`), `+0x194` is 0x004D8AA0
  (SetParentCell).

## The inventory's scripts (read)

- **Read.** `InventoryChanges::RunScripts` (thiscall changes; ref; `ret 4`; 0x0048E740 - 0x0048E999): a null
  reference returns 0. It counts the entry list twice, returns 0 for a reference without a cell, and then sets up the
  temporary reference T (`[0x00B34428]`) that item scripts run on: `T->SetParentCell(cell)` (vtable `+0x194`; a change
  note 4 through vtable `+0x40` when the cell differs from T's) and `SetLocationOnReference` 0x004D8A30 (the
  position's three dwords to T `+0x2C`, and a change note 4 always). The entry loop runs only items whose extra list
  holds a script (and whose script has form flags bit 3 and type 0x0D). At the end `T->SetParentCell(0)` and T's base
  (`+0x1C`) is cleared (0x006C5420).
- **Derived** (from the above). With no scripted item a call leaves T with the reference's position, cell 0 and
  base 0, and has made the change note 4 (the note only ORs a flag into the form's entry). After several such calls T
  is as the last one leaves it. So a run of such calls can be replaced by the last one's four writes, made before the
  next script that could look at T.

## What does nothing (derived, then checked)

- **Derived.** A reference of the plain class that is deleted, or whose base is no inventory type and whose script
  bit is clear, is visited for nothing: both virtual calls are the load and the constant above, RunScript returns 0
  without a write, and no code ran that could move the player.
- **Checked against the game's own code** (tests/CellScriptsOracleTest.cpp, the EXE mapped): see the results below.

## The route

`[Route] CellScripts=2` patches the two call sites in TES::RunScripts and the inventory's call in RunScript. Its walk
is the original's sequence without the inert references; an inventory call without a scripted item is not made
inside that walk, and its writes of T are made once - before an original inventory call, before a reference's own
script, and at each cell's end. Every case the route does not know (another class of reference or of T, a reference
without a cell, a call from outside the walk) goes to the original. `=1` verifies in the game: the original's
sequence runs, and every reference and inventory the route would leave out is checked for having run no script,
returned false and left T as the kept writes would.

## Results

- **Measured, against the game's own code** (tests/CellScriptsOracleTest.cpp, 2026-12-03, the EXE mapped into the
  test): the real RunScript on 19 863 random inert references returns 0, writes nothing to the reference and notes no
  change; the real InventoryChanges::RunScripts on 5 000 runs of one to four inventories without a scripted item
  leaves the temporary reference byte for byte as the kept writes do; the route's walk against the real
  TESObjectCELL::RunScripts on 20 000 random cells (9 179 of them ended by a script) makes the same RunScript calls
  in the same order but for the inert references' (22 201 left out) and returns the same.
- **Measured in the game** (2026-12-03, run obng-verify-cell-scripts/20261203-170204, `CellScripts=1`, the harbour and
  five interiors): 20 431 870 inert visits and 2 749 423 inventory calls predicted to run nothing, 0 mismatches.
  The harbour: 25 walks a frame, 4 650 references, 85 % inert, about 610 inventory calls of which 92 % run nothing,
  465 scripts run.
- **No gain** (measured, A B A B in the harbour, docs/decomp-audit-2026-12-03.md "Block 3"): TES::RunScripts 336 and
  371 us a frame without the route, 347 and 346 us with it. The visits it leaves out cost little (RunScript's own
  cycles 0.21 % of the game thread, the cell walk's 0.33 %, the inventory walk's 0.96 %, perf of run 163241), and
  the route reads the same fields to know that a visit does nothing (derived). The pass's time is in the scripts
  that run. The route stays off.
