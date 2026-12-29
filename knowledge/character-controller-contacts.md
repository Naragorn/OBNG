# The character controller's contacts: the proxy's integrate and the collector's pass

What one call of the controller's integrate does with the triangles around an actor, and why one actor can cost
20 ms a frame. Names are proposals; Havok's are hypotheses unless the binary's RTTI or label strings back them.
Sources: the decompiled text under `re/export/rea-all/functions/`, the instructions through `tools/re/disasm.py`
(the agent's reading of 2026-11-14; the pass and its predicate read again by hand, 0x008CE690-0x008CE8E2).

## The call path (read)

- **0x00896000**, the controller's update: before the integrate it writes the iteration cap `[0x00B2EFB8]` - 1 when
  bit 20 of the flags at +0x1F4 is set, else 4 (0x00896BC2-0x00896BD9) - calls 0x008902B0 and writes 4 back. What
  bit 20 means is not read.
- **0x008902B0**, on the `bhkCharacterProxy` (vtable 0x00A9667C, RTTI): builds a local `bhkCharacterPointCollector`
  (ctor 0x008CEA50, 0x1C8 bytes) whose +0x1A0 points at the proxy's own collector of the same class at +0x10, calls
  the proxy's integrate 0x008AD7D0 with both, then 0x008CE8F0 on the proxy's one.
- **0x008AD7D0**, the integrate (labels "updateCharacter", "InitialCast", "UpdateManifold", "SlexMove", "CastMove"):
  while time is left and fewer than `[0x00B2EFB8]` iterations: both collectors' hit counts set to 0, a linear cast of
  the phantom with both collectors, the manifold's update, the simplex solve, and - when the solved velocity differs -
  a second cast into the cast collector alone. At most two casts an iteration, eight a call.
- The cast reaches the pair cast **0x00935CC0** per triangle of the shapes around, which calls the collector's
  addCdPoint at most once a triangle.
- **0x008CED20**, `bhkCharacterPointCollector`'s addCdPoint (vtable 0x00A99DD8 slot +4, RTTI): notes the body, appends
  a 0x30-byte hit to the array (+0x10, count +0x14, eight in place, grows, no cap), sets the hit's kind at +0x24 for
  a triangle (shape type 6): 1 when the contact normal lies along the triangle's face normal, else 2 (an edge);
  0 for everything else. For a triangle it then calls **0x008CE770**, its only caller (0x008CF0D2).

## The pass 0x008CE770 and its predicate 0x008CE690 (read, instruction by instruction)

- The predicate `(result*, a, b)`: true when `a.kind == 1` and `b.kind != 1` and `0 < z + (y + x)` of the single
  products `a.normal * (a.position - b.position)` (SSE singles, then an x87 compare of 0 against the sum that a NaN
  fails). A hit that is no face is "behind" a face hit when it lies on the inner side of the face's plane.
- Step 1: for i = n-1 .. 2, for j = i-2 .. 0: when the predicate holds for (hit[j], hit[i]), hit[i] is overwritten by
  the last hit, the count drops, and i goes on. j = i-1 is never asked; the hit moved into i is not asked in this
  pass.
- Step 2, with a collector at +0x1A0 that holds hits: for s = m-1 .. 0, for k = n-1 .. 0 (n as it stands when s
  begins): when the predicate holds for (start[s], hit[k]), hit[k] is overwritten by the last hit.
- The whole pass runs after every triangle hit appended. One pass asks (n-1)(n-2)/2 + m*n pairs; a cast that collects
  N triangle hits about N^3 / 6. Nothing caps n or m.

## What it costs (measured)

- Windows, 2026-11-13, Anvil's harbour: the integrate 0x008902B0 about 19 ms in every frame for 80 s (the controller
  update's longest call 20.8-27.1 ms in every ten-second window), the process manager 25 ms a call, 22 frames a
  second. The support check 0x008AE890 of the same actor up to 1.0 ms: the same neighbourhood without this pass.
- Linux flights, 2026-11-13: the reference xx010E1F of Better Cities Full.esp (`BANAnvilCargoShipSailor03`), 18-28 ms
  a call; the sampler's samples inside lie in 0x008CE690 and 0x008CE770 - the pass, not the geometry query.
- Derived: about 100 triangle hits in one cast - a capsule standing inside or pressed into a dense collision mesh.
  The ship's collision (`cog01full.nif`, 3 559 triangles) has such spots only inside its structures (75-87 triangles
  within reach of an embedded capsule), not at the sailor's placed position (3) or along his carry route (9): he is
  pushed or stuck when it happens (one flight of four). Where he stands then is not measured.

## The rebuild (`[Route] ContactDedup`, class A)

`src/engine/havok/ContactDedupLogic.h`, `plugin/src/ContactDedup.cpp`: the same removals in the same order, asking only
pairs whose answer is not known from an earlier pass over the same bytes (a memo per collector, compared byte for
byte before it is trusted; why that is the same is written at the header's top). 2 = the check: the original on the
game's array, the rebuild on a copy, compared bit for bit. The geometry's own cost stays, and an actor stuck in a mesh
stays a defect of the mod's data.

## The controller's state in a jump, and feet planted by IK (OBVR, 2026-11-29)

- Read (OBVR `src/game/Shove.cpp` `PlayerCharacterState`, after xOBSE's NiHavokCharacters.h/HavokCharacters.h): the
  player's controller from the proxy getter 0x0065A2C0 (OBVR `game/PlayerStagger.h` kCharacterProxyOf), its context at +0x1E0, the state
  (hkCharacterStateType) at +0x0C: 0 on the ground, 1 jumping, 2 in the air, 5 swimming. The engine's own reader is
  xOBSE's IsJumping/IsInAir (Commands_AI.cpp), not an address of the EXE read here [unverified in the EXE itself].
- Measured (OBVR's Windows log of 2026-11-28 late, a jump on the spot six times): the state went 2 then 0 at each
  jump ("Kick: the player's character controller's state 2 ... 0"); the movement flags carry none of the four step
  bits (0x1-0x8) for a jump on the spot, so a body that plants its feet "while no step is asked" keeps planting
  through a jump [derived from OBVR's FeetStand and the run's legs].
- What it cost OBVR: feet planted in the world while the player node rose with the jump were put down again in the
  air each time the animation's foot had risen 10 units past the plant - a 10-unit jump of the feet every few frames
  (body_step_test, a made-up 300 units a second take-off: 9.75 units past the body's own move in one frame).
  The fix carries the planted feet with the body's root while the state is 1 or 2, and on the landing frame.
- A rebuilt engine: foot planting (IK) gated by the controller's grounded state, the plant carried with the body
  in the air and set down on the landing [derived; how a given modern engine does it was not looked up].

## Contact matching at full actor rates, 2026-12-29

**Read.** Actor control at 0x00896000 includes integration at 0x008AD7D0.
The manifold update 0x008AD150 calls the same contact score 0x008ABF70
as the surface search at 0x008AC640. The old-contact match at 0x008AD2DB
walks start contacts forwards while consuming prior contacts backwards
and starts at 1.1. The duplicate scan at 0x008AD5D8 runs backwards.
It and 0x008AC66C use 0.1. The comparisons are strict. Equal and unordered
scores do not replace the first best hit. The proxy uses +0x74 for the
hit array and +0x78 for the count, with stride 0x30.

**Read.** The score at 0x008ABF70 uses the normal dot product at hit+0x10,
plane separation at +0x1C and point velocities from the collidables at
+0x28. Its x87 angle term multiplies by proxy+0x60 twice. Do not square
that value first. The SSE point velocity at 0x008ABCE0 includes angular
motion around the centre of mass as well as linear velocity. Both the
radius rounding and the comparison order matter to a rewrite.

**Measured.** Deck, [four views](combat-fifty.md#four-alternating-views-on-deck-2026-12-28),
1280 × 800 flat, original update rates and the same scene switches.
The first two used 05bc28c, DLL 207b3c788f92d0af, INIs
f6a3296e8040a81d and 5f490db80e3e32bc. All runs were exclusive without SteamVR. All completed the script. The
runner failed only the three missing headset messages. Times below are
inclusive milliseconds per 0x0040D800 step. Use whole one-second summaries
between return50 and check50, skip three seconds around view changes,
require the Swap trace to cover the summary and trim 50 ms at its edges
for actor counts. The last column is the largest one-second mean.

| Run | Fighters | Steps | Function | Calls / step | Mean | Largest mean |
|---|---:|---:|---|---:|---:|---:|
| 021543 | 50 | 776 | Controller 0x00896000 | 52.55 | 1.9073 | 2.1591 |
| 021543 | 50 | 776 | Integrate 0x008AD7D0 | 34.04 | 0.7344 | 0.9250 |
| 021543 | 50 | 776 | Manifold 0x008AD150 | 86.81 | 0.1099 | 0.1206 |
| 021543 | 50 | 776 | Tracking 0x00603500 | 52.55 | 0.3007 | 0.3195 |
| 021543 | 50 | 776 | Draw 0x0070C0B0 | 2.16 | 14.6373 | 15.4712 |
| 021952 | 48–49 | 1,432 | Manifold 0x008AD150 | 89.05 | 0.3430 | 0.4067 |
| 021952 | 48–49 | 1,432 | Score 0x008ABF70 | 1,943.29 | 0.2098 | 0.2502 |
| 021952 | 48–49 | 1,432 | Find 0x008AC640 | 3.07 | 0.0019 | 0.0057 |

**Measured.** The first profile used 12 entry timers, including the
listener 0x00893B90. The second added three more at 0x008AC640,
0x008ABF70 and 0x008ABCE0. Each had one two-second summary excluded.
The first profile's full 47 summaries (48–50 fighting, 1,496 steps)
averaged 0.1086 ms in the manifold. The second had no stable 50.
**Derived.** The finer timers are useful for counts. Their own cost
inside the enclosing call prevents taking their total as a saving.

**Measured.** A separate private count at the three call sites
(022400-slot1, 05bc28c plus probe 9dac2420eab59c66, first INI) covered 49
summaries, 1,485 steps and 44–51 fighting. Of 2,564,041 comparisons,
2,080,633 were the old match, 465,555 the duplicate scan and 17,853 the
surface search. The proxy had at least four contacts on 1,488,308 of
them. For every comparison both resolved motions were absent or had
zero linear and angular velocity. Control was x87 0x007F with SSE
round-to-nearest and no flush-to-zero. This describes the two operands
of each score, not the movement of the fighters.

**Derived.** Put the [contact job](../docs/subsystems/engine-jobs.md#p1-contact-matching)
behind rendering and actor work on this machine. Its parent in the
lighter profile costs far less than the earlier 0.5–0.8 ms estimate for
a different horde. Leave the score, callback order and active
`ContactDedup` at 0x008CE770 alone. **Unverified.** Moving platforms,
dynamic bodies and nonfinite inputs could change the fractions and the
effect of a zero-velocity shortcut.
