# The actors' skeleton update

What: a replacement for the body of NiAVObject::Update 0x00707370 when
ActorAnimData::ApplyAnimData 0x00471F20 calls it - one actor's skeleton
propagated to world space, once per actor and frame (25-35 calls a frame
on the Gold Road, 60-125 with a crowd). Why: the original walks the tree
with a virtual call per child, the controller test per node, the bound
copies and the compose through four calls, 150-400 ns a node; an armoured
NPC's 300 nodes cost 50-60 us, 1.3 ms a frame on the Gold Road and 4 ms
with 120 actors (knowledge/render-thread-outside-the-pass.md, 2026-11-09).
The arithmetic stays the same, operation for operation; the walk goes.

## The shape

- `src/engine/scene/SceneUpdateLogic.h`: the values (Transform, Bound as
  the engine lays them out), the arithmetic in 0x0053D7A0's order
  (MultiplyMatrix, TransformPoint, Compose, UpdateWorld), the merge
  decision (MergeStepFor), the kinds from the vtable slots (Classify), the
  flat order (Build, Matches) and the two implementations over the action
  port: Reference (the original's recursion, the oracle) and Run (two flat
  passes). 64-bit clean: handles, no pointer size.
- `src/engine/scene/SceneUpdate.h`: the 32-bit ports over NiAVObject memory
  (offsets 0x0C, 0x1C, 0x20, 0x2C, 0x30, 0x64, 0x9C, 0xA8, 0xB0, 0xB6; the
  vtable slots 0x50, 0x60, 0x74, 0x78, 0x94; 0x0047C930 and 0x0072A6B0 as
  the engine's own calls), the x87-to-MXCSR rounding copy, UpdateSubtree.
- `plugin/src/FastSceneUpdate.cpp`: the entry detour on 0x00707370 acting
  for the return site 0x00471FBE only; the orders per skeleton root; the
  route (flat run, fallback to the original) and the shadow (save, original,
  save, restore, rebuild, compare, restore the original's).

- `src/engine/scene/UnusedBonesLogic.h`, `plugin/src/UnusedBones.cpp`: the bones the flat run leaves out - a replaced
  skeleton's by name (`[Route] ActorUnusedBones`) and a creature's unused fingers, whose animation stops too
  (`[Route] ActorUnusedFingers`); both off (docs/performance-backlog.md, "The unused fingers left out").

## Switches

`[Route] ActorUpdate` (the run), `[Shadow] ActorUpdate` (the gate; the shadow
wins when both are on). Neither installs beside `[Probe] SceneUpdate`, whose
detour sits on the same entry. The route's summary line: calls from
ApplyAnimData, routed, the time in them, orders built and rebuilt, the
fallbacks.

## Evidence and state

re/functions/0x0070A0D0.md (the reading, the oracle: 3240 objects bit for
bit under both control words), re/ledger.md. Verified 2026-11-09 (the gate:
374 191 calls, 0 mismatches) and measured routed against the timed original
(`[Probe] ActorUpdateTiming`): 13.3 against 21.2 us an actor on the Gold
Road, 22 against 34 us with 124 actors, 34-39 % saved; off in the shipped
INI until decided (knowledge/render-thread-outside-the-pass.md).

## Bounds when riding into a buffered cell

**Read** in Steam 1.2.0416, checked against tes4decomp. At a grid move,
TESObjectCELL::AttachModels 0x004D5BD0 tests the cell buffer at
0x004D5C06. On a hit it updates the root at 0x004D5C1D, then calls
UpdateReferences3DandProcess 0x004CB790 at 0x004D5C24. The short
branch still walks the references (0x004CB7D6). This qualifies the
older description in knowledge/background-loading.md. The direct
loop in AttachModels with QueueReference 0x00438060 at 0x004D5D1A
is on a miss.

**Read** TESObjectREFR::UpdateReference3D 0x004DC100 can still queue
a missing model at 0x004DC1BE. It calls AttachSound 0x004D9310 at
0x004DC1F3. With a model it calls NiAVObject::Update 0x00707370 at
0x004DC207 (time zero, controllers off), then the virtual physics
setup at 0x004DC216. The downward pass at 0x00707387 precedes the
parent read and the upward dispatch at 0x0070739A.

**Read** NiNode::UpdateUpwardPass 0x00709EC0 saves the parent, calls
the bound slot +0x78 and continues through the parent's +0x94 slot.
NiNode::UpdateWorldBound 0x0070A360 clears only the radius, skips
null and zero-radius children, copies the first contribution and
merges subsequent bounds in slot order via 0x0072A6B0. The centre
survives when there is no contribution. The bytes at 0x0070A381
test the radius directly despite the more general visual-object
predicate in the reconstructed source.

**Derived** Class A route `[Route] AttachBoundReuse` (3322ee2)
redirects only the call at 0x004DC207. It keeps the original virtual
downward update and writes every parent bound immediately. It never
delays attachment, changes physics, moves model loading or keeps
pointers to nodes. For up to eight levels, each with 6 to 384 slots,
it compares all 16 bytes per ordered child bound and the x87 control
word. A hole contributes like an all-zero bound. A hit can reuse the
last positive-radius result at that depth, even on a different node.
A miss runs the original merge. A zero result, a self reference,
a virtual override, unmasked exceptions or a busy scratch buffer
prevents reuse. The buffer is claimed without waiting.

Use 0 or omit the key to keep the game call. Mode 1 compares each
hit with the original 16-byte result and leaves that result in place.
Mode 2 uses hits. Keep AttachBoundBatch=0. Its experimental mode 2
prevents installation. The route checks the call and function
entries before OBNG installs its separate actor update detour.

### Deck verification on 2026-12-28

**Measured** [Mounted Priory route](../../knowledge/cell-change-hitches.md#2026-12-28--mounted-ride-east-from-weynon-priory),
Steam Deck, Proton, exclusive headless slot without SteamVR. Dream
Air stand-in at 72 Hz and 1536 by 1536 per eye. Full settings for
timing, end / fade 8000 / 7000 and minimum 80. OBVR 16f19d0903a2b857,
OBNG aaf8ede4fb1a4706, GrassTerrain=2, GrassEmpty=2, GrassAllAround
in OBNG only, GrassCache=0, GrassChunkIndex=0, AttachBoundBatch=0.
Use [the timing overlay](../../tools/hand-scripts/obng-priory-gallop-attach.ini)
with the existing INI sections and uniform line endings.

**Measured** Excluded 202407-slot1 and 202946-slot1. Mixing LF and
CRLF caused the harness to add duplicate sections, leaving overrides
inactive. Excluded 203216-slot1, which selected the plugin startup
thread and compared nothing. The corrected build counted 6,468
updates with parents off that thread in 203504-slot1. Its final
summary reported 10,319 comparisons, zero mismatches, 20,527 original
plain node calculations, five calls without a parent and zero busy
fallbacks. Counts include setup. Six 32-bit tests passed, including
SceneUpdateOracleTest against the game image. AttachBoundReuseTest
also passed on 64-bit with ASan and UBSan.

**Measured** F1-F6 in both directions, original / reuse and then
reuse / original. Same DLL, INI (2b2f4676163e927e before overrides),
headset and settings. Excluded 203949-slot1, which started facing
west (-85 degrees) and stopped after 852 units. All four measured
runs started at 93 degrees, crossed at about 4.5, 14 and 23.5 s
and updated nine, five and five buffered cells respectively.
The active runs served 10,304 and 10,298 parent bounds including
setup. Times in ms, one value per crossing in travel order.

| Run | Route | Reference update 0x004CB790 | AttachModels 0x004D5BD0 | GridArrayLoad 0x00444340 |
|---|---:|---|---|---|
| 203726-slot1 | 0 | 1.623 / 1.033 / 4.582 | 2.310 / 1.556 / 5.734 | 8.958 / 5.964 / 12.897 |
| 204230-slot1 | 2 | 1.131 / 0.746 / 4.360 | 1.687 / 1.303 / 5.750 | 7.658 / 5.275 / 12.627 |
| 204453-slot1 | 2 | 1.149 / 0.660 / 4.123 | 1.818 / 1.083 / 5.380 | 7.405 / 4.964 / 12.476 |
| 204715-slot1 | 0 | 1.798 / 1.467 / 5.281 | 2.572 / 2.222 / 6.557 | 9.042 / 7.098 / 13.168 |

**Measured** For each Scoped line take the inclusive ticks inside
cell:Models for cell:Buffered and the total ticks for cell:Models
and grid:Load. Divide each by ticks per ms. These are nested costs.
The grid call must fit between the preceding present end and the
next pose wait start. For the entire gallop use the same picture
exclusions as the original ride (three seconds after each mark).
Work excludes the wait. Intervals run from pose wait end to pose
wait end, with late defined as over 1.5 periods. Mean / worst in ms.

| Run | Route | Late / total | Work | Work p99 | Interval |
|---|---:|---:|---:|---:|---:|
| 203726-slot1 | 0 | 304 / 1419 | 12.86 / 33.63 | 21.24 | 16.89 / 41.67 |
| 204230-slot1 | 2 | 301 / 1423 | 12.79 / 32.19 | 19.17 | 16.84 / 41.67 |
| 204453-slot1 | 2 | 292 / 1433 | 12.77 / 32.41 | 18.57 | 16.74 / 41.67 |
| 204715-slot1 | 0 | 311 / 1413 | 12.84 / 32.91 | 19.88 | 16.97 / 41.67 |

**Derived** Across six crossings per mode, the reference update
fell from 2.631 / 5.281 to 2.028 / 4.360 ms (mean down 22.9%,
13.8% and 30.6% in the individual pairs). Model attachment went
from 3.492 / 6.557 to 2.837 / 5.750 ms, the whole grid call from
9.521 / 13.168 to 8.401 / 12.627 ms. Across the four gallops the
late fraction went from 615 of 2,832 (21.72%) to 593 of 2,856
(20.76%). The worst interval was still three refreshes.

**Measured** 204938-slot1 with all 19 timers and reuse off, excluded
from timing comparisons. At 23.48 s (grid end tick 369647411140)
all five attached cells were buffered. Within 7.643 ms of attachment,
0x004CB790 took 6.247 ms. UpdateReference3D 0x004DC100 ran 767 times,
QueueReference 0x00438060 four times (1.066 ms), InitHavok 0x004E1FD0
758 times (0.736 ms) and UpdateUpwardPass 0x00709EC0 4,559 times
(1.662 ms). The number of queue calls is not a count of physical
file reads. A further 3.325 ms in LoadGridCell 0x004441A0 and
2.114 ms in the distant update 0x00483D60 were outside attachment.

**Unverified** The fraction of the full grid or late interval change
caused solely by bound reuse, why 203949-slot1 faced west, simultaneous
use of the scratch buffer, compatibility with other plugins changing
the scene code and real headset pacing. The paired results support
the local change. The supplied INI enables it with AttachBoundBatch off.

**Measured.** The [coastal ride](cell-attachment-2026-12-30.md) also tests immediate transforms at 0x004DC207 and the two cell roots.

## Leave actor statistics dormant when there is no consumer, 2026-12-28

**Read.** ActorAnimData::ApplyAnimData (0x00471F20) reaches
NiAVObject::Update (0x00707370). In the flat route, the diagnostic
port counted the property and controller chains before the engine
walked them, timed each geometry bound separately and published
interlocked totals even when no summary could be written.

**Derived.** Class A, 255cefe. With no summary timer, TimeInfoUpdate
or RangeWalk shadow and no call counters, the route now uses the
plain scene port and the same forward and bounds passes without
those counts. The x87 rounding guard still covers the subtree. Parent
propagation, update order, controllers, collision writes and the
unused-bone probe stay in place. [Route] ActorUpdateStats=1 retains
the timers, 0 explicitly leaves them out. CollisionWrites or
ActorFarAlternate still forces them on. Refusal to install the route
leaves the timing probe alone.

**Measured.** 139 engine and 81 plugin tests passed. SceneUpdateOracleTest
mapped the isolated 1.2.0416 EXE. For 300 trees and 3,240 objects
the flat pass matched every world transform and bound bit for bit
under 0x007F and 0x0C7F. In the [market return](../../knowledge/menu-open.md#market-return-with-a-full-rate-desktop-profile-on-deck-2026-12-28)
run 232530-slot1, 255cefe DLL 9f941b2bc4477b37 and the full-rate
profile with Shadow ActorUpdate=1 and Route ActorUpdate=0, the
in-game scene check reported 213,739 calls with zero mismatches.
Its verification port compares the transforms and bounds while
firing the live controllers once. The desktop script finished at
1280 × 800 with only the missing headset lines in the harness verdict.
The guarded return had 2,548 intervals, mean / p95 / p99 / worst
6.669 / 8.073 / 10.685 / 38.097 ms, one over 16.67 ms.
**Unverified.** Those are costs with checking enabled.

### Actor timing in a live crowd

**Measured.** 233916-slot1, [four-view fight](../../knowledge/combat-fifty.md#four-alternating-views-on-deck-2026-12-28)
using 255cefe, private DLL 47ed6febfd13ba28, INI b0c4a9f95b29ebcc.
The private build used an atomic statistics switch. It flipped the
switch at LogActorUpdateSummary, recording the preceding state and
the performance counter. The outside Timed probes remained active.
Clock each 0x00471F20 entry and use the inclusive sum per 0x00440400
call. The counters can straddle a switch. Both modes are in the same
game process. No actor, camera or AI decision depends on the switch.

**Measured.** The script finished at 1280 × 800. The harness failed
only the VR display check. With [pairs.py](../../tools/bench/frames/pairs.py),
use return50:reverse50, reverse50:front, front:rear and rear:check50,
ActorUpdateStats and anim. Skip 3 seconds after every heading. Of
55 complete summary periods, one was unpaired, and two pairs contain
a two-second delay (pair start ticks 472293554279 and 472643936715).
Exclude both pairs as units. That leaves 6, 6, 7 and 6 adjacent pairs.

| Statistics | Calls of 0x00471F20 | µs per call | ms per step, equal window weight | Frames | Mean / p95 / p99 / worst ms |
|---|---:|---:|---:|---:|---:|
| On | 41,444 | 44.135 | 2.5255 | 666 | 34.149 / 40.227 / 43.570 / 45.631 |
| Off | 41,686 | 38.288 | 2.1499 | 678 | 33.744 / 38.966 / 41.337 / 45.109 |

**Measured.** The skeleton time fell in all 25 pairs (−0.376 ms,
paired SE 0.017). Frame rows exclude a further 50 ms after switching.
The mean frame interval fell in 16 of 25 pairs (equal weights
34.238 to 33.806, paired SE of the difference 0.299 ms). Both groups
had 49–51 fighting and 44–46 targeting the player. Every interval
exceeded 16.67 ms. **Derived.** The reliable gain here is local to
the instrumented subtree. The whole-frame difference is uncertain.

## Request child flags and bounds at the selected loop entry, 2026-12-28

**Read.** NiNode::UpdateSelectedDownwardPass (0x0070A190, also
NiNode.cpp and the NiNode vtable 0x00A7E38C slot +0x64) skips empty
nodes at 0x0070A1D0. It pushes ESI and jumps over padding at
0x0070A1D7. Each iteration from 0x0070A1E0 reads the array at
EDI +0xB0 and the EBX-th child. For a non-null child it reads +0x18
at 0x0070A1ED, conditionally updates through +0x64 or +0x68 and then
tests the radius at +0x2C. The live count at +0xB6 is reloaded
before the back edge at 0x0070A266. These fields agree with the
independent downward walk at 0x0070A0D0.

**Derived.** Class A, 98d3ff6. [SelectedPrefetch](../../plugin/src/SelectedPrefetch.cpp)
uses the jump and padding for one call per nonempty node. The
original loop reads every slot again after every callback. No pointer
is kept. The helper issues hints at +0x18 and +0x2F without chasing
any child pointer. It ignores holes, singletons and null arrays.
The default limit is 256. Values outside 1–512, a changed vtable,
header, head or back edge all refuse the route. An absent key leaves
the game untouched. Mode 1 also compares array descriptors and
slot words. Mode 2 is for timing or use. The code only assumes a
stable array during the hint call, with no intervening game code.
[AMD's example](https://gpuopen.com/learn/cpu-performance-guide/cpu-performance-guide-part2/)
motivated checking the overall cost of extra reads for scattered
objects. The decision below uses the game's own measurements.

**Measured.** The 32-bit test and 64-bit address and undefined
behavior sanitizer runs passed. The generated x86 issued both hints.
[Full-rate forest](../../knowledge/cell-script-pass.md#full-rate-animation-lookahead-on-deck-2026-12-28)
at 1280 × 800, CellAnimPrefetch=2. Run 234417-slot1 used 4ee22ba
with a private additional script hint check (DLL 4af3807bdb85cb40,
INI 32ea400257930299, SelectedPrefetch=1, CellScriptPrefetch=1,
SoundReserve=1, SoundFileCache=2). In 11,944,215 node visits
27,020,985 slots were checked and zero values changed. No controller
was run twice. These are checks of source memory, with no new
arithmetic result. This run and the next completed the script.
The only harness failure was the flat run's missing VR display lines.

**Measured.** 234630-slot1 used the regular 4ee22ba DLL b1e9f0df4362a550,
diagnostic INI 01d493f57bc5c076 with SelectedPrefetch=2 and
SelectedPrefetchAlternate=1. Use pairs.py with forest:finish,
SelectedPrefetch, anim, default guards. 30 complete pairs, one
trailing second excluded and zero combatants. The fixed entry hook
is on both sides. Node updates (0x004D4970) took 0.9122 to 0.8825 ms
per step (all 30 lower, paired SE 0.0025). The mean frame by window
was 7.4570 to 7.4812 ms (11 lower, paired SE 0.0235). Across 3,798
off and 3,784 on frames the mean / p95 / p99 / worst went from
7.456 / 8.210 / 10.079 / 15.422 to 7.480 / 8.282 / 10.421 / 15.299 ms.
Neither side exceeded 16.67 ms.

**Derived.** Leave this out of both presets. The small local saving
did not survive the complete frame in this forest, even before
accounting for the entry call.

**Measured.** The combat follow-up (20261229-000836-slot1) used
4ee22ba with the same DLL, timers and switches, CellAnimPrefetch=2,
OBVRHarnessTall and the four late views of obng-fifty-loop. Exclusive
desktop 1280x800. The script finished with the same missing-eye
diagnostic. Three seconds after each turn, 50 ms after each switch,
26 pairs with 48–51 fighting and 48 targeting the player. One delayed
pair and two trailing periods were excluded. Per-pair means in ms

| Scope | Off | On | SE of change | Lower pairs |
|---|---:|---:|---:|---:|
| Node update 0x004D4970 | 2.0425 | 2.0523 | 0.0273 | 11 |
| Frame | 29.3519 | 29.3810 | 0.1312 | 12 |

**Measured.** Pooled off (812) and on (817) mean, p95, p99 and
worst 29.306 / 34.234 / 36.610 / 64.238 and
29.343 / 33.915 / 36.449 / 40.712 ms. Every interval exceeded
16.667 ms. **Derived.** No reliable frame saving in either test.
Keep SelectedPrefetch off.

## Directed rounding in the bound root, 2026-12-29

**Read.** NiBound::Merge at 0x0072A6B0 calls the CRT at 0x00982C30
from 0x0072A74F and 0x0072A7F7. The disassembly and the PC1.2.1
NiBound layout agree. The [CRT path](../../re/functions/0x00982C30.md)
selects nearest rounding while preserving precision. See also
[the frame clock](../../knowledge/frame-clock.md). Before decc270 the
Windows FastSceneUpdate object called _nextafterf to obtain a neighbour
when the active MXCSR rounding was directed.

**Derived.** Class A, decc270, under the existing ActorUpdate switch.
Only a positive finite binary32 input reaches this branch. Its square
root is normal even for the least subnormal input. Adjacent positive
roots differ by one in their unsigned representation. Use that step
instead of the library call, retaining the exact double midpoint
square and tie decision. No rounding-mode changes inside the operation.

**Measured.** The 32-bit SceneBoundsOracleTest on the mapped Steam EXE
exercised 20,000 each of merges, transforms and inverses, and 1,000
skin bounds per control word 007F, 047F, 087F and 0C7F. Zero differing
results. SceneBoundRootTest compared all 16,777,216 inputs in [1,4)
under all three directed modes to nearest SSE roots and checked
exponent boundaries, zeros, subnormals and infinity. It also passed
under 64-bit ASan and UBSan.

**Measured.** Deck component experiment on Linux, 32-bit clang++ -O3
-msse2 -mfpmath=sse -ffp-contract=off, pinned to CPU 3. Compare 2de9c3a
and decc270 in one executable, one non-inlined wrapper per root.
2,048 blocks of 8,192 inputs in [1,4) per mode. Seed 0x9E3779B9,
x = 1664525 x + 1013904223 modulo 2^32, bit pattern 0x3F800000 plus
the upper 24 bits. Same input block twice with alternating order.
Checksums agreed. Elapsed time includes the wrapper and checksum.

| Rounding | Old mean ns/root | New mean | Old max µs/block | New max |
|---|---:|---:|---:|---:|
| nearest | 10.634 | 10.713 | 130.0 | 119.3 |
| down | 34.864 | 26.524 | 342.1 | 257.0 |
| up | 35.161 | 26.517 | 398.7 | 253.1 |
| toward zero | 34.866 | 26.520 | 368.9 | 249.6 |

**Measured.** Game shadow 20261229-014843-slot1 at 05bc28c, DLL
207b3c788f92d0af, INI 9c49edddf44c41ad plus ActorUpdate=0 in Route,
ActorUpdate=1 in Shadow, WavGuard=2, PoolOrder=1 and PoolOrderTiming=1.
The exclusive desktop fifty-fighter script reached all marks and ended
at 219.01 s, 1280×800. Harness FAIL solely for three absent headset
lines. Last ApplyAnimData summary 364,894 comparisons at 0x00707370,
zero mismatches. **Unverified.** How many took the directed root
branch or the effect on frame time. The Linux timing measures the
helper under a synthetic load, without a Windows CRT or game frame.
