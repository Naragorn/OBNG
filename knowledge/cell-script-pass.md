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

## Full-rate animation lookahead on Deck, 2026-12-28

**Read.** In Steam 1.2.0416, TESObjectCELL::RunAnimations at 0x004CCC50
enters the object lock before the two loads at 0x004CCC70, using the
list at cell +0x48. It calls through +0x190 and +0x160 and loops
back to those loads. Source names and traversal checked against
TESObjectCELL.cpp. For a plain TESObjectREFR (vtable 0x00A46C44
from the constructor at 0x004D9AA6 and xOBSE EventManager.cpp), the
shipped slots at 0x00A46D98 and 0x00A46DA4 point to the 3D getter
0x00422DE0 and UpdateAnimation 0x004E3F30, also in TESObjectREFR.cpp.
0x004E3F72 uses +0x154. The subsequent path from 0x004E3F87 reads
the child count at +0xB6, array through +0xB0 and first child's
controller at +0x0C.

**Derived.** Class A, 038778e. [CellAnimPrefetch](../plugin/src/CellListAhead.cpp)
warms blocks of 16 while leaving every game and mod callback in
the original loop. Only the two loads and test at 0x004CCC70 move.
Both loads still execute after the hints. The predicted next block
is compared with the live place and never dereferenced. Re-entry
or editing the list between visits can change the next hint. The
route assumes the locked list and plain objects are readable through
each block with no intervening callback. It checks the loop and the
two methods at installation, both slots again per block and the
vtable before following the 3D pointer. Non-plain references still
get their original calls. Missing key or zero leaves the code alone.
Mode 1 compares the live head pair across the hints. Mode 2 enables
the route. A reduced ReferenceAnimEvery refuses either mode.

**Measured.** Exclusive parallel flat harness as for the
[market](menu-open.md#market-return-with-a-full-rate-desktop-profile-on-deck-2026-12-28),
[fixed forest](../tools/hand-scripts/obng-woods-flat.txt) 84502cb655b32d46,
OBVRHarness, noon, 1280 × 800, no VSync, layers on, full-rate B,
DLL cf9ed71009f3fd85, diagnostic INI 01d493f57bc5c076 with one-second
summaries. The desktop runs finished and failed only the harness's
three missing VR display lines. Mode 1, 230703-slot1, compared
3,409,675 block heads with zero differences. It compared the actual
reference and next link without invoking a controller twice.
**Unverified.** This does not cover arbitrary third-party patches
or every callback's internal side effects.

**Measured.** Mode 2 with CellAnimPrefetchAlternate=1, 230930-slot1.
Both modes kept the stub. Compare using [pairs.py](../tools/bench/frames/pairs.py)
from ea0591f with forest:finish, CellAnimPrefetch, anim, seven seconds
settling (earlier summaries included a two-second gap) and 50 ms
extra guard on the frame trace. All 62 complete one-second windows
had zero combatants. Inclusive times in ms per 0x00440400 call,
then the mean frame interval. SE describes the 31 pair differences.

| Work | Off | On | Difference | SE | Pairs lower |
|---|---:|---:|---:|---:|---:|
| 0x004CCC50 | 1.0712 | 0.5635 | −0.5077 | 0.0036 | 31 |
| 0x00440400 including 0x004CCC50 | 1.0756 | 0.5683 | −0.5074 | 0.0037 | 31 |
| Scripts 0x004402F0 | 0.3650 | 0.4032 | +0.0381 | 0.0020 | 0 |
| Cell animations 0x004424D0 | 0.8984 | 0.9367 | +0.0383 | 0.0029 | 0 |
| Nodes 0x004D4970 within the preceding row | 0.8682 | 0.9042 | +0.0361 | 0.0028 | 0 |
| Process lists 0x00678510 | 0.6763 | 0.7034 | +0.0271 | 0.0026 | 1 |
| Scene 0x0070C0B0 | 3.2346 | 3.2525 | +0.0178 | 0.0099 | 15 |
| Frame | 7.9124 | 7.5532 | −0.3592 | 0.0200 | 31 |

**Measured.** Pooling frames instead of windows gave 3,696 off
at 7.912 / 8.706 / 11.204 / 16.384 ms and 3,875 on at
7.553 / 8.617 / 11.093 / 15.371 ms (mean / p95 / p99 / worst).
Neither missed 60 Hz. **Derived.** Some of the local benefit is
lost elsewhere in the step. The 47% reduction in the reference
walk alone would overstate what the player sees.

### Separate runs without the function timers

**Measured.** Same scene, 038778e DLL, B INI a41094df7af7635d
and CellAnimPrefetchAlternate=0. Forest to finish, omit the first
three seconds once. The control had no OBNG. The four subsequent
runs vary just CellAnimPrefetch. Each run was exclusive with the
same desktop observer. All finished at the requested back buffer size
with the same missing headset diagnostics and zero combatants.
Times are ms, misses above 1/60 s.

| Slot 1 | Setting | Frames | Mean | p95 | p99 | Worst | Misses | Swap | Outside Swap |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 232804 | Original | 8,142 | 8.228 | 9.356 | 11.710 | 23.676 | 9 | 4.436 | 3.791 |
| 233022 | Off | 8,551 | 7.834 | 8.768 | 11.108 | 15.701 | 0 | 4.310 | 3.524 |
| 233235 | On | 8,976 | 7.463 | 8.342 | 10.486 | 15.897 | 0 | 4.294 | 3.169 |
| 233448 | On | 8,909 | 7.519 | 8.496 | 10.661 | 20.568 | 3 | 4.320 | 3.199 |
| 233703 | Off | 8,637 | 7.755 | 8.724 | 10.791 | 17.034 | 1 | 4.304 | 3.451 |
| Pooled | Off | 17,188 | 7.795 | 8.748 | 10.915 | 17.034 | 1 | 4.307 | 3.487 |
| Pooled | On | 17,885 | 7.491 | 8.440 | 10.604 | 20.568 | 3 | 4.307 | 3.184 |

**Measured.** In the second on run the three intervals over budget
spent 17.254, 15.631 and 13.952 ms in Swap and 3.315, 3.755 and
3.338 outside. **Derived.** Mean time fell 0.304 ms (3.9%, 128.29
to 133.50 FPS) with lower p95 and p99 in both orders. Worst and
miss count went up. The time split alone cannot attribute a stall
to a driver or GPU. Keep this option for full-rate measurements.
The player example's slower ReferenceAnimEvery remains incompatible.
**Unverified.** Benefit while riding, in VR or with modded assets.

### 2026-12-28 — script-list lookahead, private experiment only

**Read.** In TESObjectCELL::RunScripts (0x004CB8C0), the linked
reference and successor at 0x004CB8F3 are adjacent, as for the cell
animation loop above. The loop can call arbitrary scripts. The test
kept the original loads, references, dispatch and list lock, and only
issued cache hints before the loads. It never reused a pointer across
a callback. Class A candidate, incompatible with either list replacement.

**Measured.** Local instrumentation on 4ee22ba, DLL 4af3807bdb85cb40.
Same exclusive desktop forest and missing-headset-only harness failure
as above. In 20261228-234417-slot1, 3,523,129 block heads checked,
zero changed across a hint. This checks only the list inputs.
The first timing attempt at 234844 stopped with status 143 and was
discarded. The complete retry 235007 kept CellAnimPrefetch=2 and
alternated script hints each second. With the same frame reader and
guards as above, 30 adjacent pairs, one trailing period discarded,
0–3 active, none targeting the player. Equal-weight pair means in ms

| Scope | Off | On | SE of change | Lower pairs |
|---|---:|---:|---:|---:|
| Cell scripts 0x004CB8C0 | 0.2505 | 0.1757 | 0.0025 | 30 |
| All scripts 0x004402F0 | 0.4124 | 0.3386 | 0.0029 | 30 |
| Frame | 7.7381 | 7.6987 | 0.0363 | 18 |

**Measured.** Off (3,661 intervals) and on (3,678) pooled mean,
p95, p99 and worst respectively 7.732 / 8.732 / 11.076 / 14.831
and 7.690 / 8.860 / 10.824 / 15.327 ms. Neither exceeded 16.667 ms.
**Derived.** The 0.039 ms frame difference is close to its paired
standard error and the worst went up. Keep the prototype out of
the plugin. **Unverified.** Net gain without instrumentation.

### Forest position check, 2026-12-29

**Measured.** The separate desktop animation runs above all stayed
in place during their measurements. The original, A1, B1, B2, A2
positions from RoomFollow and respective grass patch counts were
-108034.8 -8505.6 7158.1 (62), -108034.9 -8509.9 7158.9 (62),
-108034.9 -8509.9 7158.9 (59), -108035.2 -8510.6 7158.7 (59) and
-108036.4 -8512.5 7158.5 (60). **Derived.** Same cell and script,
different subviews and vegetation counts. The paired in-run windows
are stronger evidence for the list traversal itself. The whole-frame
difference in the separate runs may include changes in scene cost.
See the [VR check](render-thread-hardware-profile.md#the-forest-cell-does-not-fix-a-camera-pose).
