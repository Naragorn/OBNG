# Threads in Oblivion.exe: what exists, what the INI switches do, what the frame serialises

Status: knowledge, begun 2026-11-09 (the threading reading slice, first
pass). Marks: **read** = seen in Oblivion.exe 1.2.0.416 (address given),
**measured** = seen in the running game (run given), **derived**,
**unverified**. Tools: tools/re/setting-refs.py (an INI setting's object and
the functions whose code refers to it), tools/re/disasm.py,
tools/re/sampler-phases.py.

## The INI's threading switches: which the exe reads at all (read)

Every setting is a static object (value at +0, name pointer at +4); a
setting whose value address is referenced only by its registration code
(the 0x009Dxxxx initialisers, the list at 0x009A9D44 and the 0x00A1xxxx exit
handlers) is read by nothing.

| Setting | Object | Readers besides registration | Verdict |
|---|---|---|---|
| bUseThreadedMorpher:General | 0x00B02D20 | none | **dead** |
| bUseThreadedTempEffects:General | 0x00B02D28 | none | **dead** |
| bUseThreadedParticleSystem:General | 0x00B02D18 | none | **dead** |
| iThreads:OPENMP, iOpenMPLevel:OPENMP | 0x00B05254, 0x00B0524C | none | **dead** |
| bUseBackgroundFileLoader:BackgroundLoad | 0x00B02DF8 | none | **dead** |
| bLoadBackgroundFaceGen:BackgroundLoad | 0x00B1210C | none | **dead** |
| bDebugFaceGenMultithreading:Debug | 0x00B120FC | none | **dead** |
| bUseThreadedBlood, bUseThreadedAI, bUseMultiThreadedTrees | - | the names are not in the exe | **not this build's** |
| iNumHavokThreads:HAVOK | 0x00B097D8 | 0x004D4A20, 0x004D5000 (copied to 0x00B2E2D4 where a cell's physics world is made), read by 0x0088AEB0 | live, see below |
| bUseMultiThreadedFaceGen:BackgroundLoad | 0x00B120DC | 0x00477ED0 (with the byte 0x00B120B4), 0x005268D0 | live: gates 0x00525A70 in the actor's 3D set-up (meaning unread) |
| bBackgroundCellLoads:BackgroundLoad | 0x00B08960 | 0x00444FB0 (the grid's move with the player) | live |
| bLoadHelmetsInBackground, bBackgroundLoadLipFiles, iAnimationClonePerLoop, iPostProcessMilliseconds* | | 0x004788E0 / 0x0047BC40; the actor update 0x00603CA0 and three more; 0x00475D80..; the IO manager's 0x00433590 | live (the loader side) |
| bUseBackgroundPathing:PathFinding | 0x00B15800 | ten pathing functions (0x0063A020 ... 0x00658DF0) | live |

## The threads the exe creates (read: every code reference to the imports)

CreateThread (IAT 0x00A280F8) is called from four functions:

- 0x0047CFD0 (caller 0x0042FA10): a thread object's start, entry
  0x0047CF30, "Could not create a thread for background loading" - the
  background loader's thread class.
- 0x00430E00 (callers 0x00434230, 0x00439C10): two semaphores and a
  suspended thread, entry 0x00430DE0 - the IO manager's task threads.
- 0x00410C40 (caller 0x005B5F20): the Bink movie's.
- 0x008BAF70 (through 0x008BAFD0 from the physics world's constructor
  0x0088AEB0): Havok's worker threads, entry 0x008BADF0 - a loop that
  waits (0x008F58A0), runs 0x00898C90(world, ...) and signals (0x008F58B0).

No other thread is created by the exe's own code (the CRT's and the
libraries' aside); `_beginthreadex` is not imported. The object at
[0x00B3F940] that RenderScene 0x0040C830 signals (a counter at +0x190, a
semaphore at +0x198; 0x00701AB0 / 0x00701AD0 in the frame update) is fed
through one of these; which is **unread**.

## Havok's threads (read, measured)

- **The switch is `iSimType:HAVOK`, not the thread count** (read): the
  setting object 0x00B11638 (image value 1) is handed to 0x008896F0 by
  0x005350F0, which maps it into the byte 0x00B2E2DC - 0 -> 1, 2 -> 2,
  3 -> 5, **4 -> 9**, anything else (1 included) -> 4. The physics world's
  construction info takes that byte as its simulation type (0x0088A4F0:
  cinfo+0x95 = [0x00B2E2DC]); the hkWorld's constructor 0x0089A230 copies
  it to world+0xB4 and builds the simulation by it (ten cases; unknown
  values fall back to 4). The wrapper's constructor 0x0088AEB0 creates the
  worker threads (0x008BAFD0(world, [0x00B2E2D4] = iNumHavokThreads) ->
  CreateThread in 0x008BAF70, entry 0x008BADF0) **only for type 9**.
  The live Oblivion.ini has iSimType=1 and iNumHavokThreads=1: the default
  simulation, no workers. (The image's own initial byte at 0x00B2E2DC is
  9; the setting overwrites it at start-up.)
- So iNumHavokThreads alone does nothing (measured, run -230119: Havok on
  the render thread 1.26 / 2.50 samples a frame on the road / with 60 NPCs
  against 1.01 / 2.37; weak run, see below).
- **iSimType=4 with iNumHavokThreads=3** (run obng-actors-count/
  20261109-230822, Oblivion.ini changed for the run only): the game runs
  the scenario to its end, no crash. Havok's samples on the render thread
  were **higher**, 1.95 / 2.56 / 3.08 / 3.48 a frame over the four steps
  against 1.01 / 1.35 / 1.82 / 2.37, and the road ran at 50 Hz instead of
  75. Not a result yet: another game was running on the machine in both
  Havok runs, and the crowd was not drawn in either (the scenario's
  flake). What the higher share is - the render thread stepping its part
  and waiting for the workers inside Havok, or the load - needs the
  repeat on a quiet machine, and the workers' own time (they are not the
  sampled thread).
- **The pair on the quiet machine** (2026-11-09 23:27-23:33, runs
  obng-actors-count/20261109-232709 with iSimType=1 and -232937 with
  iSimType=4 and iNumHavokThreads=3; the crowd drawn in both, the sampler
  by phase, samples a frame on the render thread):

  | step | frames in 20 s (1 / 4) | out of the pass (1 / 4) | Havok (1 / 4) |
  |---|---:|---:|---:|
  | road | 1500 / 1499 | 8.44 / 8.56 | 0.96 / 0.59 |
  | +20 NPCs | 878 / 895 | 12.54 / 12.50 | 1.14 / 1.11 |
  | +40 | 746 / 731 | 12.88 / 13.43 | 1.71 / 1.66 |
  | +60 | 319 / 326 | 17.08 / 17.29 | 2.19 / 1.99 |

  The multithreaded type runs without a crash and takes 0.4 of Havok's
  samples off the render thread on the empty road and 0-0.2 with the
  crowd; the frame count and the out-of-pass total do not move. **No
  gain worth a changed simulation**: Havok is 1-2 ms of the frame and its
  step here does not spread. The earlier loaded run's higher numbers were
  the load.
- Unread: what simulation types 1, 2 and 5 are; whether the engine's own
  callbacks (collision listeners, the character controller) are safe under
  type 9 on PC - the Xbox 360 build is the one that would have used it.

## What the frame does in sequence (read: re/functions/0x0040D800.md, 0x0040D4D0.md, 0x0040C830.md)

One thread runs, in order: input and the IO manager's post-processing ->
the world's time and animation -> sound -> the actor process manager
(AI: 0x00678510 and its low/middle/high process updates, each actor's
update with its ApplyAnimData) -> the player -> the grid's move -> the
actor processes' time step 0x0067ACA0 -> sky and weather -> the scene
node update -> the render routine 0x0040D4D0: RenderScene (cell pre-pass,
actor shadow maps, the scene pass, first person, image space) -> the
interface -> present. Havok's step is planned at the top
(PlanHavokSteps 0x00889810) and run from the actors' side.

Measured where the render thread's time goes outside the scene pass
(sampler by phase, run obng-actors-count/20261109-183942, samples a frame,
the empty road -> 60 NPCs): game code (actors, AI, scripts, cells) 1.8 ->
4.8; NiMain (scene graph, animation) 0.6 -> 2.9; Havok 1.0 -> 2.4; ntdll
0.7 -> 1.3; CRT 0.25 -> 0.7. No single function above 0.9; the largest
are the heap's slow path 0x00402480 (+0.8), 0x0070AC00 (+0.66), the
controller walk 0x0047C930 (+0.6).

## What this says so far (derived)

- The engine's own parallelism on this build is the loaders (cells,
  helmets, lip files, FaceGen set-up, pathing requests) and, possibly,
  Havok's workers. Morpher, particles, temp effects and OpenMP are
  switches without readers: setting them does nothing.
- The cheapest candidate for real parallel work is Havok's existing worker
  path, and it is two INI lines ([HAVOK] iSimType=4, iNumHavokThreads=N):
  no code of OBNG's - and measured it gains nothing that shows in the
  frame (the pair above). The engine has no cheap parallelism left to
  switch on.
- Everything else (the actors' AI and animation beside the scene pass) has
  no existing mechanism; it would be OBNG's own, with the scene graph's
  readers and writers to prove apart - large.

## The actors' frame, timed (measured 2026-11-10)

Step timers on the actors' pipeline ([Probe] ActorUpdateTiming, the
original skeleton update, run obng-actors-count/20261110-095916, ms a
frame, 5 -> 60 -> 80 -> 100 -> 117 actor updates a frame):

| step | 5 | 60 | 80 | 100 | 117 |
|---|---|---|---|---|---|
| ProcessManager::Update 0x00678510 | 0.14 | 3.0-3.5 | 4.8-5.1 | 8.2 | 9.2-10.0 |
| of it actor updates 0x00603CA0 | 0.08-0.14 | 2.5-2.9 | 4.1-4.3 | 6.8-6.9 | 7.6-8.4 |
| of them ApplyAnimData 0x00471F20 (original update) | 0.04-0.07 | 1.2-1.3 | 2.1-2.2 | 3.5-3.6 | 3.8-4.3 |
| of them 0x00471C00 | 0.03-0.04 | 0.33-0.39 | 0.37-0.44 | 0.60-0.66 | 0.74-0.78 |
| of them the animation step 0x00603500 | 0.01 | 0.01-0.02 | 0.14-0.16 | 0.46-0.47 | 0.49-0.59 |
| UpdateHighProcesses 0x00673C10 | 0.09-0.13 | 0.10-0.12 | 0.11-0.13 | 0.21-0.23 | 0.17-0.19 |

The process manager's update is the crowd's cost outside the scene pass:
0.14 ms on the empty road, 9-10 ms with 117 actors. The actor updates come
from the loop over the high actors 0x00677EC0 (the manager's fourth call),
not from 0x00673C10. ApplyAnimData is half of an actor's update with the
original skeleton update and about a third with the route (22-24 us an
actor); the other half - AI, movement, 0x00471C00 - is 40-47 us an actor
and has not been looked into. 1.5 ms of the manager's update is outside
the actor updates.

With the actors' batch (docs/subsystems/actor-batch.md, run 20261110-
101048, the route on): 97 skeleton updates a loop are 2.15 ms of down
passes and 0.34 ms of upward passes and bookkeeping; the loop without them
4.4-4.6 ms. The down passes are what threads could share: at four threads
1.6 ms less at best with 97 actors, 0.3 ms with 34 (derived; the collision
objects' share, about 3 us an actor, stays on one thread).

## Inside the actors' loop: the character controller (measured 2026-11-10)

OBVR's sampler cut by the loop's clock readings ([Route] ActorBatch=1 with
ActorBatchTicks=1, tools/re/sampler-actor-loop.py; run obng-actors-count/
20261110-102647, the 4 950 loops with 90 and more skeleton updates
deferred, 14 807 samples). With the batch on the loop is the actors'
updates without their skeleton updates: 4.2 ms a loop. By area: Havok
63 %, the game's own code 17 %, the CRT 7 %, NiMain 4 %. The top functions
are Havok's convex collision: 0x0093C690 15.4 %, 0x00916C00 14.4 %,
0x008D1A30 7.3 % (under 0x0093F250, whose profiling label is "Gsk", under
the agents labelled "CvxList" 0x00902160 and "BvTree" / "NarrowPhase"
0x00908DE0 - read from the label strings in the functions). No function of
the game's own code is above 1.5 %.

The entry is the character controller's update 0x00896000 (its labels:
"Character movement", "update character state"; __thiscall(float*), RET 4;
proposal for the name), timed directly (run 20261110-103059, the route and
the batch on):

| actors in the loop | calls a loop | ms a loop | us a call | the loop | the skeleton run after it |
|---|---|---|---|---|---|
| 7 | 7.3 | 0.07 | 9.8 | 0.16 | 0.09 |
| 56 | 54-56 | 0.96-1.14 | 17.9-20.3 | 1.35-1.77 | 0.65-0.73 |
| 79 | 76-79 | 1.61-1.77 | 21.2-22.5 | 2.54-3.06 | 1.34-1.44 |
| 99 | 96-99 | 2.14-2.33 | 22.2-23.6 | 3.78-4.10 | 1.91-2.00 |
| 119 | 117-118 | 2.70-2.97 | 22.9-25.2 | 4.92-5.21 | 2.40-2.46 |

One call an actor and frame, standing or not (the scenario's NPCs stand);
the call gets dearer with the crowd (10 -> 25 us: more neighbours to test
against). It is 55-60 % of the loop and more than the skeleton updates:
the largest single item of the actors' frame. What it does per call
(linear casts of the actor's shape against the world, the state machine's
update, the contact handling) has been outlined, not read
(re/export 0x00896000, 0x00896000-0x00897035).

### The character controller's parts (measured 2026-11-10, run 20261110-105549)

Read in 0x00896000 (the decompiled text, the calls checked in the
disassembly): per update the support probes 0x00891780, the proxy's support
check 0x008AE890 (-> 0x008AE100), the state machine's update (virtual
+0x18 of the object behind +0x1EC), then the integrate wrapper 0x008902B0
(-> the proxy's integrate 0x008AD7D0, labels "updateCharacter",
"InitialCast", "CastMove", "UpdateManifold") - which the engine itself
leaves out when the actor counts as not moving (the displacement asked for
and the velocity zero within 0.01 / 0.001; bit 3 of the flags at +0x1F4 is
"moving") and the proxy's manifold ([[this+8]+0x74], entries of 0x30
bytes) equals the copy kept at +0x3BC/+0x3C0 (at most five entries)
within 0.001: then the velocity is zeroed and the integrate skipped
(0x00896AC9-0x00896BC2). The support check runs regardless.

Per update inside the loop:

| | 5 actors (the road) | 80 | 134 |
|---|---|---|---|
| the update | 12.0 us | 21.1 | 23.1-24.2 |
| support check 0x008AE890 (every update) | 2.7 us | 9.1 | 9.6-9.9 |
| integrate 0x008902B0, averaged over all updates | 4.1 us | 10.4 | 11.8-12.6 |
| share of updates that integrate | 100 % | 81 % | 69-74 % |
| counted as moving | 39 % | 79 % | 67-73 % |
| Gsk agent 0x0093F250 calls | 0.1 | 21.1 | 24.8-25.9 |
| BvTree agent 0x00908DE0 calls | 1.2 | 1.3 | 1.1 |
| manifold size, mean | 1.2 | 1.7 | 1.8-1.9 |

What the crowd adds is convex tests against the neighbours: 25 Gsk calls
an update for a manifold of two contacts, where the road has none; the
static world (BvTree) stays at one call. The scenario's NPCs are not a
standing crowd: two are placed on each spot and they have their packages,
so two thirds of them count as moving. Which bodies the 25 tests are
against: see the next section - the sentence "against the neighbours" above
is wrong for four fifths of them. A standing actor whose integrate the engine skips still pays the
support check, about 10 us in the crowd.

### What the Gsk tests are against (measured 2026-11-10, run 20261110-110357)

The Gsk agent 0x0093F250 is cdecl with the two bodies first; a body's
parent chain ends in the collidable, whose layout the raw dumps show
(measured, 24 dumps): +0x00 shape, +0x04 shape key, +0x08 motion, +0x0C
parent, +0x10 owner offset (-20), +0x14 broad phase id, +0x18 type byte (1
entity, 2 phantom) with the owner offset and the quality, +0x1C the filter
info (low byte the layer, high word the group). Body A is always the
character's own phantom: type 2, layer 0x14, shape type 9, no parent.

Body B over the whole run (12.6 M tests): type 1 (an entity) 86 %, type 2
(another character's phantom) 14 %; the tested shape is type 6 at parent
depth 1 in 80 % (the agent's own special case at 0x0093F2D3, a triangle of
a container shape - derived from Havok's shape types, unverified) and type
9 at depth 0 in 19 %. Every entity among each window's most frequent
filter values is 0x00010011: layer 0x11, group 1 - the ground the placed
NPCs stand on.

So about 19 of the 24 tests an update are the character's shape against
triangles of the ground under it, in the two casts of an update (the
support check and the integrate), and about 4 are against other
characters. The crowd is not what makes the update dear; standing on that
ground is (the five actors of the road window have 0.1 tests an update -
where they stand has not been looked at). The earlier reading "25 tests
against the neighbours" is withdrawn, and with it the idea of filtering
them out: these are the contacts the character stands on.

## Could the update of frame N+1 run beside the render of frame N? (read 2026-11-12, two reading passes)

Read in the instructions (tools/re/disasm.py) where marked R, else in the rea-all pseudocode (Rp); the costs are the
Market District's (run obng-profile-market/20261112-195635, OBNG's [Timed] lines, ms a frame): the frame body 18.0, the
render 0x0040D4D0 9.2, the update around it 8.8.

**The render side reads and writes more than the scene graph:**
- the process manager's list +0x60 (0x00B3BD00): the actor shadow step walks it through 0x006747C0, which also trims it
  past iAINumberActorsComplexScene (0x00B36CD0) and frees the nodes (R 0x006747DF-0x00674809); the update fills and
  sorts the same list (0x00674820 at 0x0067483C R, 0x0067A230 Rp);
- the light graph every frame: dead lights dropped, sorted and rescanned (0x007C78D0), the moved geometry relit
  (0x007AD270 -> 0x007C7050 -> 0x007C6100), the pass caches freed and rebuilt (0x007D85D0), the bound-moved bit 0x80 of
  a geometry's flags set (0x007AD270) - while the update adds lights (0x007C6AE0 from five places) and rescans them
  (0x007C6FF0 from the actor update 0x00603CA0 at 0x00604247 R);
- the app-culled bit of node flags set and restored (the first-person node, the sky root, the node groups through
  0x00442A30, NiLights, the grid's outer ring 0x0049BEF0) - a read-modify-write of the word the update writes too;
- game logic inside the render: the water pre-pass 0x0049E880 plays a sound (0x006AE0A0 at 0x0049EE0E R) and loads
  textures (0x00442890 at 0x0049EEE1 R), sets the current water 0x00B35220 and the underwater flag; the canopy timer
  0x00543A00; the interface's tile update 0x0058FBA0; TimeInfo's fixedStepMs written at 0x0040D7A3..B7.
- **Gamebryo's parallel update manager is in the binary and never used on PC**: [0x00B3F940] (NiParallelUpdateTaskManager by
  the RTTI beside it, re/symbols/xobse.csv) is waited on in 0x00404D60 (RenderScene with 3 ms, 0x00701AB0 with INFINITE,
  the UI pass) and fed by particles (0x007493D0) and two more; 22 code references, all loads or compares and one store
  of 0 in the teardown; the address is in .data's uninitialised part (R). Derived: it is never created.

**The update side writes what the render reads, nearly all of it** (ms a frame):

| Part | ms | Writes render-visible state |
|---|---:|---|
| ApplyAnimData 0x00471F20 | 1.47 | the skeleton's world transforms and bounds |
| Actor::Update 0x00603CA0 itself | 0.17 | the root node's translate +0x54..+0x5C and rotation (0x00604192, 0x006040CD, 0x00604227 R); the carried light's rescan (0x00604247 R) |
| 0x00471C00 | 0.36 | a hidden actor's world bound (0x00471EE5-F7 R), the controllers (0x00471E15 R) |
| AnimStep 0x00603500 | 0.55 | the spine twist's bones (Rp); the look target pick is logic |
| the high loop's own work, UpdateHighProcesses | about 0.9 | the shadow step's list (0x00674820), process level changes 0x0067B260 |
| selected nodes 0x004D4970, the references' animation 0x004CCC50 | 1.16 | world data, controllers, bounds (the references' node writes partly unverified) |
| the player, the camera 0x0055FA50, the grid move, sky, temp nodes, MagicProjectileRoot | in the 2.3 of 0x0040D800's own time | the player's update, the shader manager's camera, cell attach, app-cull, Update 0x00707370 |
| AI slots (slot 4 0x0063A210, slot 3 0x0063BA30, slot 8 0x00643640), detection 0x005F6540, the character controller 0x00896000 | 0.3-1.4 | none seen; slot 4's callees unread, they can reach equip, spells, disable and level changes (U); whether the controller writes a node is U |
| sound 0x006AE860, Havok's step 0x004CCCE0, input | 0.35 | none seen |

**Verdict (derived):** without separating anything about 0.35 ms of the 8.8 could run beside the render. Splitting the
per-actor update 0x00605770 into a logic phase (AI slots, detection, the target pick) with a queue for its 3D side effects
(class B: an actor's AI then sees the others' state of the frame before), plus a per-frame copy of the shadow step's list
and its predicates, the camera and fixedStepMs, would add about 1.2 ms, up to 2.3 ms if the character controller and the
references' animation write no node - large work with real risk (scripts run from the AI can touch anything). The other
6.4 ms overlap only behind a full render snapshot: double-buffered world transforms, bounds, skin palettes, light lists
and the interface - an own renderer in all but name, huge. The structural overlap is not the large lever it looked like.

## The main loop sleeps for the path builder (read 2026-11-30)

- **0x00498EE0(ms, now)** (R): the game's sleep wrapper. With `now` set it calls Sleep(ms) at once (the lock's retry
  loop 0x00496EA0 with the lock's own +0x100, the wait 0x00683490 with 1); without it it adds `ms` to a counter at
  0x00B350E8.
- **0x00498F00** (R: A1 E8 50 B3 00 ...): no arguments; when the counter is not 0 it sleeps for it, 20 ms at most
  (cmp eax,14h), and clears it. Called once a frame from the update step 0x0040D800 at 0x0040D893.
- **0x00683420** (R), called by the process manager's update 0x00678510 every frame when [0x00B3BF80] is set: when
  no path request is in flight (the object's +0x40 is 0) it starts the next from the queue (0x006829C0: the thread
  is named "PathBuilder" there); when one is in flight it calls 0x00498EE0(1, 0) - the one caller that asks for a
  deferred sleep - and then looks whether the request is done (0x0042FC20).
- So in every frame in which a path is being built the main thread sleeps a millisecond or more at the next update
  step, to leave the processor to the builder's thread: a habit of the one-core machines of 2006.
- **Measured**: Nadi's Windows captures of 2026-11-27 .. 29 have the main thread in NtDelayExecution under
  0x00498F1F for 0.02 - 0.26 ms a beat at the mean (OBVR's sampler, two samples a 4 ms; each sleep is a lump of a
  millisecond or more in one frame). Linux, `[Route] DeferredSleep=1`: Anvil's harbour 2 askings in 28 windows of 5 s
  (run obng-profile-anvil-harbour/20261130-101741), the tutorial's prison 118 in one run (-105443, with rule 2).
  Half rate after a long menu (docs/performance-backlog.md row 16) sleeps in the same place.
- **`[Route] DeferredSleep`** (DeferredSleepLogic.h, class B): 1 times the game's sleep, 2 clears the counter and
  sleeps nothing, 3 takes the summary's windows in turn. On (2) in both games since 2026-11-30. Not measured: a
  path's latency with and without the sleep (the builder has a processor of its own either way, derived), and
  the gain on Windows itself.

