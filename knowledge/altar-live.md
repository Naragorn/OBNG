# Live movement during a Remastered freeze

2026-12-21 · OBNG base `2b57a9a` · private Viblivion x64 `bb00a7d` with
the numeric settings fix · Steam Remastered build 19115871.
[Reproduction](../tools/re/altar/README.md#live-experiment) and
[previous sequential control](altar-proxy.md).

**Measured.** Both games ran together. In two fights started in Viblivion,
all 64 horizontal position samples matched the next retail actor reading
with the Remastered clock held and its AI off. The Remastered view showed
Valen Dreth approaching, backing away and approaching again. His combat
pose stayed local. With AI on, the actor moved during the hold. Even with
AI off a local hit moved him and took one health point.

**Derived.** The installed game can display live movement of one already
paired actor. Freeze alone does not give Viblivion sole control of gameplay.
Keep this route experimental. The next decision depends on isolating local
movement and damage for a single actor while keeping the pair alive.

## Experiment

```text
Viblivion combat -> three GetPos results -> fresh log -> numbered XYZ request
                                                               |
                                                    Remastered OBSE64
                                                               |
                                         existing actor -> paired sender -> Altar
                                                ^                            |
                                       TES readback                    visible scene
```

**Measured.** One private Remastered session, separate native Viblivion
processes, 1280×720 flat displays, caps of 15 and 45 FPS respectively.
No MOO, custom ESP, VR or benchmark. Both used WeynonPrioryHouse and
the existing reference 0001FC43, base 00025200. The retail player and NPC
remained in cell 000260DF. The source used OBVRHarnessTall and the
official plugin list. The receiver used a disposable quicksave. No shared
object pointers, save edits or deployment. Local evidence lives in
`artifacts/altar/20261221/`, including `live-proof.md`, `session.log`,
`sha256.txt` and per-run folders `freeze-a` through `freeze-g`.

**Measured.** Each hold began in mode 1 with the first two reasons clear.
Every move was dispatched in mode 2 with reasons (4, 0), the same NPC,
entry and host pointers and a valid pair. GameHour was constant from each
freeze request through release and advanced again afterwards. The observer
records state **before** dispatch. Compare the next row with the requested
X/Y, allowing 0.1 units of horizontal distance. A second send on that row
has not yet run. This checks the TES actor in Remastered. The screenshots
are independent observations of the scene, taken on different schedules.

| Run | Retail AI | Viblivion input | Requests | Distinct X/Y | Next row within 0.1 | GameHour held |
|---|---|---|---:|---:|---:|---:|
| A | Off | Scripted horizontal steps | 6 | 6 | 6 | 15.278705597 |
| B | On | Eight waypoints | 8 | 8 | 0 | 15.424618721 |
| C | Off | Same waypoints | 8 | 8 | 8 | 15.548771858 |
| D | Off | Three laps, nominal 5 updates/s | 61 | 20 | 61 | 15.837096214 |
| E | Off | Wrong floor, Z = −476 | 0 | 0 | — | 16.176609039 |
| F | Off | Combat | 32 | 24 | 32 | 16.333906174 |
| G | Off | Same combat setup | 32 | 21 | 32 | 16.570966721 |

**Measured.** After E failed the sender's volume check, F and G explicitly
placed the actor at (275, 435, −153.90) before releasing restraint and
starting combat. Only getters followed `StartCombat player`. The two
paths differed. Across 64 requests, 45 targets differed from the current
retail X/Y by more than 0.1. All 64 matched at logged precision on the next
row, 86–110 ms after the dispatch row. Z came back 6.068–6.243 units higher.
The source requested a triple every 170 ms. Its getters ran on separate
ticks. This is neither an atomic pose nor a latency measurement.

**Measured.** In G the hold lasted 25.500 seconds, ticks 2401318–2426818.
The first row after release at 2426929 read 16.571771622. The combat stream
occupied about 5.3 seconds of that hold. The last source publication preceded
source exit. The camera in F partly obscured the actor. For G the view was
recentered. The captures below are examples, without frame synchronization.

| Viblivion screenshot in source/bin | Remastered screenshot | Retail X/Y near capture |
|---|---|---|
| HarnessShot_11.png | move-1.png | 275, 435 |
| HarnessShot_13.png | move-10.png | 302.51, 538.96 |
| HarnessShot_14.png | move-19.png | 274.61, 435.74 |
| HarnessShot_16.png | move-28.png | 301.57, 535.40 |

## What still ran locally

**Measured.** With no moves sent, ticks 1874419–1892530 held mode 2 and
GameHour 14.690544128. The NPC moved from (−29.928, −171.913) to
(−45.627, −266.844). In B the receiver dispatched all eight targets. For
example, (339, 465) at 2069423 was followed by (341.076, 463.261) at
2069524 and (424.406, 393.464) at 2070428. At the tenth following sample,
about one second later, B still matched 0/8 and C matched 8/8. The global
`tai` state was checked in the console. These runs used the same target
sequence in one session, without resetting the actor between runs.

**Measured.** After the C sender exited, a single local attack during the
hold changed X/Y from (339, 476) at 2180428 to (344.278, 433.008) at
2183328, a displacement of 43.315 units. Both rows show mode 2 and
reasons (4, 0). Compare `controls/KI-aus.png` and `freeze-c/health.png`.
Health changed from 16 to 15 and GetDead returned 0. At the later console
read at 2186231, reason 3 preceded reason 4. The clock still read
15.548771858. Release followed at 2187418 after closing the console.

**Unverified.** Which retail subsystem wrote the returned transform or
applied damage, animated bones, UE world coordinates, per-move completion,
arbitrary mod actors, multiple actors, streaming, performance and VR.
Global AI off is a control for this experiment. It cannot isolate one proxy.

## Call sites

**Read.** Preferred VAs in the [pinned image](altar-pairing.md#scope-and-reproducibility).
The diagnostic calls the [original-side pause callbacks](altar-proxy.md#what-the-pause-does)
at 0x146571D70 and 0x146571DE0 directly on the thread that delivered
OBSE DataLoaded. This bypasses the outer UE request dispatcher. It observes
mode +0x10 and the first two reason slots +0x178 and +0x17C via 0x14941F808.
It never calls Force_Stop_Oblivion.

**Read.** GetCurrentTime at 0x146A0B81C reaches 0x1468C83B0. The path
through 0x14672AF50 reads the calendar at 0x149483438, the global at +0x18
and the float at +0x44. The type 4 global access at 0x1468C8F76–0x1468C8F7C
agrees. The probe requires the same global from form lookup 0x1466114B0
for ID 0x38 before trusting the clock.

**Read.** SetPos (opcode 0x1007, 0x146A1ABD0) calls a local setter at
0x146A1AD04 → 0x14658C620 and checks the pair at 0x146A1AD11. The paired
branch takes callback 0x14472FC60 at 0x146A1AD42 and the
`Pair_Set_Position_From_Script` label 0x14868FF08 at 0x146A1AD59.
At 0x146A1AD97 it calls 0x146A06370 with the actor, label, callback,
three coordinates, three zeros, scale 1 and flags 0x16 by address. The
sender reads the pair at +0x48 at 0x146A065A0, copies the arguments and
calls 0x146553A90 at 0x146A06618. [Live.cpp](../tools/re/altar/Live.cpp)
calls this paired sender only. It skips both the local setter and the
later physics call at 0x146A1AE18 → 0x1468006F0. The probe never directly
writes actor coordinates.

## Next decision

**Derived.** Trace one incoming local attack and its completion. Keep the
clock and movement checks, with an unmodified bystander as a control.
Require zero local health loss or displacement before Viblivion responds,
exactly one resolved hit afterwards and no effect from a late duplicate.
Check a cell exit and ID reuse before extending the stream to other actors.
If independent retail gameplay remains necessary, keep Vulkan as the working
path and evaluate the separate UE client in the [presentation plan](../docs/subsystems/engine-presentation.md#presentation-research).
