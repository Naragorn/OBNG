# Actor head tracking (and the spine twist with it)

Found 2026-10-29 for OBVR (the player's visible body turned towards NPCs). Oblivion.exe
1.2.0.416, from the decompiled functions in `re/export/rea-all/functions/` and the bytes of the
EXE. **Read** = in the code or bytes; **derived** = concluded from it; **unverified** = not
measured in the running game yet.

## What the engine does (read)

- The actor update `0x00603CA0` calls the head-tracking step `0x00603500` (gates: actor+0xB0 != 3,
  vfuncs +0x198/+0x19C, `0x005E0F30`). For the player it runs on the pass with the third-person
  flag (player+0x588) set; the player's update callers (`0x00671620`, `0x0066EAF0`) call
  `0x00603CA0` twice a frame, flipping +0x588 between.
- `0x00603500` needs actor+0xC4 bits 0..2 set (else it clears the object's +0x1D5 and returns),
  picks a target every 0.2-0.4 s from nearby actors (`0x00601670`; a package of type 6 or 9 with a
  target within 100 units, 500 for the player, wins), sets it through process vfunc +0x480 and holds
  it 4-10 s. So it is not only greetings.
- The head-tracking object: HighProcess vtable `0x00A71814` slot +0xE8 = `0x0064B350`, which builds
  it once from the actor (`0x004D66B0(actor, 0)`) and caches it at the process's **+0x15C**
  (bytes `... 89 86 5C 01 00 00`); `0x005E12B0` reaches it through that slot.
- Its fields: +0x170..0x178 the look-target point (written by `0x0054C5D0`, which also sets +0x1D5);
  +0x1D5 tracking active; +0x1D4 snap now; +0x19C/+0x1A0 target yaw/pitch; +0x184/+0x188 the head's
  current yaw/pitch; +0x198 body twist allowed; **+0x1DA stops it all** - every reader
  (`0x0054B010`, `0x0054B3E0`, `0x0054B5A0`, `0x0054C6B0`, the face's expression/phoneme readers
  `0x00549640`..`0x0054ABC0`) returns early or answers zero/identity. Only writer found: the
  constructor `0x0054CAF0`, with 0. The object also carries the face animation (expressions,
  phonemes, modifiers), so +0x1DA freezes the face too.
- The spine twist: past 45 degrees of yaw, +0x1B0 = 0.75 x yaw; `0x0054B3E0` rate-limits +0x17C to
  it, clamped to 45 degrees (pitch 22.5); `0x0047CAF0(yaw)` then writes it split 30/35/35 % over a
  bone and its two parents (which bone it starts at is **unverified** - Ghidra lost ECX; derived:
  Spine2, so Spine, Spine1, Spine2). Global off switch for all actors: `DAT_00B148F4` (a setting;
  its name not read).

## What OBVR does with it

`game/PlayerHeadTrack.cpp`: while the body is shown in first person, the player's object's +0x1DA
is set each frame and cleared when the body is no longer shown. **Unverified in the game** as of
2026-10-29 (no run yet).

## The player's head with the tracking stopped (2026-11-28, OBVR's mirror)

- **Derived** (OBVR code, not the EXE): with +0x1DA set the head-tracking matrix is the identity,
  so nothing of the engine turns the player's `Bip01 Head` beyond the animation; OBVR's body IK
  additionally holds the trunk (NonAccum up to the head) at the standing idle's locals every frame.
  A VR body whose head is seen (OBVR's tablet mirror, docs/mirror-spec.md 17 in OBVR) therefore has
  to turn the head bone itself: OBVR lays the headset's turn away from the body's level facing (the
  root's heading) on the held head, about the head bone's own place, for the mirror's renders only.
- The face animation stays frozen with +0x1DA (above): no blinks or expressions in the mirror.
  **Unverified** in the game whether that reads as dead; the head-tracking object would have to be
  split (look-at off, face on) to change it, which the byte does not allow.

## How a modern engine does it (unverified - from general knowledge, not looked up)

A look-at IK layer on the animation graph (Unreal's Look At / Control Rig, Unity's Animation
Rigging Multi-Aim): per-character, weighted, with a blend weight that a gameplay system - here the
VR body - can set to 0 without touching facial animation. Oblivion ties the look-at and the face
to one object and one byte, so stopping the look stops the face.

## The engine's head frame for the look-at, and the face's own frame (2026-11-29, OBVR mirror)

Read for OBVR's tablet mirror (docs/mirror-spec.md 18 in OBVR), Oblivion.exe 1.2.0.416 disassembled
with `dumpbin /DISASM` (the decompiles lose ECX on these thiscalls).

- **Read**: `0x00711580(x, y, z)` builds `X(x) * (Y(y) * Z(z))` (Gamebryo's FromEulerAnglesXYZ) with
  `X(a) = [1 0 0; 0 c s; 0 -s c]`, `Y(a) = [c 0 -s; 0 1 0; s 0 c]`, `Z(a) = [c s 0; -s c 0; 0 0 1]`
  (row-major, as NiMatrix3 keeps them); `0x007100A0` is `this * rhs` into the first stack argument.
- **Read**: `0x0054B5A0(out, dt, node)` (the look-at's matrix): `A = 0x00711580(1.55246, 0.13530,
  1.56943)` (floats 0x3FC6B721, 0x3E0A86C3, 0x3FC8E2CC; 88.95, 7.75, 89.92 degrees), `B =
  0x007117C0(yaw +0x184, 0, pitch +0x188)`, NonAccum found from `node` by name (`0x0054B560`), and
  `out = node.world^-1 * NonAccum.world * (B * A)`. Its only call is at `0x0055D71D`; there the
  caller writes `node.world * out * M` into the world rotation of `node` (`node` = the caller's +0x1C,
  its parent; M from the animation object's vfunc +0x60) and propagates it (`0x0047CA90`). **Derived**:
  the caller is a BSFaceGenNiNode's update (its +0x106/+0x108 flags, the animation object from vfunc
  +0x9C), so the look-at sets Bip01 Head's world turn to `NonAccum * B(yaw, pitch) * A * M`: A is the
  engine's "head looking straight ahead" in NonAccum's frame, yaw about NonAccum's z, pitch about its y.
- **Read** (files): skeleton.nif's bind Bip01 Head in Bip01 NonAccum's frame (NonAccum's local the
  identity) has columns x (0 0 1), y (1 0 0), z (0 1 0); A has x (0.0014 -0.0181 0.9998), y (0.9909
  0.1349 0.0011), z (-0.1349 0.9907 0.0182): 7.78 degrees apart, about the bone's x. Not explained
  here; the bind's Bip01 itself is turned (its x along the model's +y), and the idle moves it
  (OBVR's log: the head bone 108.7 above Bip01 in the idle against 45.0 in the bind).
- **Read** (files): the FaceGen face's frame. HeadHuman.nif (imperial, 20.0.0.4): the face skin's
  root-parent-to-skin turn is the identity, its translation (0, 1.187, -112.441) - skin space is the
  model's axes (x right, y forward, z up) on the head bone's bind place; Bip01 Head's skin to bone
  rows (0 0.0028 1), (0 1 -0.0028), (-1 0 0): the face's forward is the bone's +y, its up the bone's +x.
  EyeLeft/RightHuman.nif: 186 vertices each, centroids (-+2.052, 8.138, 6.022), each cap facing +y.
  The rigid face parts (eyes, ears, mouth, hair) hang under "BSFaceGenNiNodeBiped" under the head bone;
  the face itself is skinned under "BSFaceGenNiNodeSkinned" (OBVR's HeadCull log).
- **Derived**: a body that turns the head bone itself (a VR body with the look-at stopped) should lay
  the turn on the face's frame - the drawn face's `headWorld * skinToBone` - not on the animated
  head: the idle's head looks wherever the idle has it.
- **Unverified in the game**: that the game's FaceGenFace carries the vanilla skin to bone (OBVR logs it
  once a session since 2026-11-29); whether the frozen look modifiers leave the eyes exactly at rest.

How a modern engine does it (general knowledge, not looked up): a look-at or aim constraint names the
aim axis of the head joint explicitly in the rig (Unreal's Look At node "Look at Axis", Unity's
Multi-Aim "Aim Axis"), so no engine constant and no animated pose stands in for "straight ahead".

## The face's phoneme get and set are not a pair (OBVR, 2026-12-03)

- **Read [R]** in the shipped bytes of Oblivion.exe 1.2.0416: the face animation object's
  (BSFaceGenAnimationData) table +0x68 = 0x0054BF70 is `mov edx,[ecx+0x100]; add ecx,0x100;
  push eax; mov eax,[edx+0x48]; call eax` - it reads the *current* phonemes' keyframe (+0x100).
  Its +0x6C = 0x0054BFB0 is `mov edx,[ecx+0xC8]; add ecx,0xC8; ... mov eax,[edx+0x4C]; call eax` -
  it writes the *speech* phonemes' keyframe (+0xC8). tes4decomp-public names them
  `CurrentPhonemeData` and `CurrentSpeechPhonemeData`; the face's own update blends the speech's
  (and the animation's, +0xEC) into the current ones, and the FaceGen morph 0x0055D1B0 reads the
  current ones through +0x68 (tes4decomp-public `BSFaceGenNiNode::ApplyFacialPhonemes`).
- **Measured [M]** (OBVR harness, tablet-mirror-mouth 20261203-110809-slot1): with the update
  stopped (+0x1DA set), BigAah 1.0 written through +0x6C read back 0.0 through +0x68. Written into
  +0x100 through that keyframe's +0x4C, it read back 1.0 and the mirror's face opened its jaw after
  the morph (20261203-111227-slot2); the weights and both FaceGen nodes' morph cost 0.022 to
  0.029 ms mean.
- **A modern engine** keeps one blended pose per face and lets a caller set a layer's weight
  explicitly (speech, animation, override), the blend done once per frame before skinning - no
  setter that silently writes a different layer than its getter reads.

## Missing tracking bones, 2026-12-29

**Read.** Actor::ProcessTracking at 0x00603500 already returns if the
root is missing (0x00603550 to 0x00603C95). The lookups at 0x00603560,
0x00603572 and 0x00603584 ask for Bip01 NonAccum, Bip01 Spine2 and
Bip01 Head. The first two results are used immediately as receivers.
A missing head alone can be harmless. For instance the visibility
reset at 0x00603597 still clears actor+0xE0 and face+0x1D5.

**Read.** The world updates at 0x00603BFC and 0x00603C09 follow
NonAccum's parent and grandparent, then look up its parent again
after the virtual update. The spine rotation at 0x00603C90 needs
Spine2's parent as the initial receiver of 0x0047CAF0. Its first
load at 0x0047CB18 precedes the loop's null check. Parent offset
+0x1C agrees with 0x0054B585. The FaceGen call at 0x00603C40 reaches
0x0054B010, also identified by OBVR's PlayerHeadTrack.h. The fallback
pose at 0x0054B170 reads six parents from the head and uses the last
one as a matrix source. The direct look-vector path skips that walk.

**Derived.** Class A crash fix ba14607 guards each lookup or parent
at use. It repeats the live loads, including the second parent read,
and keeps every original virtual update on valid inputs. Missing
receivers return through the existing actor epilogue or the equivalent
of a dead face returning false at 0x0054B022. For the spine the pending
x87 value and the stack argument must both be consumed. No global
skeleton cache, change of tracking policy or tree ownership. Refuse
a changed actor or face body before any write. `[Fix] TrackingBones`
is off at 0 or absent, guards with counts at 1 and guards only at 2.

**Measured.** TrackingBonesOracleTest mapped 1.2.416 and reproduced
nine faults in isolated child processes, both failed receiver lookups
and all seven head/parent positions. Guards returned in all nine.
With complete chains 64 trials matched the return and every byte
of a 512-byte face record after the original matrix calculations.
Other checks used deterministic virtual calls, a detached parent,
a missing spine receiver repeated 16 times, an unused missing head,
foreign patches and failure at each write. No game installation changed.

**Measured.** Exclusive 20261229-022840-slot1, obng-fifty-loop,
flat 1280 × 800 without SteamVR, DLL 1b7dc54121f46c79, INI
389c12f2dad1894b, TrackingBones=1. The game completed all views.
The runner failed only the three VR display strings. Last summary
counted 353,832 checks each for NonAccum and Spine2, 309,508 each for
the two parent sites and rotation, and 205,010 head chains. Zero
missing nodes. **Unverified.** No broken skeleton in this live run,
no test of dangling non-null pointers or other animation entry points.
The player example uses 2 under the crash-fix rule. OBVR retains its
own tracking control at +0x1DA.
