# The ragdoll blend: animation and Havok per bone

Found by OBVR, 2026-12-10 (docs/physical-combat-spec.md, "The living as bodies").

## Read in the EXE (1.2.0.416; tes4decomp-public BSHavok/)

- Every bone of `skeleton.nif` that has a Havok body carries a `bhkBlendCollisionObject`
  (vtable 0x00A9643C; `bhkBlendCollisionObjectAddRotation` 0x00A96384) at the node's +0xA8, with
  `fHeirGain` +0x14 and `fVelGain` +0x18.
- `hktoNiTransform` 0x0088F3D0: heir 1 - the body keyframed to the animated bone; heir 0 - the body
  dynamic, the bone drawn where the body is (velocity gain 0, or the BLENDPOS flag); between - the bone
  keeps its animated position, its rotation slerped towards the body's by the heir, and the body is
  driven to that pose by `ApplyKeyframe` scaled by the velocity gain (a spring that overshoots).
- `bhkBlendController` (NiTimeController on the bone) animates the gains: `DoKnockDown` 0x008AB440
  (to 0 over 0.25 s), `DoGetUpRecursive` 0x008AB240 (back to 1), `DoHit` 0x008AB040 (the hit
  reaction: to `pHitBlendA` - 0.2/0.9 spine, 0.4/0.9 arms - in 0.15 s and back by 0.5 s).
- A standing actor's bone bodies are not in the world; `bhkWorld::AdjustForceAddCount` 0x0088CE30
  (cdecl: object, increment, recurse, force) counts a tree's bodies in and out.

## Measured in the game (OBVR harness, Linux, stand-in runtime)

- Counted in: the bodies keyframed (motion type 6) at their bones. One arm's gains to 0: its bodies
  dynamic (type 4) the next frame, hanging from the shoulder while the rest animates; gains back to 1 and
  counted out: keyframed and gone from the world again. No crash with the AI frozen or running
  (limb-probe.txt, limb-probe-alive.txt).
- So `DoHit`'s partial gains on a standing actor move nothing physical in vanilla: its bodies are not in
  the world (derived from the read and the measurement; not watched in vanilla).

## The weapon body and the water listener (2026-12-30, OBVR)

- `Actor::SetHavokWeapon` (0x005EF9B0): with a weapon drawn, the "Weapon" node gets a `WeaponObject`
  (constructor 0x0053A130, vtable 0x00A565D4), a keyframed capsule hinged to the right hand. Switched
  off it only sets the node's collision object to null (call at 0x005EFABF); the body leaves the world
  only because its destructor runs (`bhkSerializable::SethkObject` removes it).
- A cell with water adds a `TESWaterListener` to its `bhkWorld` (`TESObjectCELL`, `HasWater()`), and a
  `bhkEntityListener` keeps an `NiPointer` to every body added. So in a wet cell a weapon body in the
  world outlives its node: ownerless, keyframed, still hinged to the hand (read, and measured: 4 of 15
  corpses hung from it; 0 left over in a dry cell).
- Vanilla never meets it with the living, whose weapon body is not in the world. Anything that counts
  a living actor's tree in (0x0088CE30) does. Take the body out (`bhkRigidBody` vtable +0x60) before
  the reference goes. OBVR docs/verification/hanging-corpses.md.
- A modern engine ties a body's life in the world to its owner, and listeners hold weak references.

## Havok's motors are in the shipped EXE (read 2026-12-14, OBVR)

- `strings` on Oblivion.exe 1.2.0.416 (Steam) finds the class names `hkPoweredRagdollConstraintData`,
  `HK_CONSTRAINT_TYPE_POWEREDRAGDOLL`, `hkPositionConstraintMotor`, `hkVelocityConstraintMotor`,
  `hkSpringDamperConstraintMotor`; rea-all 0x00A13DC0 registers `hkPoweredRagdollConstraintData`
  (`_DAT_00BA84FC`). Not found: `hkLimitedForceConstraintMotor`, `hkbRagdollDriver` (Havok Behavior is
  later), `hkRagdollInstance`.
- Derived, unverified: a powered ragdoll (per-joint motors toward the animated pose) could be built from
  the engine's own Havok without a newer SDK; that the motor solver code is linked and working, not just
  its class registration, is not checked. skeleton.nif's constraints are plain ragdoll constraints, so
  motors would be added at run time.

## What a modern engine does instead

- Powered ragdolls with per-bone motor strength blended against the animation (Unreal's physical
  animation component, Euphoria, Havok's `hkbRagdollDriver` in Skyrim's Havok 2010 that PLANCK uses);
  the bodies stay in the world for everyone near and contact drives the blend. Oblivion's blend has the
  same two knobs per bone but only one consumer path at a time and no motors.
