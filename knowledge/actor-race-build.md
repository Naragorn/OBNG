# An actor's race build in its matrices (2026-12-03)

Found by OBVR while fixing NPC body parts that shrank when touched (OBVR branch
npc-shrink-1203, game/BodyGiveLogic.h `TurnedLocalRot`). Marks: **M** measured
in the game, **R** read in a file, **D** derived, **U** unverified.

## What the engine does

- **M** (OBVR harness, Linux, 2026-12-03, `probe-anguilon-*` runs, OBVR's
  bone probe): on Anguilon (0000A299, a male Wood Elf placed with
  `player.placeatme`), every bone's world rotation matrix - head, neck, both
  upper arms, forearms and hands - has the determinant 0.9025, while its world
  scale (`NiTransform` +0x30 of the world, 0x94 of the node) reads 1.0000. On
  the Imperial beggar (0001C45B, female) the same bones read 1.0000.
- **R** Oblivion.esm, RACE `DATA` at +16 (heights male/female, then weights
  male/female): Wood Elf weight 0.95 / 0.90, Nord 1.10 / 1.06, Orc 1.10 / 1.00,
  Dark Elf 0.95 / 0.90, Breton 1.00 / 0.90, Argonian 1.05 / 1.00, Redguard
  1.03 / 1.00, Khajiit 1.00 / 0.95, Altmer 1.00 / 1.00, Imperial 1.00 / 1.00.
- **D** 0.9025 = 0.95 x 0.95: the race's weight is a scale across two axes laid
  into the actor's root rotation matrix, not into the node's scale; every
  bone's world matrix (`parent.rot * local.rot`) carries it. OBVR's earlier
  finding (c22e047d, 2026-10-16) is the same for the height: an Altmer's player
  node matrix has a third column 1.10 long.
- **D** So the engine's world "rotations" of an actor are rotations times a
  non-uniform scale; their transpose is no inverse. A local derived from a
  world target with the transpose keeps the build squared: in OBVR's touch
  reaction the turned part came out 0.90 as wide on a male Wood Elf (world
  determinant 0.7351 after the write, measured) and would come out 1.21 as
  wide on a male Nord (D).
- **U** Where the engine lays the weight in (the root's matrix at the 3D's
  build or at every update) was not read in the EXE. (Read since, below.)

## Where the engine lays it in (read 2026-12-03, OBVR branch race-build-player-1203)

- **R** `TESObjectREFR::MultipleMatrixByRace` (PC1.2.1 0x004D7C50; the
  shipped bytes in `re/export/rea-all/functions/0x4d7c50.c`, name and body in
  tes4decomp-public `TESShared/TESObjectREFR.cpp`): for a reference whose base
  form is an NPC with a race, `rot = rot * diag(w, w, h)` with
  `w = TESRace::GetWeight(sex)` (0x004D6BC0) and `h = GetHeight(sex)`
  (0x004D6B90); with `abInverse` the reciprocals. A creature has no race:
  nothing.
- **R** `Actor::Update` (0x00603CA0, the call at line 247 of its rea file)
  sets the third-person 3D root's local rotation every frame to
  `MultipleMatrixByRace(MakeZRotation(heading) [* MakeXRotation(pitch)], 0)`:
  the build is laid in at every update, in the root's own axes (x right,
  y forward, z up of the actor). `TESObjectREFR::GetOrientation`
  (0x004D7AF0) does the same for a placed actor's 3D.
- **R** `PlayerCharacter::Load3D` (0x00667BE0, line 116 of its rea file)
  sets the first-person skeleton's art node (`_1stperson\skeleton.nif` under
  `Player1stPerson`) to `MultipleMatrixByRace(identity, 0)` once: the
  first-person bones carry the player's build too, in the frame of
  `Player1stPerson`, which `PlayerCharacter::UpdateArmRotation` (0x00660130)
  turns with the camera's heading and pitch. So in first person the "tall"
  axis is the view's up, not the world's.
- **M** (OBVR harness, Linux, 2026-12-03, `race-build-tall.txt`): the
  first-person Weapon node's world matrix, read as the animation leaves it
  (before OBVR's hand pins), has the determinant 1.1000 on the tester's male
  Altmer (save OBVRHarnessTall, its third-person root's columns 1.00 1.00
  1.10) and 1.0000 on the harness's woman (OBVRHarness) - the first-person
  build of `Load3D`, measured. The Altmer's kicking foot, as the animation
  has it, reads 1.1000 too; a local derived with the transpose of the calf's
  matrix gave the foot 1.2100 (the build squared), measured with OBVR's old
  code.
- **R** `BipedAnim` (tes4decomp `TESShared/BipedAnim.cpp`) gives every
  skinned part clone `MultipleMatrixByRace(rot, true)`: the clone's node takes
  the build out again, so a skinned shape's own world matrix is a rotation
  while its bones carry the build. Unskinned parts (a weapon under the Weapon
  node, a torch) are not touched: they are drawn with the hand's build.
- **R** `Character::GetScale` (0x00611D00) is the reference's scale times the
  race's height (where that scale is used was not followed).
- **R** Gamebryo's `NiTransform::Invert` (0x00718A80) is the transpose of the
  rotation and the reciprocal scale - right only for a rotation.
  `NiSkinInstance::Deform` (0x0072AF20) inverts the skin's root parent with
  it. **U** Which node is the root parent of an actor's skins, and so whether
  the engine's own skinning meets a built matrix there, was not followed.

## Correction: the measured 0.9025 is a mod's Wood Elf (read 2026-12-03)

- **R** Oblivion.esm RACE DATA at +16, read with a small parser over the
  file: heights male / female, then weights male / female. Imperial 1.00 1.00
  / 1.00 1.00; Breton 1.00 0.95 / 1.00 0.90; Nord 1.06 1.06 / 1.10 1.06;
  Redguard 1.03 1.00 / 1.03 1.00; High Elf 1.10 1.10 / 1.00 1.00; Dark Elf
  1.00 1.00 / 0.95 0.90; Wood Elf 0.90 1.00 / 0.95 0.90; Khajiit 1.00 0.95 /
  1.00 0.95; Argonian 1.03 1.00 / 1.05 1.00; Orc 1.06 1.06 / 1.10 1.00;
  Dremora 1.10 1.10 / 1.10 1.10. A bone's world matrix has the determinant
  w * w * h: a vanilla male Wood Elf 0.8122, a male Nord or Orc 1.2826, a
  High Elf 1.1000, a female Breton 0.7695.
- **R** The OBVR harness's load order ends with "Enhanced Genetics Overhaul
  - Cosmetic Addons .esp", which overrides the RACE records: its male Wood
  Elf is 1.00 tall (0.95 across), so Anguilon measured 0.9025 = 0.95 x 0.95 x
  1.00, where Oblivion.esm alone gives 0.8122. The matrices carry whatever
  the winning RACE record of the player's load order says.

## What a modern engine does instead

Keeps rotation, translation and scale apart per node (a quaternion, a vector
and a scale vector, or a full affine matrix with an explicit inverse), so a
race's proportions are a per-actor (or per-bone) scale that never sits inside
a "rotation" a caller may invert by transposing.

- **D** For an IK solver this matters twice: a solve that writes rotations
  drops the build from the bones it writes (the limb drawn at the base race's
  size beside a body that keeps it), and its bone lengths measured in the
  built pose are not the unbuilt ones. With the build in the matrices, the
  exact way is to solve in the actor's unbuilt frame - the targets taken back
  by M's inverse about the limb's root, M = R diag(w, w, h) R^T - and lay M
  back on the answer (OBVR game/ActorBuildLogic.h, used by its walker grip
  since 2026-12-03). With rotation and scale apart, the solver works on
  rotations and the per-actor scale stays where it is.
