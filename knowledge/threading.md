# Threads in Oblivion.exe: what exists, what the INI switches do, what the frame serialises

Status: knowledge, begun 2026-11-09 (the threading reading slice, first
pass). Marks: **read** = seen in Oblivion.exe 1.2.0.416 (address given),
**measured** = seen in the running game (run given), **derived**,
**unverified**. Tools: tools/re/setting-refs.py (an INI setting's object and
the functions whose code refers to it), tools/re/disasm.py,
tools/re/sampler-phases.py.

## The INI's threading switches: which the exe reads at all (read)

Each setting below has its value at +0 and name pointer at +4. Here
"dead" means no engine feature was found using the value beyond registration
and cleanup. Generic INI code and scripts can still access registered settings.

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

### The eight multicore tweaks in the Nexus question (2026-12-20)

**Read** against the Steam PC 1.2.0.416 backup (MD5 cdd2f0c5eff198d4f26b7b5b54ce4930),
`tools/re/setting-refs.py`, the instructions and the local matching decompilation.
The [guide linked in the question](https://en.uesp.net/wiki/Oblivion:Ini_Settings#Multi-core_CPU_tweaks)
lists the eight values. The executable determines which apply to this build.

- **Read.** The shipped `Oblivion_default.ini` includes `bUseThreadedBlood=0` (line 61).
  Its name is absent from the EXE in both ASCII and UTF-16. The same file has
  `bBackgroundPathing=0` (line 283), the older name without "Use".
- **Read.** The current `bUseBackgroundPathing` byte at 0x00B15800 starts at **1**.
  At 0x0064CECC a zero branches to 0x0064CF3A. With the flag set the path goes
  through the path builder (call at 0x0064CF07 to 0x006836E0). See
  `re/tes4decomp-public/src/Oblivion/Pathfinding/PathBuilder.cpp:100-108` and
  `Oblivion/AI/MiddleHighProcess.cpp:3195`. **Derived.** The guide's zero default
  does not describe this build. Setting it to 1 can undo a user override.
- **Read.** The apparent file loader reader in `TESShared/FileIO/FileFinder.cpp:432-445`
  is guarded by `OBLIVION_VERSION < OBLIVION_1_2_0214`. No corresponding read in .416.
  For `iThreads` (0x00B05254), the references at 0x009AD5A0, 0x009DB590 and
  0x00A18010 are registration and cleanup. The three registered `bUseThreaded*`
  entries above have the same pattern. Generic access includes the script command
  at 0x00514230 (`TESShared/TESScriptFunctions.cpp`).
- **Derived.** None of those five registered values sets a worker count here.
  For `iNumHavokThreads` the branch at 0x0088AFF7 matters (below). This is
  independent of the executable's large-address-aware flag. **Unverified.**
  Other builds and plugins that might choose to interpret these names themselves.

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


## The lock-free task maps release a task under its readers (read 2026-12-07)

Prior art: OblivionPerfFix's `TaskMapReadGuard` (`remastered-perf-fix-prior-art.md` 1). Read in the bytes of
Oblivion.exe 1.2.416 (llvm-objdump over the original, md5 cdd2f0c5...) and in tes4decomp (TESShared/IOManager.cpp
320 - 760, ModelLoader.cpp 6367 - 6935); every address below is in both.

- **Two families of code.** The IO manager's queue is `LockFreeMap<__int64, NiPointer<BSTask<__int64>>>` (vtable
  0x00A36514, named by the EXE's RTTI): node +0 key (8 bytes), +8 the task, +0xC next (bit 0 = the node's removal
  mark), 0x10 bytes. The 32-bit-key maps with counted values (queued references, helmets, idles, exterior cells,
  distant LOD) share one folded copy: +0 key, +4 the task, +8 next. A thread's interface (one per thread and map,
  from TLS): +0 the map, +4/+8/+0xC the addresses of its three hazard cells, +0x10 prev, +0x14 Current, +0x18 Next,
  +0x1C the retired list's head, +0x20 its count. The map: +4 the cells (max threads * 3), +0x10 the retire batch,
  +0x14 the interface manager (its +0 the max thread count). A task's count is at +8, its vtable slot 0 deletes it.
- **Functions (read).** 64-bit: Find 0x00432A60, FindValue 0x00432C30, DeleteNode 0x00432A00, scan 0x004328B0, GetAt
  0x00433180, GetFirst 0x00431E10, GetNext 0x00432ED0, SetAt 0x004331F0, RemoveAt 0x00433380, Remove 0x004334B0,
  destroy 0x00433110. 32-bit: Find 0x0043C070, FindValue 0x0043C220, DeleteNode 0x0043AB20, scan 0x0043A3F0, GetAt
  0x0043C5D0, GetFirst 0x00435D50, GetNext 0x00642BF0, SetAt 0x00643000, RemoveAt 0x004BD780, Remove 0x0043C630,
  destroy 0x0043C4C0. The scans are called only from DeleteNode, the DeleteNode inlined in Find and FindValue
  (0x00432BDF, 0x00432DD1; 0x0043C1E2, 0x0043C3C1) and the destroy (0x00433147, 0x0043C4F7); the DeleteNodes only from
  RemoveAt and Remove (0x00433457, 0x0043354A; 0x004BD852, 0x0043C6CA) - a byte scan of every `call rel32` in .text
  and the rea-all decompiles agree. No other function masks a node pointer of these maps (rea-all, `& 0xfffffffe`).
- **The hazard cells guard the node, not its task.** Every reader copies the task field with the NiPointer assignment
  (load, then `lock inc [task+8]`, 0x004348B0 or inlined) and tests the mark after it or not at all: GetAt at
  0x004331AE then 0x004331B9; GetFirst; GetNext tests before and after; FindValue copies Current's task at 0x00432CE2 /
  0x0043C2D2 before it even checks that Current is still linked. The writers: RemoveAt releases the task right after
  its mark CAS (0x004333FC - 0x00433423, 0x004BD7F7 - 0x004BD81E), while the node is still in the list; DeleteNode
  releases it again if set and writes the retired list's head into the task field (0x00432A2C / 0x00432A36); a
  replace releases the old task before it stores the new one (0x00433323, 0x00643121 -> 0x004348B0).
- **The races (derived, modelled in plugin/tests/TaskMapGuardLogicTest.cpp):** (1) a reader between its load and its
  AddRef while RemoveAt releases the last reference: the AddRef lands on a freed task; (2) a reader that loads the field
  after DeleteNode: it takes the retired list's link for a task and AddRefs it - the next retired node's link at +8
  bumped by one, a corrupt list for the next scan; its release later calls a key as a vtable; (3) a replace under a
  reader, as (1); (4) another thread's Find unlinks and retires a node between RemoveAt's mark and its release: RemoveAt
  then releases the link the helper wrote. The mod's fix (read the field, then the mark, skip when marked) narrows
  (1) and (2) but closes none of them.
- **Corrections to `remastered-perf-fix-prior-art.md` 1 (read):** no 64-bit caller uses SetAt 0x004331F0's replace
  (AddTask 0x00431FF0 passes false; the map's SetAt is virtual, no other caller found); `ExteriorCellLoader::
  QueueCellLoad` 0x004BE090 replaces in the 32-bit CellMap through 0x0043E430 -> 0x00643000. The 32-bit family's
  reader list there lacks GetNext 0x00642BF0 (copies like the 64-bit one) and FindValue 0x0043C220.
- **A weakness left alone (read, unverified in effect):** a reader's hazard store and its validating load are plain
  `mov`s (0x00432A97 then 0x00432AAE; no fence, no locked op), so on x86 the load may pass the store; a scan could miss
  a cell for a few dozen cycles. Node memory has the same window in the stock game; the fix below relies on the same
  cells and does not widen it.
- **`[Fix] TaskMapGuard`** (plugin/src/TaskMapGuard.cpp, TaskMapGuardLogic.h; class B; built 2026-12-07 on branch
  orpf-taskmap-1207, default 0, not run in the game): a task stays with its node until no other thread's cell holds
  the node. Both families patched as a whole: DeleteNode's entry; the two inlined DeleteNodes sent to it (a 10-byte
  call at block + 6); RemoveAt's release replaced by a call; SetAt's replace call replaced. At a retirement with no
  other cell on the node the game's DeleteNode runs (the same moment as before, a few instructions after the mark);
  with one, the node waits with its task in a per-thread list (16 per interface) and goes to the game's DeleteNode
  once the cells let it go; a replace exchanges the field in one locked step and lets the old task wait the same way.
  The retired list, the scans and every reader stay the game's. 1 = observe: the game's order, counting the removals,
  retirements and replaces that ran with another thread's cell on the node (an upper bound of the race: a cell is
  also set by a thread only walking past).
- **Gate (not run):** `TaskMapGuard=1` on the long ride and a cell-crossing scenario says how often the window opens
  (the summary's "with a reader" counts; 0 over a long run would make the fix moot for play). Then `=2` on the same
  runs: no crash, the "kept" count 0, "waited" > 0 if the window opened, the IO queue's frame times unchanged within
  noise (`--exclusive`, the same headset and rate both sides), and the peer sessions' regression scenarios.

## The loading thread changes the actor lists while the main thread walks them (2026-12-22)

- **Read:** each frame the main thread walks the process manager's lists (0x00B3BD00): `UpdateLowList` 0x00673C10,
  `UpdateMiddleLowList` 0x00673E90, `UpdateMiddleHighList` 0x00674200. Each loads the next node before it updates the
  actor. `ReferenceProcessList::RemoveReference` 0x0067B320 frees the actor's node, or for the first actor the second
  node, whose content moves into the first. `AddReference` 0x0067B260 and it take no lock.
- **Measured:** a cell loading in the background applies the save's changes on the loading thread, and
  `Actor::LoadGame` 0x006022F0 and `FinishInitLoadGame` 0x00602A70 move actors between the lists there. 12 removals fell
  into a walk of the low list in six flights. When the removed node is the walk's next one, the game crashes: three of
  three forced cases, one of them without OBNG.
- **Consequence for a rebuild:** code that walks these lists, or updates actors on several threads, must expect
  the loading thread to change them. EngineCrashFixes' `ProcessListWalk` makes the two list functions take turns and
  keeps removed nodes until a walk is over; it patches all three walks' entries, both functions' entries and the calls at
  0x0067B3C9 and 0x0067B3EA. A route of OBNG's at one of these places makes it refuse, and the crash is back.
  Today only the step timing in `plugin/src/FastSceneUpdate.cpp` patches one (0x00673C10), a probe that is off.
- Runs and addresses of the crashes: [the 0.2.0 check](release-0.2.0-check.md#a-crash-on-the-flight-in-both-versions).

## Background path backlog after the menu closes (2026-12-29)

**Read** in Steam 1.2.416 and PC1.2.1 PathBuilder and ProcessLists.
`BuildPathForActor` 0x006836E0 takes a reference, cell, world, three destination
coordinates and an immediate flag. `CheckPathForActor` 0x00682820 writes
the success byte at 0x006828C3 only when a result exists. A false return
means pending. `RemovePathForActor` 0x006826D0 can end that wait without
delivering a result. The builder counts the two maps at +1C and +2C at
0x00682ACA. They include work in flight at +40, also read at 0x0068342D.
`UpdateProcessLists` 0x00678510 calls `UpdateBackgroundPathing` 0x00683420
at 0x0067852A before the process lists. `BuildThePath` 0x00682450 also runs
on a worker.

**Measured** on aa06a5a, DLL 118ed0cf38f3f754, arena50 a91a32bfd4dfb0ad,
20261229-033250-slot1. Exclusive 1280×800 desktop, OBVRHarnessTall, no
SteamVR, stock DLC. INI 6297c62338514a15 with ArchiveInflate=1, PaletteRows=2,
PaletteRowsAlternate=1, PathQueue=1 and Memory=1. The script finished. The
runner failed only the three headset checks with rendering to eyes disabled.
`path_queue.py` took complete summary windows and timed overlapping calls
individually. Never sum them to estimate frame cost.

| Observation | ready to wave50 | opening50 to check50 |
| --- | ---: | ---: |
| Complete windows / seconds | 18 / 17.728 | 106 / 107.154 |
| Requests / identical while waiting | 125030 / 119059 | 8533 / 0 |
| Pending checks / successes / failures | 119981 / 5049 / 0 | 0 / 8533 / 0 |
| Pending removed / unmatched / lost | 922 / 0 / 0 | 0 / 0 / 0 |
| Peak queue / in-flight samples / updates | 483 / 499 / 2101 | 0 / 0 / 3914 |
| Worker builds / total ms | 500 / 161.526 | 0 / 0 |
| Request total / longest ms | 76.322 / 0.3594 | 45.216 / 0.0655 |
| Check total / longest ms | 35.432 / 0.0963 | 26.254 / 0.0560 |
| Update total / longest ms | 10.735 / 0.0601 | 5.348 / 0.0965 |
| First request to success, mean / longest ms | 220.5160 / 4634.3334 | 0.0088 / 0.0865 |

**Measured** at QPC 610982702081..610992746894 spanning `there`
(610986762794, CloseAllMenus), 25069 requests, 23944 exact repeats while
waiting. The entire first column had zero sampled high-priority entries
and zero updates entering with a nonempty queue and no current path. The
second column had 162486 removals costing 30.591 ms in total.

**Derived** from those windows, a large burst of nonurgent requests waits
between main-thread turns. A completed worker can be waiting for collection
while the main thread handles actors. Repeated polling is inexpensive per
call. The seconds above include waiting for the consumer, successful checks
without a pending wait and time before a summary boundary. They do not measure
the duration of an individual path search. No evidence here of a background
path bottleneck during the settled melee. **Unverified** outside this save
and map, including navigation changes supplied by mods.

## A second opportunity for completed paths (2026-12-29)

**Read** at 0x00678516, 0x0067852A and 0x00678677 and independently
in PC1.2.1 ProcessLists, PathBuilder and BackgroundLoader. The normal
path turn runs before actor processing. After `UpdateHighList` 0x00677EC0
the main thread still owns the handoff. At 0x00683420 a running builder
requests a deferred millisecond through 0x00498EE0, polls 0x0042FC20,
completes via 0x00682950 and can start the next job at 0x006829C0.
0x0042FC57 tests the worker semaphore count at +2C. The subsequent
0x0042FBF0 may still acquire the OS semaphore. A positive count is a
readiness hint, never a bounded wait guarantee.

**Derived** from this and the menu burst above. Class B PathPoll in 1e33ee5
keeps the normal turn. At the high-list call site it passes through the
original arguments once, then rereads the same global manager 0x00B3BF80
(initialized at 0x0068307B). Skip a sleeping or replaced manager, high
priority work, fewer than two ordinary entries, no current path, a loader
outside the loading state, a missing worker or a nonpositive count. Mode 1
only counts opportunities. Mode 2 calls the original 0x00683420 at most
once more. Require an installed fixed DeferredSleep=2 to avoid adding
an actual delayed sleep, and ten matching signatures. No actor list walk,
path reuse or new thread. The actor list race and EngineCrashFixes sites
above are untouched.

**Measured** on the mapped Steam EXE, PathPollOracleTest compared
512 full calls and 5632 guarded controls, byte-exact per simulated turn.
It runs the original update, poll, semaphore path and deferred request
with deterministic OS, lock, actor and queue endpoints. All signature
refusals passed, as did 64-bit ASan and UBSan on the decision logic.
**Unverified** arbitrary interleavings and other mods altering the loader.

**Measured** on four exclusive runs of obng-queue-arena.txt 9661509e0a4ecb73,
OBVRHarnessTall, 1280×800 desktop, stand-in without SteamVR. DLL
2c2a49dad7f08aeb, INI 73d83567723b3444, PaletteRows=2, PathQueue=1,
OBNGFrames fda64c146b060421 throughout. A observes the stock schedule
(PathPoll=1), B permits the extra handoff (=2). Each script finished
without a crash. Each runner verdict failed only for three absent headset
lines. Path statistics use complete `ready:settled` windows. Frame
intervals use `there:settled`, zero skip, no active combat. Times in ms.

| Run on 20261229 | Mode | Peak / worker builds | Pending / success / cancelled | First to success mean / max | Ready / longest extra | Frames mean / worst |
| --- | --- | --- | --- | --- | --- | --- |
| 040600-slot1 | A | 481 / 510 | 121534 / 7376 / 907 | 153.001 / 4718.386 | 493 / — | 8.550 / 26.923 |
| 040712-slot1 | B | 482 / 491 | 59887 / 7010 / 485 | 85.585 / 2512.736 | 241 / 0.0332 | 9.032 / 21.304 |
| 040824-slot1 | B | 482 / 492 | 59225 / 7226 / 469 | 77.355 / 2335.331 | 243 / 0.0439 | 8.752 / 26.921 |
| 040936-slot1 | A | 480 / 503 | 119984 / 7207 / 923 | 156.091 / 4830.780 | 483 / — | 8.759 / 21.019 |

**Measured** on 22 complete windows per run, no lost, unmatched, failed or
off-main request events and no sampled high-priority queue. The two sets
of handoffs cost 2.9119 and 2.7149 ms total. First request to successful
check across all such pairs was 154.5283 to 81.4077 ms (−47.3%), maximum
4830.780 to 2512.736 ms (−48.0%). This includes immediate completions
and consumer delay. Work counts differ. Last windows reporting any backlog
ended within 5.720 s on A and 2.725 s on B after `there`.

**Measured** pooled mean / p95 / p99 / worst frame interval and misses
at 60 Hz. A 8.6533 / 10.8857 / 14.0035 / 26.9230, 3 of 2309.
B 8.8899 / 11.2237 / 13.8026 / 26.9212, 5 of 2248. Outside Swap averaged
4.1953 and 4.1965 ms. Restricting to intervals wholly within seconds
0–3 gave mean / worst 9.7304 / 26.9230 to 9.5378 / 26.9212. Seconds
6–10, after both queues emptied, gave 8.0381 / 14.3198 to 8.5026 /
14.4558. **Derived** a repeatable response improvement at this burst,
with no demonstrated gain in frame rate. Keep this experiment opt-in,
including after its class B gate. The source of the higher late mean
with no handoffs then is **unverified**. Do not extrapolate to busy
combat. In 310 complete three-second windows from market to done in
20261229-034837-slot1 (aa06a5a), none of 127844 samples had ordinary
work queued.

## Thread ownership during a split cell eviction, 2026-12-29

**Read** 1.2.0416, independently TES.cpp, TESDataHandler.cpp and
TESWorldSpace.cpp at PC1.2.1. TES::AddToExteriorBuffer 0x0043FED0
calls TESDataHandler::UnloadCell 0x00447BA0 at 0x0043FF68.
The coordinate lookup is 0x004EFE80. See the [original
investigation](background-loading.md#2026-12-07-cellevictsplit---the-evictions-unload-read-for-a-split-over-frames-observe-mode-built-the-split-not).

**Read** OBNG 4f62003, CellEvictSplit.cpp, mode 2. SplitLookup
read the count and busy flag before checking the thread. Even
worker calls searched the live array. FinishHeld replaced an element with the last one. UnloadEntry
read live fields from any calling thread. A non-loop eviction did
the normal unload, then charged its cost to the main loop's mutable
step budget. A timer thread could read partially updated counters.

**Derived** 0673acc (class B, same CellEvictSplit=2) leaves the live
list and time budget with the update loop. A worker unload goes
directly to the same original trampoline, with a separate count.
Only world ID and signed coordinates are published for diagnostic
lookups on other threads. A concurrent change can cost a diagnostic
sample. It cannot suppress the game's lookup. The live split still
finishes a held cell on the owner thread before the matching lookup.
Summary readers use a copy and skip an overlapping publication.
Mode 1, the older observation experiment, is outside this change.

**Read** PublishedWords has one writer, a release store per 32-bit
word and an acquire load per word in the reader. A reader seeing
any newer word must see at least that writer's invalidation at its
second generation check. No reader retries. Assumptions are serial
update steps on the main thread and fewer than 4294967295 new
publications while copying one snapshot. The 32-bit release object
for Lookup in 0673acc tests the publication word at +0x17..+0x1E
before GetCurrentThreadId at +0x24 and the live count at +0x38.

**Measured** CellPlacesTest on 32-bit Clang and x64 GCC with
ASan/UBSan and separately TSan. Membership and visibility matched
direct scans through eight slots, disabled, busy and empty states,
negative and extreme coordinates, repeated keys and removal by
replacement. Two readers observed only complete 25-word patterns
or no sample over 100000 publications. CellEvictSplitLogicTest
passed. **Unverified** a race in the game before this change,
another engine thread consuming a partly unloaded cell, and all
of the observe-only path's concurrency assumptions.

**Measured** on Deck, each run exclusive in slot 1. Stand-in Dream
Air at 4036x3376 per eye and 90 Hz, single pass, no SteamVR,
OBVRHarness, stock game and official DLC, noon flight towards
Anvil, grass 8000/7000. OBVR 16f19d0903a2b857, full-rate INI
71e5cabd9321a055 with summary timer on at 10 s. Initial 0673acc
run 20261229-054702-slot1 finished all marks but failed the export
expectation. It inherited the ring buffer. Of 84 evictions, three
spanned updates, all three finished, none remained. No frame times
from that run. Set Performance Ring=0 in obng-profile-ride-anvil.txt
for its required timed export. Both repeats used that same script
(64943b05317a4c06, staged as ride-once.txt) and passed.

| Build and DLL | 20261229 slot 1 | Work ms mean / p95 / p99 / max | Work over 11.11 ms | Interval ms mean / max |
| --- | --- | --- | --- | --- |
| 4f62003 e99503c2108759ea | 055443 | 20.714 / 44.922 / 56.492 / 87.065 | 2847/3054 | 26.497 / 88.886 |
| 0673acc e15ed4ebeebb83fd | 055111 | 20.850 / 45.128 / 56.913 / 82.507 | 2860/3041 | 26.614 / 89.116 |

**Measured** ride-frame-split.py from ride-30 to ride-120, excluding
three seconds after every mark. Both runs started at the same
logged coordinates and ended within nine game units, with 84
evictions each. The two exports had four and five immediate
releases, nine and thirteen actors released early respectively,
no held cells and no matching worker lookup. Average device busy
samples were 98.43% and 99.33%. **Derived** a concurrency safeguard,
with no demonstrated speedup or headset result. The earlier
execution of the held path is functional evidence only.

## Music worker startup and graph failure, 2026-12-29

**Read** 1.2.0416, independently AudioManager.cpp at PC1.2.1
0x006AB160, 0x006ACD10 and AudioManager::MediaUpdate 0x006AD030.
The calls at 0x006AB366, 0x006ACF46, 0x006AD216, 0x006AD4F8,
0x006AD806, 0x006ADB76 and 0x006ADD56 all use the same import
at 0x00A283C8. The game polls for a media event at 0x006AD999,
handles codes 1 through 3 at 0x006AD9AF and frees event parameters
at 0x006AD9CD. See the [battle audio measurements](combat-fifty.md)
for two graph builds on the main thread.

**Read** MusicAsync.cpp before a1e7ca5. A created thread was
sufficient to take over requests, even before apartment setup.
The worker ignored a missing or failed initializer. A synthetic
error gave zero as its first parameter and could be consumed
without all output slots. [CoInitializeEx](https://learn.microsoft.com/en-us/windows/win32/api/combaseapi/nf-combaseapi-coinitializeex)
allows both S_OK and S_FALSE. [CoCreateInstance](https://learn.microsoft.com/en-us/windows/win32/api/combaseapi/nf-combaseapi-cocreateinstance)
delivers the requested interface on success. [GetEvent](https://learn.microsoft.com/en-us/windows/win32/api/control/nf-control-imediaevent-getevent)
returns the code and two parameters. [EC_ERRORABORT](https://learn.microsoft.com/en-us/windows/win32/directshow/ec-errorabort)
carries the failure HRESULT in the first.

**Derived** a1e7ca5, class B. Only a successful startup publishes
the queue. Earlier calls, unsupported requests and allocation failure
use the imported factory directly, with the original arguments
and result. A failed startup closes the unused queue. A failed build
after takeover still reports one error, now with the failed HRESULT.
Missing output storage cannot consume that event. A successful
creation without a graph is treated as E_UNEXPECTED. Same INI key
MusicAsync=1. There is no new polling of the worker per frame.

**Measured** MusicGraphStartTest, 32-bit Clang and x64 GCC with
ASan/UBSan. All 640 combinations of request flags, readiness,
allocation and factory results matched, including exact fallback
call counts. MusicAsyncLogicTest covered the order of pending asks
and a single abort event. The build test below concerns startup,
not a failure of a real file or decoder.

**Measured** on Deck, two exclusive 1280×800 desktop slots on
20261229. OBVRHarnessTall, obng-armed-arena.txt 606185d3e086c3fc,
OBNGFrames fda64c146b060421 and OBNGArena dcb7b098fd14fe93 with
OBNG_ARENA_WAKE=1. Stand-in, no SteamVR. INI 07bdcf3c6aca40cb,
MusicAsync=1 as the only active route, ten-second summaries and
timers on 0x0040D800 / 0x006AE860. Both scripts completed. Both
desktop verdicts failed only on the absent headset lines. All seven
sites installed. Both fixtures found 50, zero script acknowledgments.
The independent counts rose from 25 and 24 to 50.

- 055817-slot1 used a separate copy of the release DLL, made by
  changing just the first byte of its single CoInitializeEx lookup
  string to N. SHA-256 prefix b42ea8458cc61a41. The worker reported
  8007007F. Four direct calls, zero queued, zero waits.
- 060124-slot1 used a1e7ca5 unmodified, 7dbbfc12b9532ebd.
  Five graphs built on the worker, no failures, waits or direct
  calls reported. Both battle tracks reached running state, after
  80.1 and 60.7 ms. Setup itself took 79.0 and 59.7 ms.

**Measured** timer summaries, including startup. Audio update
mean / maximum 0.2062 / 72.367 ms across 10595 calls with the
fault and 0.2053 / 9.939 ms across 10830 calls without it.
All 47 common seconds in matched.py had 50 active and targeting.
Intervals in ms, mean / p95 / p99 / maximum were
39.838 / 57.521 / 63.843 / 70.849 (1178) and
38.403 / 54.306 / 62.491 / 70.826 (1223). All missed 60 Hz.
The runs played different numbers of tracks. This tests the two
startup paths. It does not measure a gain from the new guard.

**Unverified** an actual COM failure during normal play, low memory,
a decoder error reaching the synthetic event in game, native
Windows audio and perceptual timing.

## Step timing for the hang and hitch observers, 2026-12-29

**Read** 1.2.0416. The main loop at 0x0040DF80 loads the main
object from 0x00B33398 at 0x0040F26A and calls Main::OnIdle
0x0040D800 at 0x0040F270. Independent match in Main.cpp PC1.2.1.
The game thread is the sole writer to the hook in StepHooks.cpp.
Before a77c76c the default HangWatch=1 and HitchWatch=0 still
queried the performance counter for every step. The release
object for HangWatch had the timer import at Step +0x1A and a
locked compare-exchange loop at +0x6B. The optional hitch observer
read the count and starting tick independently. Its next sample
could be several steps later.

**Derived** a77c76c, class B observer change. The installed
count-only path publishes a single main-thread counter to the
watch thread. Only the optional observer needs the timer. It
gets both fields in one PublishedWords snapshot, subject to the
same one-writer and generation wrap assumptions as the cell
observer. A capture crossing into another step is discarded.
Only adjacent starts give a complete duration. Missing a
boundary triggers one notification and drops the incomplete
duration. The original stall and sample limits still apply.

**Read** 32-bit Release object for a77c76c. The count-only entry
adds with carry and stores a single 64-bit count with MOVQ at
+0x28, then returns at +0x30. There is no timer, thread ID query
or locked read-modify-write instruction in that entry. The timed
entry still has the timer import at +0x39.

**Measured** StepProgressTest, Clang -m32 and x64 GCC separately
under ASan/UBSan and TSan. 100,000 count-only steps invoked the
clock zero times. 100,000 timed calls invoked it exactly once
each. A second 100,000-step writer overlapped a reader. All
accepted clock/count pairs agreed, and a failed read preserved
the caller's value. No start, skipped starts, a repeated count,
reverse order and wrap were rejected as duration endpoints.

**Measured** on c735047, 20261229-070108-slot1 PASS, exclusive
Deck run, no SteamVR. [Final C inputs](../docs/engine-results-2026-12-29.md#reproduce-the-final-comparisons)
with `fixed_view.py --single` (1a1523351ffadce2). Dream Air
stand-in, 4036×3376 per eye, 90 Hz, IPD 63 mm. DLL
1cbd16157c8cd585, INI fe84cb481590d2aa, StereoTraceConstants=1,
HitchWatch=95, HitchWatchFrom=75, SummaryTimer=1 and
SummaryEverySeconds=10. A functional run only.

**Measured** the hang observer started with its 10,000 ms
threshold and the timed observer logged 14 steps of 95.4–2475.8
ms, including loading. The 644 sample lines matched the per-step
counts. Each was ordered inside its step, from +75.1 ms at the
earliest. No missed-boundary warning, overlap or reversal.
For all six pairs of successive step numbers in the log, the
difference of start ticks reproduced the first duration to the
printed 0.1 ms. For example, 156 → 157 gave 2179.3531 ms,
reported 2179.4. No inference about unobserved short steps.

**Unverified** a real stall in this run, frequency of missed
boundaries under other scheduling loads and the cost per frame
of either observer.
