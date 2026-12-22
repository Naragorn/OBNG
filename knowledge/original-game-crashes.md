# Crashes of the original game (OBNG not loaded)

Status: knowledge, started 2026-12-06. Crashes seen in runs without OBNG.dll (the "alone" side of a comparison,
tools/measure-fight.sh ALONE=1), so that a crash with OBNG at the same place is not taken for OBNG's at once.

Marks: **read** (seen in the binary or the decomp, with the address), **measured** (seen in a run, with the run),
**derived**, **unverified**.

## HighProcess::RunDetection 0x006411E0, reading 0x3B0 (measured once)

- Run `artifacts/shadow/obng-release-film-harbour-alone/20261206-141631` (OBVR alone, no OBNG; Windows mod list
  without the Walkers DLL, save OBNGAnvilHarbourNadi with its inventory emptied by `player.removeallitems`, the time
  stopped): `access violation reading 000003B0 at Oblivion.exe+242793` (0x00642793), thread 436, in the film's run
  along Anvil's quay at full stick, the player's character controller just "in the air" (OBVR.log "Kick: ... state 2").
  [measured]
- 0x00642793 is RunDetection +0x15B3 (tes4decomp's markers, `tools/re/tes4decomp-symbols.py --lookup`) [read]; on the
  stack LowProcess::GetActorValue +0x8E (0x006433CE) and g_processManager (0x00B3BD00) [read]. ecx and edi hold
  620C8420, an actor the run's dismemberment lines name as an NPC near the player [measured]. edx is 0 [measured].
- The same film with OBNG (20261206-141830) and the same film alone again (round 3) ran clean [measured]; the probe
  of the same save (obng-harbour-walk-probe/20261206-135410) ran at full stick without a crash [measured].
- What is null at +0x3B0 and whether the emptied inventory or the player's fall matters: unverified.

## Pointers the game leaves on freed memory (read; OblivionPerfFix's items 9 - 11)

Read 2026-12-07 in the original's instructions (llvm-objdump) and tes4decomp-public; none of these cases was seen in a
1.2.416 run yet. OBNG's `[Fix] TrapListener`, `HorseFade` and `InventoryScriptWalk` (mode 1 logs, mode 2 mends; all
default off) are built on this; `plugin/src/<Name>Logic.h` has the full reading.

- **Trap listeners.** One `TESTrapListener` per Havok world, made only by 0x00536E10 (called from
  `TESObjectCELL::InitHavok` 0x004D4B4F and `CreateWorld` 0x004D5197) and ended only by 0x00537480 (its vtable
  0x00A56350 is written at 0x00536E23 and 0x005374AA and nowhere else) [read]. +0x18 the trap nodes (+0x04 next,
  +0x0C the trap's reference, +0x10 the target nodes, each +0x04 next, +0x0C the actor) [read: 0x005374F0, 0x00536D30].
  `Update` 0x00537630 calls `Actor::DoTrap` 0x005ECCD0 through each target's raw pointer, and DoTrap reads the trap
  reference's script [read]. `CleanUpTraps` 0x004E1F80 reaches only the listener of the reference's parent cell's
  world, and `~TESObjectREFR` 0x004E2920 / `~MobileObject` 0x00659F90 call it only without the temporary flag 0x4000
  (`~MobileObject` also not while the data handler clears) [read]. A reference destroyed while listed elsewhere stays
  listed as a freed pointer [derived].
- **The horse fade pointer.** `pHorseAlpha` 0x00B3BB00: set at 0x0065F53D / 0x0065F5A9 in `UpdateChaseCamera`
  0x0065F080, cleared at 0x0065F61B and 0x0066BA71 only; after a dismount the chase camera calls `Actor::UpdateAlpha`
  0x005EE1B0 through it (0x0065F5CC - 0x0065F607) until the fade is back at 1 [read]. Nothing clears it when the horse
  is freed; a horse destroyed in that window, or while first person keeps the fade waiting, leaves it dangling
  [derived].
- **The inventory's item script walk.** `InventoryChanges::RunScripts` 0x0048E740 keeps the outer node ([esp+1Ch]),
  the stack (ebp) and the inner node ([esp+20h]) across `Script::Run` (the call at 0x0048E89B); it recounts the stacks
  and, with the count unchanged, follows the kept pointers (0x0048E8CE, 0x0048E918, 0x0048E95C) [read].
  `BSSimpleList::Remove` 0x0065C620 frees node 2 when the head's item is removed (it copies node 2 into the head,
  0x0065C65A - 0x0065C665) [read]. A script removing one stack and adding another keeps the count and leaves the walk
  on freed memory [derived].
- **The editor-ID map.** `TESForm::allFormsByEditorID` 0x00B06164 keeps the key pointers it is given (copy = false);
  the data load inserts the pointer each form's `GetFormEditorID` (vtable +0xD4) returns (0x0044F2B0 - 0x0044F2D9)
  [read]. Whether a key can dangle in 1.2.416 is unverified; `[Probe] EditorIdKeys=1` compares every key with its
  form now.
- **What a modern engine does instead [derived].** Weak or generation-checked handles for every cross-object pointer
  (an actor in a trap list, the faded horse, a list position held across a script call), or an owner that unregisters
  the object from every index at its destruction - which is what the fixes do by hand.

## An actor list walked while the loading thread frees its next node (0x0067425E, 0x005E1DD9, 0x00673C6E; 2026-12-22)

At a cell change while travelling. Forced in a test build it crashes without OBNG at 0x00673C6E [measured]. Mechanism:
[threads](threading.md#the-loading-thread-changes-the-actor-lists-while-the-main-thread-walks-them-2026-12-22). Fixed by
EngineCrashFixes' `ProcessListWalk`.
