# Dismemberment: cutting off a head, a hand or a limb

Status: knowledge, written 2026-10-25 from OBVR (a question about
decapitation in VR combat). Nothing of this is built, in OBVR or here.
Extended 2026-11-26 with the creature skeletons and their heads (section
"Creature skeletons and their heads"); by then OBVR had built the cut by bone
pointers for NPCs and, that day, for creatures (OBVR main 6a49c34,
`OBVR/docs/dismemberment-spec.md`).

## The task

A blade cuts through a neck, a wrist or a limb: the part comes off as its
own physical piece, the body and the piece both show a wound surface, and
the state survives a save.

## What Oblivion has

Nothing built in. Its skins are plain `NiSkinInstance`s; the dismemberment
data Bethesda added in its next games (below) does not exist in Oblivion's
meshes. OBVR's own specs say so as well (physical-combat-spec 198,
weapon-collision-spec 919).

### How the vanilla meshes are skinned (measured)

Read 2026-10-25 with pyffi 2.2.4.dev4 from `Oblivion - Meshes.bsa`
(`tools/bsa-extract.py` and `tools/nif-skin-bones.py` in the OBVR repo). A
vertex "belongs" to the bone with its largest weight; "shared" counts the
vertices whose largest weight is under 0.99.

| Mesh | Shapes | What decides a cut |
|---|---|---|
| `characters/imperial/headhuman.nif` | `_MedNeutral`, 1275 vertices, 5 bones | 1205 belong to `Bip01 Head`, 70 to `Bip01 Neck1`; about 180 shared between Head, Neck1, both Clavicles and Spine2. **The neck is part of the head mesh**, down to the collarbones. |
| `characters/imperial/mouthhuman.nif` | 45 vertices | not skinned (rides the head node) |
| `characters/_male/upperbody.nif` | `UpperBody` 475 vertices, 12 bones; `Arms` 410 vertices, 13 bones | the torso's neck ring is weighted to Neck1 and Head (41 + 41 vertices Head + Neck1 + Clavicle + Spine2). **Both arms are one shape**, upper arm to wrist (UpperArm, Twist, Forearm, ForearmTwist, 12 vertices on each Hand). |
| `characters/_male/hand.nif` | `Hand`, 1646 vertices, 36 bones | **both hands are one shape**, cleanly per side: hand and finger bones, 3 vertices on each ForearmTwist |

What follows (derived):

- Hiding a shape is not a cut: the head shape carries the neck, the arms
  shape both arms, the hand shape both hands.
- Freeing the head's ragdoll body alone stretches the neck: the
  Head-weighted vertices fly with it, the Neck/Clavicle/Spine2-weighted ones
  stay with the body. Blade & Sorcery players report the same artefact
  ("upon decapitation the neck stretches from the head to the body",
  https://mod.io/g/blade-and-sorcery/m/realistic-decapitation).
- A clean cut needs each worn skinned shape split into two triangle sets by
  the bone weights (the cut bone's side and the rest), plus a cap on each
  side. Armour and clothing are their own skinned shapes, so every one of
  them needs the same split - by weights this works for any mesh, a mod's
  included.

### Creature skeletons and their heads (2026-11-26)

From OBVR's work on its tester's run of 2026-11-26: goblins kept their heads,
rats were never cut, and a goblin's cut arm stretched to the body. Marks as
this project's AGENTS.md has them; "read" here is also data read from the game's
files with pyffi 2.2.4.dev4 (OBVR's `tools/bsa-extract.py`), named by archive
and path.

**The files (read).** `meshes/creatures/<name>/skeleton.nif` from `Oblivion -
Meshes.bsa` (34 files; `boxtest` does not parse) and `DLCShiveringIsles -
Meshes.bsa` (11); the human `meshes/characters/_male/skeleton.nif` from the
vanilla archive; the Windows install's loose `Data/Meshes/Characters/_male/
skeleton.nif` (96 302 bytes) and the Linux install's loose `skeleton.nif` and
`skeletonbeast.nif`; the Linux install's loose (ragdoll mod) goblin, ogre, rat,
troll and zombie skeletons, whose heads are built like the vanilla ones. A bone
with a ragdoll body carries a `bhkCollisionObject`; its `bhkRigidBody`'s
`constraints` list its joints, each naming two bodies (below by their bones).

**The head's joint, by its partner (read).** "Head" is `Bip01 Head` unless named;
the parent is the bone the head hangs from.

| The head's joint goes to | Skeletons (the head's parent) |
|---|---|
| Spine2 | human (Neck1 in the vanilla, the Windows and the Linux skeleton.nif; a Ragdoll joint in the vanilla one, OBVR spec section 6); zombie, xivilai, spriggan, spider daedra, scamp, lich, imp, flame atronach, frost atronach (Neck, Ragdoll); minotaur (Neck, LimitedHinge); troll, SI murk dweller (Neck1, Ragdoll) |
| Neck | goblin (Neck, Ragdoll; no Neck1; its Neck has its own body, LimitedHinge to Spine2 - Ragdoll in the Linux mod's); bear; slaughterfish (Ragdoll) and storm atronach (LimitedHinge), neither with a Spine2; SI elytra, gnarl, grummite; the rat's `Bip01 Skull` (Ragdoll) |
| Neck1 | sheep, SI hunger (Neck1); the clannfear's `Bip01 Skull` (Neck1) |
| Neck2 | boar and dog, vanilla and SI (LimitedHinge); deer, mountain lion (Ragdoll); the daedroth's `Bip01 Skull` - each has a Neck1 further down |
| Spine1, and no Spine2 at all | ogre; SI baliwog, flesh atronach, gatekeeper, Jyggalag (all: the head under Neck, Ragdoll) |
| Spine03, no Spine2 | land dreugh |
| none | the undead skeleton (its head and upper arms have bodies, no constraint names them - it falls apart); Mehrunes Dagon (no constraints in the file at all); SI shambles (the head's child Ponytail1 holds a LimitedHinge to the head, nothing joins the head to its neck) |
| no head body | ghost, both wraiths, will-o'-the-wisp |
| `Bip02 Neck4` | the horse: its bones are `Bip02`, its head `Bip02 Head` (Ragdoll) |
| no head bone | mudcrab |

- (read) Of the 811 constraints in the 44 files that parse, every one is
  listed on one of the two bodies it joins: in 802 the holder hangs below
  the other in the node tree, in 9 the two are on sibling branches (the frost
  atronach's and the minotaur's thighs and the minotaur's tail to Spine, the
  land dreugh's pelvis to Spine01 and calves to its pelvis, the
  slaughterfish's spine to its pelvis). Every head's joint is listed on the
  head's own body, its partner above it. Limbs: the upper arms join
  Spine2 in most, Spine3 in the dog, the boar and the mountain lion, Spine1
  where there is no Spine2, their clavicles in the mudcrab, nothing in the
  undead skeleton; the rat's and the scamp's hands have no body.
- (read) The installed human skeletons (Windows and Linux) put scale nodes
  above the limbs: `Scale L Hand` is `Bip01 L Hand`'s parent, `Scale L
  Forearm` the forearm's, `scale L Calf` the calf's. Not in the vanilla file.
- (derived, from the two points above) A cut finds the part's joint in the
  part's own constraint list, as the joints it holds to a body that is not
  under the part - no name of the partner needed. OBVR's
  `game/CutSkeletonLogic.h` `ReleasesPartJoint`; before 2026-11-26 OBVR asked
  for a joint to Spine2 and released nothing on a goblin.

**Where the head's geometry is (read, the vanilla creature meshes; "mostly" = a
vertex whose largest weight is on the head bone or a node under it).**

- A rigid head mesh, hung under the bone its root's `NiStringExtraData` "Prn"
  names: goblin (`goblinhead.nif`, 2964 vertices, Prn `Bip01 Head`; the chest
  `goblinchest01.nif` has 14 mostly on the head), ogre (1689; its body 35),
  minotaur (1591, horns and hair rigid too; its body 263), scamp (1166; 19),
  bear (1786; 284), dog and wolf (2112; 303), boar (1009; 42), mountain lion
  (2321; 37), land dreugh (1650; 18). Under `Bip01 Skull`: the rat (`head.nif`
  724, eyes, whiskers; its body `rat.nif` 193 mostly on the skull and on
  `Bip01 Ponytail1/2`, 36 each - by their place on the skull likely the ears,
  unverified) and the clannfear (2173; 31).
- The head inside the body's one skinned mesh: troll (1088 of 5476 vertices
  mostly on the head), xivilai (683 of 5194; hair rigid), lich (955 of 4619),
  imp (530 of 3400), spriggan (718 of 2709; its HeadBranches skinned to head
  bones only), flame atronach (580 of 1953), frost atronach (996 of 9217),
  spider daedra (793 of 5277), daedroth (1606 of 5948, skull), deer (652 of
  2490; antlers and eyes rigid), sheep (802 of 2021; horns rigid).
- The zombie's head is a skinned mesh of its own (`head01.nif`,
  `head02.nif`: every vertex on head bones).
- (unverified) The Shivering Isles creatures' meshes: not read. That the
  engine hangs a rigid part by "Prn": read only in the files, its code not
  read in the EXE. (measured) The goblin's rigid head goes with its bone:
  with its joint released it lay 40.6 units from the cut at the run's end
  (OBVR harness `dismember-goblin`, run 20261126-162545-slot3; 40.8 in
  -160259-slot1); before, with the joint held, 1.8 (run
  20261126-160118-slot1).
- (derived) A cut that sends the body's head vertices to the stump is
  complete for the first group; for the second the head's vertices must be
  drawn a second time with the part, as OBVR does for limbs (a second skin
  instance whose other bones collapse at the part).

**How much of a body's mesh is the head, by its weights (read, 2026-11-26).**
OBVR's `tools/nif-head-share.py` (pyffi 2.2.4.dev4): for every skinned shape,
the vertices whose weights on the head bone ("Bip01 Head", else "Bip01
Skull") and the nodes under it (by the skeleton.nif given) sum to 0.5 or more,
as a share of the shape's vertices. Run on every creature folder of the
vanilla and the Shivering Isles archive against its own skeleton.nif, on the
Linux install's loose creature folders (mods among them), on every vanilla
`meshes/armor`, `meshes/clothes`, `meshes/characters` file (1143 shapes) and on
the Linux install's loose Clothes, Armor and Characters/_male, _female (1035
files, 4921 shapes). Only shapes that are the body's by OBVR's bone rule (fewer
than a third of their bones the head's, Neck and Neck1 counted) are listed.
- (read) A creature's head inside its body's mesh: elytra 0.050 (219 of
  4340), frost atronach 0.102, skeletal hound 0.103, malo (a mod) 0.114,
  xivilai 0.131, gatekeeper 0.137, spider daedra 0.150, imp 0.156, hunger
  0.186, troll 0.194 (1064 of 5476), baliwog 0.199, lich 0.207, Dagon 0.208,
  murk dweller 0.213, draugr (a mod) 0.25, deer 0.262, spriggan 0.264,
  daedroth 0.268, flame atronach 0.299, slaughterfish 0.388, sheep 0.397,
  grummite 0.422.
- (read) A creature body around a rigid head of its own: land dreugh 0.004,
  scamp 0.005, ogre 0.008, clannfear 0.012, mountain lion 0.013, goblin chests
  0.014-0.022, boar 0.029, zombie torsos 0.029-0.038; and higher - the head's
  back, neck fur or ears weighted to the head - minotaur 0.06-0.08, rat 0.077
  (its ears on Ponytail1/2 under the skull), wraith cloak 0.077, bear 0.108,
  wolf 0.115-0.133.
- (read) Human clothing and armour that is the body's by its bones: up to
  0.151 (vanilla `clothes/middleclass/02/m/shirt.nif`, its collar: 116 of 769,
  86 whole on the head), 0.123 (`armor/chainmail/m/cuirass.nif`), the
  vanilla robes' UpperBody 0.087; vertices whole on the head (0.99 or more)
  in seven of them, at most 164 (the imperial watch and palace cuirasses).
  Mostly-head shapes on the body's
  side by the bone rule: the vanilla Chorrol guard helmet (Head, Spine2 and
  both clavicles of 6 bones: 0.873), and in the installed meshes the robe
  hoods with 9 bones (0.416), a Dark Brotherhood helmet (0.492), the
  emperor's dress collar (0.580). The vanilla hoods (4 bones, Head and Neck)
  are the head's side by the bone rule.
- (derived) No share separates a creature's head from an NPC's collar (0.102
  against 0.151): the kind of actor does. An NPC's head is always its own
  mesh; a creature's may lie in its body. OBVR draws a creature's body shape
  again for its head at a share of 1/40 or more (half the elytra's), and an
  NPC's never (`game/CutSkeletonLogic.h` HeadShareCopies).
- (derived, unverified in the game) Head-slot items skinned with body bones
  (the Chorrol helmet, the installed 9-bone hoods) lie on the body's side of a
  bone-count rule: a head cut collapses them into the stump instead of
  sending them with the head. A rule by the item's slot, not its weights,
  would decide those.
- (read) The rat's, the clannfear's and the daedroth's head bone is `Bip01
  Skull` (parents Neck, Neck1 and Neck2); the rat's and the daedroth's
  Ponytail bones hang under it.

**The offsets the cut uses (read in OBVR before, used unchanged).**

- The joint (OBVR dismemberment-spec section 6, read 2026-10-30): the
  collision object getter 0x0047FAC0 (cdecl, node); +0x10 its
  `bhkRigidBody`; +0x10 that body's constraint list, its first node inline
  (item at +0, next at +4); a `bhkConstraint`'s +0x08 its
  `hkConstraintInstance`: +0x08 the world it is in (0 when out), +0x10 and
  +0x14 its two entities, an entity's +0x0C its bhk wrapper. Removal:
  `bhkConstraint` vtable +0x60 = 0x008A0760 (thiscall, bool; queued while the
  world is locked), then out of the list with 0x0067A850 (thiscall, the
  node), inside the Havok lock 0x00BA7B00 (enter 0x0043F2E0, leave
  0x0043F300). This answers "removing one constraint" under "Not read in the
  EXE yet" below.
- The skin's weights (OBVR `game/BodyView.cpp`, 2026-10-12): `NiGeometry`
  +0xB4 its data (the vertex count, a UInt16, at +0x08), +0xB8 its
  `NiSkinInstance`; the instance +0x08 its `NiSkinData`, +0x14 its bone
  pointers; `NiSkinData` +0x40 the bone count, +0x44 the bones' data, 0x4C
  each: the weights' pointer at +0x44, their count (a UInt16) at +0x48, a
  weight 8 bytes {UInt16 vertex, 2 bytes, float}.

**A mesh taken whole with a limb stretches when its vertices hang on both
sides.**

- (read) The goblin witch's robe (`meshes/creatures/goblin/shamanchest.nif`,
  "Shamanchest"): 38 bones - Pelvis, Spine, Spine1, Spine2, Neck, Head, both
  clavicles, and each arm's upper arm, forearm, hand and 12 finger bones. 15
  are the right arm's (12 of them fingers), so OBVR's rule "a third of the
  bones" sent it with a right arm cut at the shoulder; its clavicle went too,
  the spine and neck stayed.
- (read, and measured) 56 of its vertices are weighted, each by 0.01 or more,
  both to a bone going with the arm (its 15 and the right clavicle) and to one
  staying (the spine, the neck, the head, the left arm): pyffi says 56,
  OBVR's harness logged 56 (`dismember-goblin-witch`, run
  20261126-162737-slot2). Taken whole, they stretched from the shoulder to the
  severed arm - the band in run 20261126-160426-slot1's eye picture.
- (derived, pyffi on the vanilla human meshes) The same rule takes
  `upperbody.nif`'s "Arms" (13 bones, 5 the right arm's; 28 vertices across
  the cut) whole with a right arm and `lowerbody.nif`'s "LowerBody:0" (6
  bones, 2 the lower leg's; 27 across) with a lower leg; `hand.nif` and
  `foot.nif` have none across.
- (derived) Which side a mesh goes to is a question of its weights, not of
  its bone count: finger bones count much and own little. A mesh may leave
  whole with a part only when no vertex is weighted across the cut; else it
  stays, and the part is drawn by a second instance of it. That is the split
  by weights of this file's first section, decided per vertex. OBVR:
  `game/CutSkinSpan.cpp`, `game/CutSkeletonLogic.h` `VerticesSpanningCut`.

### A cut without touching the geometry (read in OBVR, built there for arms)

The split need not rewrite triangles. OBVR's arm stump (`src/game/ArmStump.h`,
built 2026-09-28) swaps bone pointers in a shape's own `NiSkinInstance`
(+0x14, one pointer per `NiSkinData` bone, the count at +0x40; xOBSE
`NiGeometry.h`) for its own nodes with almost no scale: every vertex hanging
from those bones collapses into one point and the skin tapers into it. The
GPU skins from those pointers every frame, so nothing is re-uploaded and no
vertex data is read. A cut is that swap on both sides - the body's shapes
send the bones beyond the cut to a collapsed node at the cut, the severed
part's shapes send the bones before it to one - plus a way for the severed
bone to leave (the ragdoll joint released). Designed for OBVR in
`OBVR/docs/dismemberment-spec.md`.

Derived for an engine pass: in Gamebryo the bone list of a skin instance is
the cheapest lever on a skinned mesh's shape; an engine with GPU skinning
can redirect, collapse or retarget parts of a mesh per instance with it,
which is what Unreal's `HideBoneByName` (bone scale 0) does in its own way.

### How a mod did it (Deadly Reflex, 2007-2010)

Deadly Reflex (Skycaptain) decapitates, cuts in half and cuts wrists. From
its readmes (http://www.gamesas.com/deadly-reflex-combat-moves-t73578.html,
https://www.moddb.com/mods/deadly-reflex): it works on NPCs only, not with
custom body meshes, cutting in half not with robes or whole-body clothing;
known issues name "two bodies" on some modded creatures, "an extra cape" on
a guard's head, and a neck "plug" too small for fat necks. Derived, not
stated by the author: it shows the parts through a copy of the actor plus
fixed plug meshes over the wounds. Version 6 needs NifSE (runtime NIF
editing through Niflib) and replaces the first-person skeleton and
animations.

### Not read in the EXE yet

The engine calls a runtime cut would need, none of them found:

- only if the cut is done on the geometry instead of the bone pointers
  (next section): cloning a skinned `NiTriShape` (Gamebryo's
  `NiObject::Clone` path) or rewriting its triangle list and re-uploading
  the index buffer;
- removing one constraint (the neck's `bhkRagdollConstraint`) from the
  Havok world while the ragdoll stays;
- whether other actors' vertex data stays on the CPU after the upload (the
  player's does: OBVR's BodyView reads it).

## How later engines do it

1. **Pre-authored partitions and caps (Bethesda, Fallout 3 onwards).**
   `BSDismemberSkinInstance` extends `NiSkinInstance` with per-partition
   body-part flags (https://geckwiki.com/index.php?title=BSDismemberSkinInstance,
   https://www.niftools.org/nifxml/BSDismemberBodyPartType.html): the mesh
   is split by the artist into `BP_HEAD`, `BP_LEFTARM`, ... partitions, with
   `BP_SECTIONCAP_*` gore caps on the severed part and `BP_TORSOCAP_*` caps
   on the body, hidden until the cut (`PF_EDITOR_VISIBLE` off), and
   `BP_TORSOSECTION_*` for the piece that stays on the torso. Skyrim keeps
   the scheme for its decapitation (`SBP_50_DECAPITATEDHEAD`,
   `SBP_51_DECAPITATE` neck gore). The runtime split by weights above is
   the same result computed instead of authored.
2. **Gore mesh plus a broken constraint (Unreal).** A second "gore" mesh
   has the limbs separated, the severed vertices weighted to one bone and
   caps over the holes; at the cut the normal mesh is hidden, the gore mesh
   shown, and `BreakConstraint(impulse, location, bone)` frees the part
   (https://forums.unrealengine.com/t/tutorial-preview-gore-mesh-dismemberment-tutorial/48172).
   `HideBoneByName` "just enforces a scale of 0 for the hidden bones", with
   `PBO_Term` terminating the physics bodies below
   (https://dev.epicgames.com/documentation/en-us/unreal-engine/BlueprintAPI/Components/SkinnedMesh/HideBonebyName).
3. **Physical colliders that may be sliced (Blade & Sorcery).** Ragdoll
   parts carry `sliceAllowed`; a blade passes a body only above
   `dismembermentMinVelocity` (OBVR weapon-collision-spec 17.1, from the B&S
   SDK wiki). In the base game a cut-off limb kills: the Survivable
   Dismemberment mod "makes dismemberment of arms and legs deal 25 damage
   instead of instant death" and keeps "decaps/beheadings will still kill"
   (https://www.nexusmods.com/bladeandsorcerynomad/mods/3389,
   https://vgtimes.com/games/blade-and-sorcery/files/29865-survivable-dismemberment.html).
   Players' reason why it is not in the base game: NPCs would need "an
   entirely separate set of animations and attacks" without an arm
   (https://www.reddit.com/r/BladeAndSorcery/comments/1dcaqhx/).

## Why dead first (derived)

On a dead actor the ragdoll already simulates every part: the severed
piece rides the ragdoll's own rigid body once the joint to it is released,
and nothing animates the body any more. On a living actor the skeleton is
driven by animation; a severed part needs its own copy of its bones and
its own rigid body, and the body left behind needs behaviour without the
part (a weapon in a hand that is gone, casting, AI, equipment slots). Every
engine above treats the cut as lethal by default for that reason.

## What this means for a reverse-engineering pass

- Find the three calls in "Not read in the EXE yet"; with them a
  `SeverAtBone(actor, bone)` helper - split by weights, caps sized from the
  bone's fitted radius, release the joint - covers head, hands and limbs at
  joints for every mesh.
- An OBNG-level alternative is the Fallout 3 route: teach the loader
  `BSDismemberSkinInstance`-style partitions so meshes can carry authored
  cuts and caps, with the weight split as the fallback for meshes without
  them.
