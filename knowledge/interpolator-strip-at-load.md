# The interpolator strip at a load (and a death)

Found 2026-12-04 through a crash in OBVR (its spell orb), read in the EXE and
tes4decomp, reproduced and confirmed in the game (Windows harness,
OBVR `tools/hand-scripts/crash-fire-load.txt`).

## What the engine does (read)

- On a save's load `PlayerCharacter::Revert` 0x0066CF80 (flag 0x2000000) calls
  `Animation::Revert` 0x00473AA0 on the first-person animation data
  (PlayerCharacter +0x5CC). It calls `Animation::ClearControllersInterpolators`
  0x00473120 on the first-person root, which walks the tree (recursing through
  its own entry, the call at 0x004731D8) and calls `SetInterpolator(0, 0)`
  (vtable +0x84, 0x006CE210, which releases the old interpolator) on every
  NiSingleInterpController under that root.
- Afterwards the engine binds again only its own sequences (`ReloadTargets`).
- `TESObjectREFR::ClearInterpolators` 0x004DC550 strips a root the same way at a
  death (from `Actor::Update` and `HighProcess::FinishDying`).
- A NiControllerSequence's interp array item keeps a raw `m_pkBlendInterp`
  (no reference). A model with its own NiControllerManager and an active
  sequence that hangs under a stripped root keeps pointers to freed
  NiBlendFloat/BoolInterpolators (0x34-byte pool); its next update
  (`SetInterpsWeightAndTime` 0x006C6DC0) writes into the reused blocks - the
  access violation at 0x006C6E0E.

## Measured in the game (2026-12-04)

- OBVR's spell orb (a clone of `MagicEffects\Fireball.NIF` on the first-person
  "Bip01 L Hand", "SpecialIdle_Projectile" playing): the first load after a
  charged Flare crashed at 0x006C6E0E. EngineCrashFixes' probe
  StaleBlendInterpolator (ff7b032) logged 9 items of that sequence, each item's
  controller (NiVisController, NiPSys*Ctlr) holding interpolator 0 - the strip.
- With the orb let go before the strip (OBVR a3e9c01e, a detour at 0x00473120's
  entry): six loads, three with the charge held, no crash, no probe line.

## What a modern engine does instead (derived)

Animation bindings are owned handles, not raw pointers: a blend node's inputs
are reference counted or generation checked, and a reset of a skeleton's
bindings unbinds every player of that skeleton (or the players hold the
skeleton's binding table, which the reset invalidates). Nothing can outlive
the data it drives.

## For anyone hanging models in the player's skeleton

Anything with an active sequence of its own under the first-person root (or an
actor's root at its death) must be let go before 0x00473120 runs, or rebound
after it. Clones of NIFs are fine on their own: `NiObject::Clone` gives the copy
its own blend interpolators (read: `NiSingleInterpController::CopyMembers`,
`NiControllerSequence::ProcessClone`); the strip is what frees them.

## A horse's items in its rider's blend array (read 2026-12-07; OblivionPerfFix's item 12)

- `NiControllerSequence::StoreTargets` 0x006C9590 binds only items whose `m_pkBlendInterp` (+8) is null
  (cmp at 0x006C96B3). On a model whose palette has "Bip01" and "Bip02" (a horse with its rider) it ends with
  `RebindMultiTargetTransformInterpolators` 0x006C6910 (its one caller 0x006C9B8F) on Bip01's parent: an item whose
  target is one of that node's `NiMultiTargetTransformController`'s targets gets item +8 = the controller's array
  (+0x3C) + index * 0x30 (0x006C6A2A - 0x006C6A3F), and the controller's reference is released at 0x006C69F7 [read].
  The item holds nothing of the controller [read].
- The array is freed by the controller's destructor 0x006CF940 (delete[] at 0x006CF97D) and by
  `ClearInterpolators` 0x006CFF00 (delete[] and a new array), whose one caller is
  `Animation::ClearControllersInterpolators` 0x00473120 at 0x0047319A - the strip above, when it meets a
  multi-target controller [read]. 0x00473120 is called from `Animation::Revert` (0x00473BCD, a load),
  `TESObjectREFR::ClearInterpolators` (0x004DC590, a death) and `PlayerCharacter::CloneInventory3D` (0x00668E5E)
  [read]. Neither free looks at the sequences pointing in, so a rider's skeleton stripped (a load, the rider's death
  in the saddle) or torn down while the horse's sequences hold its blend interpolators leaves those items on freed
  memory; `SetInterpsWeightAndTime` writes through them (0x006C6E0E) [derived]. Not seen in a run yet.
- OBNG's `[Fix] RiderBlend` (default off; 1 logs, 2 unbinds) keeps every sequence 0x006C6910 rebinds until its
  destructor 0x006CA7C0, and at the entry of 0x006CF940 and 0x006CFF00 sets the kept items still pointing into the
  array to null - the state StoreTargets binds again. A clone of such a sequence (`ProcessClone` copies the pointer
  when the clone map lacks its target) is not covered [unverified whether it occurs].
