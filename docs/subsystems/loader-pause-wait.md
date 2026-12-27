# The main thread's wait behind the loader's running task (draft, 2026-12-10)

Nadi, 2026-12-10: "mach punkt 1 entwurf". A draft: what is known, the ways there are, the one proposed, and what
has to be read before a line is built. Nothing here is built.

## Why (measured)

- When the main thread misses a texture or a model in play, the game stops the loader for the load: the pause
  0x004322B0 waits, without a timeout, until every loader thread's running task has ended
  (knowledge/background-loading.md, "A cache miss off the manager's thread"). Ten callers: the texture load
  0x00442890, the model lookups 0x00439FF0 / 0x00439EB0, an actor's animation set up, the grid's move, the save game.
- The running task can be long: a head (QueuedHead::Run 0x00435300 - FaceGen's synthesis, with OBNG's body
  texture work in it) takes 15 - 40 ms. Caught 2026-12-10 (run `obng-profile-ic-flight-quiet/20261210-100207`,
  11.8 s): a spell effect's texture, the main thread 36 ms in the pause, a frame of 69 ms; 56 ms in a flight without
  a probe. 2 of about 10 flights that day; likely the frame of 78 ms of 2026-12-09.
- What exists against it: the grid's move asks for its pause ahead, on a helper thread (`GridMovePauseAhead`); the
  misses themselves are taken away where they repeat (`EquipModelKeep`, `MenuTextureKeep` with its second list
  since today, `BodyTexturePreload`). What is left is the first time a file is missed, and every miss no list
  knows of.

## What the pause is for (read so far, and what is not)

- Read: the pause counts itself (`iPauseCount` +0x20), and each loader thread stops before its next task
  (`iNumThreadsPaused` +0x1C, a semaphore and an event a thread; BSTaskManager.h). The resume lets them go on.
- Derived, not read: it keeps the loader's threads away from what the main thread's own load uses - the archives'
  file streams and their read positions, the model and texture maps while an entry is made.
- **Not read, and the first thing to read:** which of these a head's task touches, and where. If a head's long
  stretch is computing only (the synthesis from data already in memory), the main thread does not have to wait for
  it. If it reads files in the middle, only those places have to wait.

## The ways

| Way | What it does | Cost | Risk |
|---|---|---|---|
| A. Fewer misses | more keep lists and preloads, as today | small each | none new; never complete |
| B. The pause does not wait for computing | the loader marks the stretches of a task that touch no file, map or shared stream; a pause that finds every running task inside such a stretch returns at once, and a task leaving its stretch while the loader is paused waits there until the resume | medium | a stretch marked wrongly is two threads in one file stream: a corrupt load or a crash, rare and hard to find; a missed wake-up is a loader that stands for ever |
| C. Heads on a thread of their own | the head's task is taken off the IO manager, so its pause never meets it | large | everything the task shares with the loader needs its own lock; the game expects the task's states and its cancel on the IO manager |

Proposed: **B, for the head's synthesis only**, after the reading says the synthesis touches nothing shared. A is
what was done today and stays. C changes who owns a task and is not worth a frame in ten flights.

## B in detail

1. **Read** (no code): QueuedHead::Run 0x00435300 and what it calls, by what it reads and writes outside its own
   task - files and archive streams, the texture map 0x00B35300 / lock 0x00B35380, FaceGen's caches 0x00B39C00 /
   0x00B39C80, the heap. The result is a list of stretches: computing, or touching something shared. OBNG's own
   parts of the task (FaceGenLoad.cpp, BodyTexturePremake.cpp) are already under its own locks and are read with it.
2. **The gate** (a pure logic unit with a test, as GridMovePauseLogic.h): a state a loader thread - `Working`,
   `Computing`, `HeldAtExit` - and the pause's count. Enter and exit of a computing stretch are OBNG's calls
   around the synthesis. The rules: a pause may return without waiting only when every loader thread is idle or
   `Computing`; a thread that leaves `Computing` while the count is not zero goes to `HeldAtExit` and waits on its
   own event; the resume that brings the count to zero sets those events. The game's own counters
   (`iNumThreadsPaused`, the semaphores) are left to the original for every thread that is not computing.
3. **The hook**: OBNG already replaces BSTaskManager::Pause 0x004322B0 for the grid's move (GridMovePauseAhead.cpp).
   The gate goes into that replacement, in front of the original's wait. The resume 0x00432350 gets its entry
   detour for the wake-up.
4. **Shadow first**: a mode that only counts - how often a pause meets a computing thread, how long it then waits,
   and whether the thread touched anything shared before it left the stretch (a check at the texture map's and the
   file read's entries on that thread). No behaviour changes. One flight, one ride, one town.
5. **On**, behind `[Route] LoaderPauseNoWait`, off by default until a long session ran with it; the hang watch
   knows the gate's event, so a loader that stands for ever names itself in OBNG.log.

## Read on 2026-12-10, after the draft: how the pause holds a thread, and where B can stand for ever

- **The pause is a semaphore a thread** (read: 0x004322B0, 0x00432350; GridMovePauseAhead.cpp's notes): a loader
  thread holds its pause semaphore [thread+0x20] while it runs a task, with a count beside it at [thread+0x18]. The
  pause takes every thread's semaphore - that is its wait - and the resume gives them back. So B needs no gate of
  its own: a loader thread that gives its semaphore back at the begin of a computing stretch, as it does after a
  task, and takes it again at the stretch's end, as it does before one, lets any pause through at once and stops
  itself at the end while the loader is paused. No wake-up of OBNG's can be lost: it is the game's semaphore.
- **A head's task is not one computing stretch** (read: QueuedHead::Run 0x00435300 is TESNPC::InitHead under
  BSFaceGenModelMap::DeleteCrit; the frame of run `-100207`): file loads (OBNG's "FaceGen load" stripes), the
  synthesis and the body's texture follow each other inside it. Only the synthesis could be a stretch.
- **Where it stands for ever** (derived from the above): at its stretch's end the loader waits for the resume while
  it still holds the head's locks - DeleteCrit for the whole task, FaceGen's data 0x00B39C80, OBNG's synthesis lock.
  A main thread that asked for the pause and then needs one of them waits for the loader, which waits for the main
  thread. The grid's move does that: it pauses, unloads cells, and a head model's deletion enters DeleteCrit. The
  original cannot get there, because its pause returns only when the task - and its locks - are done.
- **So B as drafted is not safe for every caller of the pause.** What could be: the semaphore given back only for
  a pause that is known to take none of the head's locks (the texture load 0x00442890 is the candidate: it reads a
  file and enters the texture map's lock), which needs the pause's side to tell its caller - and then the plain
  form above no longer does. Or the stretch ends in a wait with the head's locks released first, which the game's
  task does not allow from outside.
- **The counting needs no new code**: `[Probe] LoaderWaits` (LoaderWaitProbe.cpp) already times the pause, the IO
  wait and the texture load by caller. A few flights and a ride with it say how often a pause waits behind a head.

## What decides whether it is built

- Step 1's answer. If the synthesis reads files in its middle, B shrinks to the parts between the reads and may
  not be worth it.
- Step 4's counts: how many pauses a session really wait behind a computing head, and for how long. Today's figure
  is one kind of frame in 2 of 10 flights; with the second texture list on, each such texture is missed once a
  player's lifetime.
- A game that stands for ever (the loader never woken, or the two threads waiting for each other) is worse than a
  frame of 60 ms once: only killing it helps, and what was not saved is lost. The route ships only if the shadow mode's check
  never fires and a session of an hour with loads, saves and fast travel is clean.

## Cost

Reading: small (a slice of the head task). The gate with its test: medium. Shadow mode and its flights: small. In
all medium, with the risk in the concurrency, not in the amount of code.

## Counted on 2026-12-10 ([Probe] PauseWaits, three flights round the Imperial City)

Runs `obng-profile-ic-flight-quiet/20261210-115044`, `-115436`, `-115830` (other sessions worked on the machine;
counts hold, times may be long): 61 - 62 pauses of the loader by the main thread a session, 15 - 36 ms in all; 4
waited 1 ms or more; the only ones of 4 ms or more (6.8 - 23.5 ms) came 27 s before the flight, at the arrival in
the cell. **Inside the 90 s of the flight no pause waited 4 ms.** The caller the probe names is IOManager::Pause's
own wrapper 0x00432865 - one level too near; the caller above it is what a next version should keep.

So in travel the wait behind the loader is the rare case of 2026-12-10's 11.8 s, which the texture list now takes
away after its first time. Way B is not built: nothing in these counts would pay for its risk.

## Counted on the Steam Deck on 2026-12-27: no pause of 4 ms in play either

**Measured.** OBNG f35fddc7970373bd (2da8fa9), the player's INI with [Probe] PauseWaits and LoaderWaits, the game with its
DLCs and OblivionWalkers, stand-in headset 1280x800 an eye at 72 Hz, exclusive.

| Run | What | Pauses of 4 ms or more in play | Elsewhere |
|---|---|---|---|
| hitch-ride/20261227-132648 | 120 s of the ride towards Anvil, 18 cells | 0 (about 20 pauses, 0.1 ms in all) | 9 at the teleport to the start, the longest 80.6 ms |
| hitch-flight/20261227-133009 | the flight round the Imperial City | 0 | 3 before it |
| hitch-mix/20261227-133321, hitch-mixcap/20261227-134301, -134728 | 60 s of the ride, three fights (`tools/hand-scripts/obng-deck-ride-fights.txt`) | 0 | only at the teleports |

So way B stays unbuilt on the Deck as well.

**Read** (tes4decomp): in play the main thread pauses the loader from TES::CreateTextureImage 0x00442890, ModelLoader::LoadFile
0x00439EB0 and ModelLoader::LoadKF 0x00439FF0 (IOManager::PauseIfNotInIOManagerThread): magic effects, decals, projectiles,
weather, bound items. BSFaceGenManager::CreateFaceGenHead makes up to nine head parts one after the other, each with its
model's and its texture's load between the computing, all of it under BSFaceGenModelMap::DeleteCrit (QueuedHead::Run
0x00435300). That agrees with the reading of 2026-12-10: a head's task is not one computing stretch.

**The Deck's long frames.** Two runs without HitchWatch, OBVR's capture: no beat with 40 ms of work or more in the ride or in
the first two fights; the longest 33 to 39 ms, in the ride mostly update. The third fight lies outside the capture.
The run with HitchWatch=40 had single steps of 210, 146 and 138 ms, with holes of 50 to 150 ms in which the watch took no
sample either; that the watch caused them is derived from the runs without it, not shown.

**What the Deck lacks is steady time** (work a beat, median, the two runs; 13.9 ms are there): the ride 10.8 / 10.8 ms, the
woods at -27 -3 before the fight 17.4 / 16.5 (render 10.6 / 9.9, update 6.7 / 6.4), the fights 20.3 to 23.1. The woods and
the fights run at half rate, 36 beats a second. How much of the render is waiting for the GPU is not known.

**Proton's helper xalia.exe** (started by default) takes 14 % of a core beside the game; `PROTON_USE_XALIA=0` takes it away.
One pair of runs: the fights' work 21.95 -> 20.30 and 23.11 -> 22.60 ms, the ride's 10.80 -> 10.77. Too little for a
statement; four runs in the woods later the same day show no gain (docs/performance-backlog.md, "the woods at -27 -3 on the
Steam Deck taken apart"). winedevice.exe (31 to 33 %) and wineserver (20 to 25 %) stay without it; what they do is not known.
