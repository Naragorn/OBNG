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
  build or at every update) was not read in the EXE.

## What a modern engine does instead

Keeps rotation, translation and scale apart per node (a quaternion, a vector
and a scale vector, or a full affine matrix with an explicit inverse), so a
race's proportions are a per-actor (or per-bone) scale that never sits inside
a "rotation" a caller may invert by transposing.
