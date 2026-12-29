# Blood on hits: spray particles and blood decals

Status: knowledge, written 2026-10-31 from OBVR (decapitation wants blood at
the neck). Nothing of this is built. Read from Oblivion.exe 1.2.416 (Steam,
sha256 74db8031...) with the rea-all decompile, Ghidra assembly through REA
and the EXE's raw bytes. Marks: **read** = seen in code/bytes, **derived** =
concluded from what was read, **unverified** = not confirmed.

## Where the paths come from

| What | Address | Text / meaning | Mark |
|---|---|---|---|
| `sBloodParticleDefault` setting object | 0x00B371B0 (value ptr), name 0x00A59398 | default `Effects\BloodSpray.nif` (string 0x00A593B0) | read (static init 0x009EA0D0: `push 0xA593B0; push 0xA59398; mov ecx,0xB371B0`) |
| `sBloodParticleExtra1` / `Extra2` | 0x00B371B8 / 0x00B371C0 | `Effects\lichBloodSpray.nif` (0x00A593E0) / `Effects\skeletonBloodSpray.nif` (0x00A59414) | read |
| `sBloodTextureDefault` | 0x00B371C8 | `Effects\blooddecal.dds` (0x00A4D1F8) | read |
| `sBloodTextureExtra1` / `Extra2` | 0x00B371D0 / 0x00B371D8 | `Effects\lichBloodDecal.dds` (0x00A59460) / `Effects\willothewispBloodDecal.dds` (0x00A59490) | read |
| Extra1/2 are used only by the preload functions 0x00443550, 0x00443C70, 0x00444A10, 0x004464F0 | | | read (grep: no other users) |

The actor base form's `TESActorBaseData` sub-object (base + 0x24) answers
through its vtable:

| Slot | NPC (vtables 0x00A52F1C, 0x00A53D6C) | Creature (vtable 0x00A531E4) | Mark |
|---|---|---|---|
| +0x28 "no blood spray" | 0x0069D990 (false, unverified body) | 0x0051CC80: `(flags@+4 >> 11) & 1` = ACBS flag 0x800 | read |
| +0x30 "no blood decal" | 0x0069D990 | 0x0051CCC0: flag 0x1000 | read |
| +0x38 blood decal path | 0x004677D0 -> `sBloodTextureDefault` | 0x0051E1E0: string at sub+0x114 (creature+0x138), empty -> default; null if flag 0x1000 | read |
| +0x40 blood spray path | 0x004677E0 -> `sBloodParticleDefault` | 0x0051C650: model at sub+0xF8 (creature+0x11C), its vt+0x14 = path; empty -> default; null if flag 0x800 | read |

Actor-side wrappers (thiscall on the Actor, no args):
0x005E1BF0 = blood spray path, 0x005E1BB0 = blood decal path, 0x005E1B30 =
"bleeds at all" (false only when both flags are set). Read. So every NPC
uses `Effects\BloodSpray.nif`; a creature uses its own CREA path or that
default (derived).

## The melee chain

- 0x005FEBF0 (the melee hit handler; name unverified) calls the victim's
  virtual **Actor vt+0x398** (0x005FEBF0.c line 839). Read.
- vt+0x398 = **0x005EE760** in the Character, Creature and PlayerCharacter
  vtables (refs 0x00A70034, 0x00A7148C, 0x00A73DA4; also 0x00A6E40C). Read.
  `__thiscall(Actor* victim, Actor* attacker, float damage, float p3,
  NiPoint3* a, NiPoint3* b)`, `RET 0x14`. Read (assembly). `a` and `b` are
  transformed by the attacker's 3D world transform (attacker vt+0x154 node,
  +0x64) and the hit direction is `normalize(T(b) - T(a))` (derived; the
  callers pass weapon-line points, unverified). 0x00699900 calls it the same
  way with `(actor, 2*x, 0, &v1, &v2)`.
- 0x005EE760 first does the ragdoll hit impulse (`Hit At %s`), then, if
  0x005E1B30 is true **and** `damage > max(fMinBloodDamage, 1)` **and**
  (no `DAT_00B333B8` and hi-perf combat count `DAT_00B3B914 <=
  iMaxHiPerfCombatCount` (0x00B148E4, default 4), or the player is either
  side), it loops: per iteration one ground decal plus one spray, damage
  `*= 0.25` until it falls under the threshold. Read.
  `fMinBloodDamage:Combat` = INI setting 0x00B148DC, default 1.0. Read.

### Spawning the spray (0x005EF0A3-0x005EF22E, read)

```
path   = victim->0x005E1BF0()                  // spray .nif
cell   = victim->parentCell                    // 0x006ECC80 = [ecx+0x40]
quad   = 0x004C9BE0(victim)                    // cdecl, 1 arg; 0..3, 0 for interiors
parent = cell->0x00441800(quad, 3)             // thiscall, RET 8: cell3D->child[quad+2]->child[3]
mem    = 0x00401F00(0x20)                       // cdecl alloc (FormHeap), 0x20 bytes
eff    = BSTempEffectParticle::ctor 0x005713F0 // thiscall, 12 dwords, RET 0x30
0x00678D30(eff) with ECX = 0x00B3BD00          // thiscall, 1 arg: adds to the temp-effect list
```

`0x005713F0(this, TESObjectCELL* cell, float lifetime, NiNode* parent,
const char* nifPath, float dirX, dirY, dirZ, float posX, posY, posZ,
float scale, bool useShared)` - read from the assembly:

- `cell` -> this+0xC, `lifetime` -> this+0x8 (then overwritten by the
  longest controller span of the loaded model, 0x00570B40, -1 if none).
- the model is loaded by `ModelLoader(0x00B33A1C)->0x00439EB0(path,0,0,1)`;
  `useShared=0` clones it (0x00700900), `1` goes through 0x00441760 on
  `DAT_00B333A0` (melee passes 0, the projectile path 0x005F9620 passes 1 and
  lifetime 5.0). Node kept at this+0x18, path at this+0x1C (save code
  0x00570DA0 writes both).
- dir -> yaw/pitch by atan2 (0x0098598A) -> rotation via 0x007118E0; pos ->
  node local translate (+0x54); `fabs(scale)` -> +0x60;
  `parent->vt+0x84(node, 1)` = AttachChild, then update/controllers start.
- **`parent` is attached unconditionally** if the model loaded; the melee
  caller does not null-check 0x00441800's result. A plugin must.
- Melee values: lifetime 1.0, scale 1.0, useShared 0, dir = hit
  direction, pos = a point about 6 units along the attacker->victim vector
  from the victim's node (0x004BF9B0 by 6.0); exact meaning derived.

Vtable 0x00A686CC = BSTempEffectParticle (the save functions 0x00570CA0 /
0x00570DA0 name `BSTempEffectParticle.cpp`). Read.

## Blood decals (read)

- Ground/world decal: `TESObjectCELL::0x004D3B10` (thiscall, ECX = cell,
  10 dwords, callee-cleaned): `(pos.xyz, dir.xyz, const char* texture,
  0, -1, 0)` from both callers 0x005EE760 and 0x00510580 (the latter passes
  `Effects\blooddecal.dds` and the camera node's position and first rotation
  column). It ray-picks within 80/128 units and calls 0x004CF1A0 per hit
  object. Derived from the call sites; arg 8-10 meaning unverified.
- 0x004CF1A0 (12 args) places on one NiAVObject: static geometry ->
  `BSTempEffectDecal` (alloc 0x1C, ctor 0x0056BE50); skinned geometry only if
  `bDecalsOnSkinnedGeometry:Display` (0x00B06F5C) == 1 ->
  `BSTempEffectGeometryDecal` (alloc 0x54, ctor 0x0056CE90). Both go to
  0x00678D30 like the spray.
- Gate: `fDecalLifetime:Display` (0x00B097C8) > 0 and decals this frame
  `DAT_00B35C04 <= iMaxDecalsPerFrame:Display` (0x00B097D0). There is **no
  `bDecals` string** in the EXE; the settings menu (0x005DF160) turns decals
  off by setting fDecalLifetime to 0 (on = 10.0). Read.
- The body decal on the victim is 0x004CF1A0 called at the end of
  0x005EE760 with the decal path and the actor's node. Read; args derived.

## For a plugin (derived, not run)

Cheapest: reproduce the melee spawn above - 0x00401F00(0x20), ctor
0x005713F0 with the victim's cell, the victim's spray path (0x005E1BF0 on
the victim, or `*(char**)0x00B371B0`), parent from 0x00441800 (null-check),
own pos/dir, scale 1, lifetime 1, useShared 0, then 0x00678D30 on
0x00B3BD00. Main thread only (unverified that other threads crash, but every
caller is game-thread code). Calling 0x005EE760 instead also fires the
ragdoll impulse and depends on `damage`/combat-count gates: not a clean
entry. Decal: `cell->0x004D3B10(pos, dir, path, 0, -1, 0)`. Not run in game.

## What a modern engine does instead

A data-driven impact-effect table (surface/material x damage type ->
particle + decal), pooled GPU particles and a deferred/projected decal
system with a budget, instead of per-hit NIF clones attached to scene
nodes. Unverified against any specific engine here.

## What a melee hit costs in the full-rate battle

**Measured.** 2026-12-29 local, base 737940a with diagnostic Timed
hooks, DLL d038b6bc634a9ff7. Exclusive parallel, no SteamVR,
OBVRHarnessTall and the four late views of obng-fifty-loop from
5a4d326, from 3 s after each turn through the next mark. These are
conditional timings. A nested call's time belongs to its parent too.

**Measured.** 20261229-002220-slot1 passed. Dual 1536 by 1536 at
72 Hz, 46 fighting and 46 targeting the player throughout those
views. Script 8020b625559f3ad9, INI 66258ce17f9c0da7. 33 of 34
timers installed, the file cache already owned 0x006A9CD0. Inside
1,958 spikes over 0.25 ms at 0x0063A210, 2,692.832 ms total,
5.518 ms maximum, inclusive totals were

| Call | Calls | Total ms |
| --- | ---: | ---: |
| PickAnimations 0x005FCAB0 | 1,958 | 2,584.650 |
| Attack 0x005FEBF0 | 1,616 | 2,542.867 |
| Hit 0x005EE760 | 1,554 | 1,499.858 |
| Sound creation 0x006AC610 | 2,793 | 847.953 |
| FillBufferFromWavFile 0x006AABD0 | 2,393 | 731.272 |

**Measured.** 100,371 PC samples in the capture beginning at 112 s.
51,491 fell in those views and 2,517 in the selected spikes. 1,588
of those 2,517 PCs were in the EXE. The sampler held the thread for
132.5 µs on average, up to 17.0803 ms. This run cannot measure FPS.

- 629 at ntdll+0xE0C0. All 629 corresponding spikes included sound
  creation, 588 included WAV filling. Candidate stack word x3 maps
  to DSOUND.dll in all 629.
- 172 at 0x00677D3B, inside temporary effect list traversal.
- 126 in 0x0056CB70–0x0056CCD1, the decal triangle test. A further
  123 in 0x0056ECD0–0x0056FBCF, geometry decal initialization.

**Read.** The 32-bit Proton ntdll.dll (0312a9c44f06fd4a) exports
NtWaitForAlertByThreadId at RVA 0xE0B4. RVA 0xE0C0 is inside its
stub. 0x00678D30 calls the list insertion at 0x00677CF0, returning
to 0x00678D7F. At 0x00677D35–0x00677D3E traversal follows the next
link at +4 to the end of the chain.

**Derived.** The waits merit a separate sound buffer experiment.
The PCs locate waits, but candidate stack words cannot prove who
initiated them. Keeping a tail would require proof of invalidation
across removals and list resets. A stale tail would corrupt a list.

**Measured.** 20261229-003637-slot1, 1280 by 800 desktop,
INI 9607465f58f8f2a2, 24 of 25 timers (0x00439EB0 already owned).
All marks and script finish present. Only the absent headset check
failed as expected with Render disabled. No PC sample export.
47–49 fighting and targeting. The same four windows contained
302 / 330 / 328 / 305 hits at 0x005EE760 over 0.01 ms. Total
1,556.800 ms, maximum 2.201 per hit. 1,482 particle constructors
0x005713F0 used 433.298 ms including 373.584 in 1,482 clone calls
0x00700900. 9,309 AddTempEffect calls 0x00678D30 used 186.778 ms.
1,482 area calls at 0x004D3B10 used 222.666 ms. Recursive decal
work at 0x004CF1A0 counted 18,860 entries and 2,620.031 ms,
exceeding even the parent total. **Derived.** Do not use inclusive
recursive sums as a speedup ceiling. **Unverified.** Savings from
changes to the effect list, cloning or sound in this scene.

## Projected triangle classification, 2026-12-29

**Read.** Class A, 2b940e8. Steam 1.2.0416, MD5
cdd2f0c5eff198d4f26b7b5b54ce4930. The independent calls
at 0x0056E2D5 and 0x0056F36E both call 0x0056CB70 and test AL.
The PC1.2.1 declarations identify the owner as
BSTempEffectGeometryDecal and the two paths as InitializeUsingADG
0x0056D9E0 and InitializeUsingData 0x0056ECD0. The latter can pass
a vertex map. The original pops six dwords at 0x0056CCCF.
0x0056CBB0 tests the low byte of the strip flag. A strip advances
one index, a list three. The base addition at 0x0056CBC9 keeps
the low 16 bits before the optional map at 0x0056CBD6.

**Read.** The x87 comparisons in 0x0056CB70–0x0056CCD1 are
strict. The threshold at 0x00A2FC80 equals the nearest single
precision 0.1 widened to double. A front point (z above threshold)
inside the open unit square suffices. Otherwise one axis must
contain a value below zero and another above one, with any of
the three points facing front. NaN never satisfies an ordered
comparison. The two callers consume the decision, not the
intermediate x87 values.

**Derived.** Classifying signed float encodings by unsigned ranges
keeps the endpoints, negative zero, subnormals, infinities and
unordered cases independent of MXCSR. No clipping, new geometry,
cache or change in traversal order. The route assumes masked FP
exceptions and no caller reading sticky exception flags. Modes
0 off, 1 compare and return the original, 2 replace the decision.
Refuse on a change to the callers, threshold, prologue, stack
cleanup or the 354-byte function fingerprint. This only checks
at install time. Mutations after installation are unverified.

**Measured.** DecalTriangleOracleTest, 32-bit clang with the same
EXE mapped locally. 150,000 cases per x87 control word, with signed
bases, remaps, both primitive layouts, boundary inputs and random
float encodings. CW 007F accepted 57,752 and CW 0C7F accepted
57,270 on different seeds, zero disagreements. A one-bit change
in the middle of the body failed the guard. Portable logic also
passed 64-bit ASan and UBSan.

**Measured.** [Synthetic reader](../tools/bench/decal-bench.cpp)
6ce193d, 32-bit clang -O3, 65,536 triangles per batch. Two warmups
then 40 rounds alternating order, same accepted totals for each
batch. Mean and slowest batch average in ns per triangle. No
interception cost, no GPU and no FPS inference.

| Inputs | Original mean / worst | Rebuild mean / worst |
| --- | ---: | ---: |
| Grid list | 25.134 / 26.321 | 16.525 / 17.052 |
| Grid mapped strip | 26.272 / 27.277 | 17.305 / 18.976 |
| Mixed facing list | 44.345 / 45.235 | 21.507 / 23.352 |
| Mixed facing mapped strip | 34.882 / 38.454 | 22.296 / 23.379 |
| Scattered list | 83.581 / 84.821 | 21.327 / 22.138 |
| Scattered mapped strip | 62.977 / 67.837 | 23.594 / 24.638 |

**Measured.** Both runs below used DLL 38e11fc82865e26e,
obng-fifty-loop 5a4d326, OBVRHarnessTall, exclusive parallel
desktop 1280x800. All marks and finish present. Only the missing
VR strings failed as expected with Render disabled. 005235-slot1,
full-rate checked INI 9c49edddf44c41ad plus DecalTriangle=1.
13,076,152 comparisons, 146,321 accepted, zero differences.
49–51 fighting. **Verified** under the class A gate.

**Measured.** 005708-slot1, same profile plus one-second summaries,
seven Timed hooks (INI 4025894022bdcb4f), DecalTriangle=2,
DecalTriangleAlternate=1. pairs.py with anim 0x00440400, four
late views, 3 s guard, no delayed pairs, 27 pairs and four trailing
periods excluded from pairing. 50 fighting and 50 targeting on
both sides. Off / on equal-period means in ms per step

| Span | Off | On | Change | Paired SE | Faster pairs |
| --- | ---: | ---: | ---: | ---: | ---: |
| InitializeUsingData 0x0056ECD0 | 0.5088 | 0.4571 | −0.0516 | 0.0153 | 20 |
| Hit 0x005EE760 | 1.1585 | 1.1089 | −0.0496 | 0.0359 | 17 |
| Attack 0x005FEBF0 | 1.8424 | 1.8856 | +0.0432 | 0.0731 | 15 |
| Whole frame | 33.3169 | 33.5239 | +0.2070 | 0.2720 | 15 |

**Measured.** Across those 811 / 809 timed steps, InitializeUsingData
0x0056ECD0 ran 3,657 / 3,747 times, 112.454 / 98.627 µs per call,
worst one-second mean 119.739 / 105.680. No time in InitializeUsingADG
0x0056D9E0. Guarded frame samples 746 / 740, p95 38.203 / 38.698 ms,
p99 40.651 / 41.894, worst 45.133 / 48.016. All missed 60 Hz.

**Derived.** The local savings survived a higher number of
initializations. No whole-frame gain is established. Keep opt-in.
**Unverified.** Benefit with a different mesh set or in stereo.
