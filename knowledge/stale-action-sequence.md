# A high process keeps its action's sequence after its animations are freed

Found 2026-11-26 by an OBVR session (a read-only analysis of a crash in the
tester's Windows run, 14:44, OBVR.log and CrashLogger.log copied to
OBVR/artifacts/win-run-2026-11-26/). Oblivion.exe 1.2.0416. Nothing here was
run; every claim is from the static code [R], derived from it [D], or guessed
[G].

## The crash

- [R] EXCEPTION_ACCESS_VIOLATION reading 0x251ADA1C at 0x005F4406. 0x005F43E0
  is the actor's per-frame cast check, Character vtable +0x2E4, called from
  UpdateVitals 0x005FAAE0 (vtable +0x368).
- [R] It asks the NPC's active spell (caster +0x30 -> process +0x2A8 ->
  HighProcess+0x144, non-null: a conjurer with a spell chosen), then the
  current action's sequence through process +0x2D4 (0x00628210, still in edx at
  the crash) = HighProcess+0x1F8, then that sequence's anim group at +0x68:
  eax 0x251AD9B4 + 0x68 = 0x251ADA1C, the faulting read. The bad pointer is
  HighProcess+0x1F8, a BSAnimGroupSequence.
- [R] Stack: 0x006701B0 -> PlayerCharacter::ChangeCellAndPosition (return
  0x0066EC2B) -> cell change 0x004455E0 -> post-load pass 0x00678750 (walks
  the high list, 0x00B3BD00+0x68) -> UpdateVitals -> the cast check. Only
  Oblivion.exe and the NVIDIA driver on the stack.
- [R] The actor: 140045D6, DLCTomeConjurerREF (DLCSpellTomes.esp, base
  140040EE), package DLCSpellTomesFindPlayer - it follows the player anywhere.
  The target cell CheydinhalCastleDungeon (the jail). [G] An arrest and the
  jail transfer: the dialogue went straight into the load.

## How the pointer goes stale [D]

- [R] +0x1F8 is written by SetCurrentAction 0x00628220 (process +0x2D8, called
  only from Actor::SetAnimAction 0x005EFFD0), the engine's reset at 0x005F8523
  (-1, NULL), the constructor and the process load (0x0063F378).
- [R] MiddleHighProcess::SetAnimData 0x0064FFF0 deletes the old ActorAnimData
  (destructor 0x00475B60 releases its controller manager and its sequences)
  and never resets +0x1F4/+0x1F8. Callers: TESObjectREFR::SetAnimData
  0x004D83F8 and the 3D unload 0x004E123D (SetAnimData(0)).
- [D] So an actor whose animations are dropped or rebuilt in the middle of an
  action keeps a pointer to a freed sequence until its next SetAnimAction. A
  sequence is 0x6C bytes (allocated at 0x00474355, "Default Pool 108" created
  at 0x0040E581); the bad pointer's page offset 0x9B4 = 23 x 0x6C fits that
  pool (12-, 36- and 92-byte pools fit too). [R, frame-clock and pool notes]
  pages emptied are decommitted at the purge (0x00402640): a stale read faults
  only once its page is empty and purged, else it reads leftovers - rare.
- Not known: when the conjurer's animation data was freed (the 3D unload of
  the transfer, or a rebuild before), and which purge decommitted the page
  (the one at 0x0044567F in the cell change runs only under a condition).

## Not OBVR, not OBNG [R]

- OBVR writes nothing at process +0x1F4/+0x1F8, calls neither setter, unloads
  no NPC 3D; none of its engine addresses lie in the crashing functions.
- OBNG's actor routes (the far-actor throttle 0x00603CA0, the animation-setup
  routes) free no sequence and touch no +0x1F8; PoolPageRelease skips the
  decommit only at the two grid-move crossings.
- No fix in EngineBugFixes 2.22, Modern Engine Fixes 29, AveSithis, BA, GP; no
  community report of 0x005F4406 found (Exa, DeepWiki xOBSE).

## A fix, if a probe confirms it

- Cheapest proof: a log-only probe on 0x0064FFF0 - when a HighProcess's
  animation data changes while +0x1F8 is non-zero, log the actor, old and new
  data and +0x1F8; a harness scenario with a hostile caster mid-cast, then
  GoToJail or a coc into an interior.
- The fix at the writer: on SetAnimData with old != new, for a real
  HighProcess only (vtable 0x00A71814; MiddleHighProcess has no +0x1F4/+0x1F8),
  reset the action to (-1, NULL) as 0x005F8523 does. Trap: while a save
  loads, +0x1F8 holds index + 5 (written 0x0063F378, resolved 0x00458FFC) -
  leave values below 0x10000 alone. One entry detour (7 known bytes, nothing
  relative). A guard at the crash site instead would be a workaround: about
  eleven readers of the sequence getter.
