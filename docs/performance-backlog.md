# Performance backlog

The aim (Nadi, 2026-11-10): at least 90 fps at 90 Hz on the Dream Air at
its resolution with every in-game detail option at its maximum, and beyond
that everything that can be had. The large items go first, ranked by their
share of the frame in an ordinary scene; what is put back because it is
small is listed here, with what was measured, so that it is picked up at
the end and not found again. Classes A, B, C: AGENTS.md.

## Open levers and release prerequisites (2026-11-19, the list to work from)

State after FileFindCache, PoolPageRelease, LooseFileList, ArchiveLooseCheck and TextureLockSkip (all on in both
games, OBNG.dll 9b8ef08d). Linux numbers from the ride towards Anvil (ten cell crossings, stand-in headset at 75 Hz,
exclusive runs); the sections of 2026-11-19 below and knowledge/background-loading.md hold the runs.

### The cell crossing (what is left of its update step, 21 - 49 ms)

| # | Item | Class | Measured | Cost | Next step |
|---|---|---|---|---|---|
| 1 | The grid's move 0x00444FB0 spread over frames: the cells' attach 0x00444340 (3 - 12 ms, twice 15 - 19), its far grid update 0x00483D60, the cell attach 0x004441A0, the Ni updates 0x00707610 | B | the move 9.6 ms mean, 12 - 14 ms longest with every route on; at 90 Hz (11.1 ms) it misses a frame at every crossing. **2026-11-25, as played with OBVR's late pose wait** (knowledge/background-loading.md, "2026-11-25: the cell crossing as played"; missed beats counted at the pose wait's end): at 72 Hz 10 of 10 crossings miss no beat; at 90 Hz 6 - 8 of 9, the misses at the diagonal crossing (9.7 - 9.9 ms of update, then in three of four rides the nine new cells' first render 7.5 - 9.2 ms); 0.09 - 0.14 % of the ride's beats missed in all, 0.05 - 0.09 % without the beats the harness's pictures at the marks cost. `[Route] FarGridDefer` (the far grid's 1.3 - 2.5 ms a step later) measured A B A B at 90 Hz: it moves the peak to the next frame and gains no beat, off | large for what is left | **done for now**: what is left is one diagonal crossing's render, a pea; if it is picked up, the new cells' first render (what it builds on the first draw) is the place, not the update |
| 1a | **The grid's move ran after OBVR's pose wait** - answered 2026-11-20 (knowledge/background-loading.md "A cell crossing against the headset's beat"): OBVR's `[Render] LatePoseWait` (the wait at the render's entry) and OBNG's `[Route] GridMoveDefer` (the step's block with the move at the next step's start) both measured in one block | B / OBVR | crossings without a missed period 1 of 10 -> 5 - 7 of 10 with either; the late wait also takes the ride's frames over 14.5 ms from 119 - 125 to 42 - 47 | done | OBVR switches LatePoseWait on after its own gates; GridMoveDefer stays off as the fallback. What still misses: 9.8 - 14.7 ms of update before the wait at the dearer crossings - row 1 |
| 2 | The quest target's route through doors 0x0065D8D0: `[Route] QuestTargetDefer` (2026-11-20, class B, on in both games since 2026-11-20 11:30) runs the crossing's rebuild at the next step's start | 3.4 - 5.2 ms moved off every crossing; the crossing's longest frame 24.5 -> 22.2 ms mean; at 75 Hz still two periods (runs 20261120-095252 off, -095617 / -095942 on) | on in the games; it does not end the crossing's hitch alone: the attach and the eviction (row 12b) remain |
| 3 | 0x004D5BD0 (per cell in the attach) and the purge's 0x004A25F0 | open | 0.8 - 3.9 ms (twice 11 - 17) and 0.7 - 4.6 ms at every second crossing | open | a [Timed] round over their callees, as for 0x00665260 |
| 4 | The heap's lock 0x00B32B80: waits from the allocator's 0x00401AF6 / 0x00401D92 | C (a per-thread allocator) | 349 ms of waits a ride in 451 091 short waits, the longest 1.6 ms ([Probe] LockCalls, run 20261119-134406) | medium to large (the row "the engine's allocator replaced" below, put back on 2026-11-10, is the same item) | which threads contend, and how much of it falls in a frame's critical path rather than the loader's |
| 5 | The far grid's map scan 0x007B3A40 | open | 0.8 - 2.1 ms a crossing | small to medium | its callees timed |
| 6 | The heap's allocations 0x00401F00 at a crossing | A (fewer calls) or C | 1 - 2.5 ms a crossing, about 5 million calls a run | medium | who allocates most at the crossing |

### Elsewhere in the frame

| # | Item | Measured | Next step |
|---|---|---|---|
| 7 | Done as `[Route] BodyTexturePreload` (2026-11-19, class B, default on): the races' skin textures loaded at the loading screen and held; the main thread's waits for the loader in the ride 12 - 13 (102 - 134 ms) -> 0, frames over 50 ms 3 / 1 -> 0, the longest 68 - 867 -> 41 ms; the cost is 200 - 570 MB more address space (108 textures). **Mode 2, async, is not built**: the body build's loads moved to the loader's thread, the skin shown a little later; to be built later if the memory matters | knowledge/background-loading.md | the normal maps too since 2026-11-19 evening (frames over 40 ms in the ride 2 -> 0 - 1, the longest 66 -> 40 - 42 ms, but about 700 MB more address space: the body mod's female feet are 4096x4096, 38 files, 554 MB; Nadi decided 2026-11-19: keep it as it is, normal maps held, textures not shrunk; the long run (obng-long-memory, 15.5 minutes, nine cities) holds at 2.90 GB, peak 2.93 GB of 4.09, no growth). The horse's KF loads at 119.9 s: `[Route] AnimationPauseBatch` (class B, on in both games) waits once a setup instead of once a file, 64 - 67 -> 12 - 19 ms. Left in the ride: Havok steps of 31 - 54 ms at 53.6 s and 104.0 s (0x00893B90 / 0x008E4590), a menu's three textures (15 ms), a mod script (66 ms). Nadi's look in the headset (skins right after a load and with body mods); the memory with the Windows mod list; the 40 ms frames with nothing timed inside; async later |
| 11 | Done as `[Route] MusicAsync` (2026-11-19, class B, on in both games): the music's track start builds its DirectShow graph (RenderFile 27 - 28 ms under Proton) on a worker; the game gets a stand-in at once, the real graph 2 - 5 frames later; frames with GStreamer and the registry in the ride 2 -> 0 | runs 20261119-224946 (probe), -225818 / -230150 / -230602 / -230926 (on); knowledge/background-loading.md | Nadi's ears in the game; Windows' RenderFile cost unmeasured |
| 12 | **FaceGen's cache lock 0x00B39C00** - answered 2026-11-20 (knowledge/npc-arrival.md): the holder is the loader's thread, reading a head's .egm / .egt under the lock at the first find (8 - 22 and 5 - 51 ms) and holding it through the head's whole texture synthesis 0x005551C0 | knowledge/npc-arrival.md; runs obng-profile-ride-anvil-late/20261120-175137, -183808 (off), -185026, -185353, -185719 (on) | `[Route] FaceGenLoadOutside` (class B, on in both games since 2026-11-20 20:21): the main thread's waits gone in eight of eight rides (before one to six a ride of 2 - 19 ms), a long session passed. Next: Nadi's look, SteamVR, 90 Hz, Windows |
| 12c | **The body textures at a character's end** 0x0052D2C0: 0.6 - 1.6 ms an NPC (the synthesis and the texture's making 0x0054DA40), on the main thread | knowledge/npc-arrival.md "The body textures made ahead" | `[Route] BodyTexturePremake` (class B, built, off): on the loader's thread after the queued head. The first forms froze the game: Blockhead.dll's hook in 0x0052D2C0 reads the engine caller's stack, a call from OBNG failed its assertion (found with [Probe] HangWatch). OBNG calls with the engine's stack shape now: three rides passed, the main thread's 0x0052D2C0 80.5 -> 1.6 ms a run, characters' ends of 6 ms or more 9 - 10 -> 2 a ride. The ride's count of late frames does not show a gain (noise of twenty, other causes): a scenario with a fixed set of arriving NPCs is the next instrument; a long session passed; on in both games since 2026-11-20 20:21 for Nadi's look |
| 12d | **The animation set up** 0x004E3490: 2 ms an NPC without the body - 273 list appends that walk the list (0.3 - 0.45), 646 name allocations (0.3 - 0.4), 17 - 22 sequences (0.4 - 0.65), 323 lookups (0.1) | knowledge/npc-arrival.md "The animation set up" | `[Route] AnimationLazyAppend` (class A, verified: 9 203 appends against the game's walk, 0 mismatches; on in both games) takes the appends' walk. Left: 0x00475D80's loop rebuilt without the names' copy (class A, about 0.5 ms an NPC). The set up on the loader's thread is not the way: no run there for a queued character |
| 12e | **The menu's open** (from OBVR, on Nadi's word 2026-11-20): the interface's update 0x005821F0 2.4 - 5.1 ms at an open, 1.4 - 6.6 ms at a close - the UI sound read from its file at every play (0x006AC610, 0.5 - 2.7 ms at an open, 2.1 - 6.1 at a close), the inventory figure rebuilt at every open (0x00668D00, 1.0 - 1.2 ms), the inventory's refill (0x005AADC0, 0.7 - 1.2 ms with a small inventory); the session's first open 4.6 - 5.1 ms of 2D render once. With OBVR's late pose wait the open's frame is 0.8 - 1.3 ms late, without it the whole update | knowledge/menu-open.md; runs tablet-open-hitch-late/20261120-203805, -204037, -204517, -204750 | `[Route] SoundFileCache` verified (class A; 51 950 answers compared, 0 mismatches) and on in both games since 2026-11-22: a play from memory 0.28 - 0.53 ms, a file's first play as before. Left: the figure kept between opens (class B), the refill, the late frames after the open with the tablet on (OBVR's) |
| 12b | The cell buffer's eviction 0x00447BA0 between crossings: 6 - 26 ms in one frame, 4 - 6 times a ride, nearly all 0x004CB4D0 (every reference's 3D let go). Per frame (2026-11-20): 5 - 12 ms its own work plus 0 - 8 ms of heap lock waits (0x00B32B80 at the free 0x00401D92, the loader allocating); not the owner lock | runs 20261120-102908 / -103233 ([Probe] LockCalls' per-step waits, tools/re/step-lock-waits.py) | spread the unload over frames (one cell a frame, then a cell's references in slices; read first who may ask for an evicted cell again); the heap's contention is row 4 and would take off up to half **2026-11-20: `[Route] CellEvictionSpread` built and measured, no gain (placed references only: more long frames; actors too: the engine makes their 3D again); off. A frame's slack is the 8.8 ms before OBVR's pose wait; the pump's budget iPostProcessMilliseconds=5 packs 2 - 3 evictions into it. Measured: the budget at 1 (console) halves the long frames at the evictions, 11 / 15 -> 6 / 5 a ride; `[Route] TaskEndBudget` (class B) on in both games and OBNG's own default: long update steps with an unload 10.8 -> 5.8 a ride on average (3 - 5 in three of four rides at 1 ms, 11 in one; 7 - 14 at 5 ms). Left: cells whose unload alone is over the slack (many actors). knowledge/background-loading.md "iPostProcessMilliseconds".** |
| 13 | **A packed texture read on the main thread** (measured 2026-11-25): one update of 23 - 25 ms in every fight run at 90 Hz (66 s, as played and with the game's lighting) and at 110.7 - 110.8 s of the Anvil ride - zlib's inflate 0x007425A0 / 0x00745010 under the archive's read 0x0042C8E0 / 0x00430010 and 0x00760DA0, d3dx9_27 beside it (stack words, which can be stale); two missed beats each time. With it the fight as played misses 2 - 3 beats in 66 s (knowledge/lighting-passes.md, "The fight at 90 Hz") | which texture, and who loads it on the main thread (the caller above 0x0071B090); then the loader's thread or a preload, as BodyTexturePreload did for the body textures |
| 14 | **The Market District's main thread at 90 Hz** (measured 2026-11-26, knowledge/lighting-passes.md "The Market District and the Gold Road at 90 Hz"): standing 0.6 - 1.5 % of the beats missed, turning the head 6 - 10 %; the work between two waits 7 - 8.6 ms at the median, 10.5 - 14 ms at p99, with either lighting. The main thread works 78 % of the time, DXVK's command thread 27 %, the GPU is a third busy. The time is spread: DXVK's d3d9 1.1 ms a beat, OBNG.dll 1.1, OBVR.dll 0.5, the game's render code about 2.3 and its update about 2 (actors) - no single function. The Gold Road (at most 0.35 % missed) and the fight keep the beat. **By stage** ([Timed], 2026-11-26): the scene's cull and draw 0x0070C0B0 3.7 - 5.5 ms a frame (1 080 - 1 740 draws a pass at 2.7 - 3.2 us), the high actors' loop 1.15 - 2.1 ms, the rest 0.1 - 0.5 ms each | runs obng-profile-market/20261126-091755, -094843 (A), -092053, -092850, -095141 (B); timed -111905, -112534 (A), -112221, -112847 (B) | the next big item for 90 Hz in towns: the scene's draws (row 17; one draw for both eyes; fewer draws in a walled town), the actors' update on threads is not it (measured 2026-11-27, runs -092952, -093304, docs/subsystems/actor-frame-parallel.md "The Market District"): the loop is 1.33 - 1.41 ms for 26 - 29 high updates, and all that threads could take of it is about 0.7 ms (derived) for a small, a medium and a large piece of work. The misses sit close above the beat (17 of 33 and 11 of 28 less than 0.7 ms over), so any 0.7 ms off the mean takes about half of them. Seen and not read: one loop call of 46 - 50 ms when NPCs begin to talk, and one update of 83 ms ten seconds after the arrival, both in both runs |
| 15 | **The one pass is not instanced** (measured 2026-11-26): with the one pass the market's draw instancing groups nothing - 0 against 10 000 - 12 800 groups (31 000 - 41 700 records) a five-second window. Per draw it costs nothing measurable: 2.74 us a draw with either lighting in the timed pair (-111905, -112221); the 0.4 - 0.8 ms of render first read were the runs' spread | the same runs | put back: a pea. **Done anyway 2026-12-01** as part of row 22's instancing (`[Route] DrawInstancing=2` instances the one pass's SM3000/2/4/6 copies on DXVK): Market District at noon 0.42 - 0.48 ms a frame less, Anvil's harbour 0.17 - 0.22 ms; on in both games (OBNG.dll 585dcda4) |
| 16 | **Half rate after a long menu** (measured 2026-11-26): after a mod's message box held the world 14 s, the market runs at 45 Hz for about 3 s (render 6.9 + update 5.8 ms a frame), in all five runs; the update sleeps in the game's Sleep wrapper 0x00498EE0 under the lock retry 0x00496EA0 or the waits 0x00683420 / 0x00683490 | the same runs | which lock or wait, and why it holds after the pause: not read. **2026-11-30**: the sleep is read - the update step's deferred sleep 0x00498F00 for the path builder's thread, asked for by 0x00683420 in every frame with a path request in flight (knowledge/threading.md); after a long pause the requests queue up, which fits the three seconds (derived, not measured there). `[Route] DeferredSleep=2` skips it: on in both games, the market's half rate after the menu not measured again yet |
| 17 | **The occlusion culler leaves out 0 - 20 % in the market** (measured 2026-11-26): its tests end before the first blended record (mode 1), and in a town that is often an NPC's lower teeth, a notice or an easel early in the pass - then 40 - 60 tests a pass instead of about 300, and the scene costs about 1.6 ms more. Mode 2 (`[Route] OcclusionCullBeforeBlend=2`, see-through rectangles, built) keeps it working under the same crowd (16.5 % left out against 0.3 %, the eye pass 3.43 against 4.14 ms, alternating run -130747) **but fails the prison bars picture gate** (8.1 million clear-colour pixels): off | docs/subsystems/occlusion-cull.md "The tests cut short in a town, and mode 2" | **unparked 2026-11-30**: the prison's false cover is named (the gate's OverlayPlane01, a blended shape without a record) and seen by both modes now; mode 2 passes the prison gate and the harbour's pictures and is on in both games. In Anvil's harbour it takes 1.3 ms (standing) to 2.9 ms (walking) off the scene (run obng-profile-anvil-harbour/20261130-102449). Open: the market's pictures by day, Nadi's look |
| 18 | **Anvil's harbour with Better Cities** (Nadi's Windows sessions of 2026-11-28 / 29, the one place that falls to half rate; reproduced 2026-11-30 from Nadi's own save with the Windows game's view distances): on Linux the work between two waits 9.5 ms standing (render 6.0, update 3.4), 4.3 % of the beats missed, 37 - 41 % in the head sweep and the walk; on Windows 11.8 - 12.9 ms | the section "Nadi's Windows sessions of 2026-11-27 .. 29 and Anvil's harbour" below | the culler's mode 2 (row 17, deployed); then the wander's reference search (row 19); then the update's cells and scripts (0.74 and 0.26 ms) **2026-12-01 on Linux, as played** (culler mode 2, DeferredSleep, WanderSearch, the one pass instanced): the scene pass 5.2 -> 3.8 ms, about 7.2 ms of work a beat of 11.1 (run 20261201-112010) - Linux keeps the beat. **Windows not measured since**; Nadi's number with 585dcda4 decides whether rows 23 - 24 are needed |
| 19 | **The wander's reference search** 0x00446B90 under the high process's 0x006384B0 (measured 2026-11-30 in the harbour): 7 - 8 searches a frame, 0.35 - 0.40 ms on Linux and about 0.5 ms on Windows (the sampler: 0x0047F6F0 0.34, 0x004CBC20 0.11, 0x00480520 0.06), each one walks every reference of the cell or the loaded grid for a piece of furniture within 500 units (callback 0x0062EAA0, form type 0x20). **Read**: only one actor a frame may take its wander decision (the byte 0x00B3B935, cleared at 0x00677EC0's start); every other actor whose wander timer has run out still searches and throws the result away, and in the harbour all 7 - 8 come after the frame's decision in every frame - one actor that cannot start its path to a piece it chose (0x006384B0 at the branch before the search) takes the slot each frame | runs obng-profile-anvil-harbour/20261130-101741 ([Timed] ai:ReferenceSearch), -111653 (`[Route] WanderSearch=3`, the windows in turn: 0.345 - 0.391 against 0.000 - 0.001 ms a frame, 7 - 8 searches left out a frame); OBVR-performance-2-12 | **done 2026-11-30**: `[Route] WanderSearch=2` (class B, WanderSearchLogic.h) leaves out a search asked for after the frame's decision; on in both games. Open: Nadi's look at wandering NPCs. **Read 2026-11-30** (tes4decomp's names, the bytes with dumpbin): the actor that holds the slot is in HighProcess::ProcessWander 0x006384B0's furniture branch - movement complete, sit state 0 (+0x11D), pCurrentFurniture (+0x120) set and more than 60 units from FurnitureMarker.Position (+0x128) - which sets bWanderStarted 0x00B3B935 and calls SetupPathFinding (vtable +0x3DC, 0x0064CD60) at 0x006388D0; a false return (back at 0x006388D2, `je 0x006397A8`) returns and nothing clears the choice, and for a wander package with a radius of 60 or more the 20 s acquire timer is skipped (bSkipTimer). **Derived**: an actor whose path never comes holds the slot every frame for ever. SetupPathFinding 0x0064CD60 with background pathing is false while PathBuilder 0x006836E0 / 0x00682820 has the request pending, or once a finished path failed (InitiateMovementBlockedPackage, a fresh request the next frame) - **unverified** which of the two in the harbour. `[Route] WanderGiveUp` (class B, WanderGiveUpLogic.h, knowledge/npc-wander.md): HighProcess's slot 0x00A71BF0 (vtable 0x00A71814) wrapped, acting only at 0x006388D2; 1 counts the false returns per actor and logs a run longer than 3 s (a **guess**), 2 drops the choice then as the game's own reset leaves it, 3 alternates - **built, not measured**, default 0, not deployed |
| 20 | **The sound update's commits on Windows**: NtOpenKeyEx under IDirectSound3DListener::CommitDeferredSettings 0.04 - 0.38 ms a frame in Nadi's captures of 2026-11-27 .. 29, with `SoundCommit=4` (the summary's windows in turn - but the Windows game writes no summaries, so the turns measured nothing) | OBVR-performance-1-60 .. 3-7, the sampler by ntdll's exports | `SoundCommit=3` (one commit every second frame) on Windows since 2026-11-30; the ear is Nadi's |
| 21 | **Draws by size on screen** (measured 2026-11-30, `[Probe] DrawSizeCensus`): of the harbour's 1 570 drawn geometries a pass 57 have a bound radius under 4 px, 118 under 8, 258 under 16; 1 163 are 64 px and more. Leaving out the plain ones under 4 / 8 px (`[Route] OcclusionCullSmall`) took 0.13 / 0.23 ms off the standing scene | runs -103225, -103556 | put back: a pea, and it changes the picture |
| 22 | **The one pass instanced** (`[Route] DrawInstancing=2`, class C, built and deployed 2026-12-01, knowledge/draw-instancing.md "The one pass instanced"): mode 1 clean (138 107 copies), the picture gate in the harbour clean but for a walking guard | harbour 0.17 - 0.22 ms, market 0.42 - 0.48 ms a frame less (runs 20261201-102144, obng-profile-market/20261201-103314) | **widening it is a pea** (measured, run 20261201-110352, the splits line over the frame): the flushes cost about 90 draws a frame, the key's lights and specular fade about 50, the pass ids nothing - at about 0.65 us a draw at most 0.09 ms, and the order flushes cannot go. Not waiting at all: more render passes ~115, pass not predicted ~65, skinned ~55 records a frame. Open: Windows, Nadi's look |
| 23 | **A draw's cost in the harbour** (measured 2026-12-01, perf with tes4decomp's names, knowledge/render-thread-hardware-profile.md "Anvil's harbour, where a draw's time goes"): ~1 200 engine draws a frame; the engine 1.2 us a draw, DXVK 0.9, OBNG 0.5. The engine's 1.47 ms has no hot spot (the largest function 0.09 ms; state handling ~0.30, the one pass's setup ~0.15, culling ~0.2) | run 20261201-112010 | **a rebuilt draw path is put back**: at best 0.5 - 1 ms (derived) for a large rebuild |
| 24 | **The draw submission off the main thread** (the engine's draw calls and DXVK's d3d9 side, about 2.5 ms of the harbour's 3.8 ms scene pass, on a render thread of their own; class B) | derived from row 23 | the one large structural lever left for the scene, in two forms ("What could still be done" a1, a2): a device thread for the calls alone (~0.7 ms, medium to large) or the whole submission a frame behind (~2.5 ms, huge, a frame more latency). Only if Windows still misses beats after row 18's Windows number. First step: read with tes4decomp which structures the submission touches |
| 8 | One 252 ms stall in the present 0x007D7210 (run 20261119-132209, once) | once in eight runs | watch for it again; unexplained |
| 9 | The GPU: the Gold Road's grass drawn four times, the Market District's eye pass (9 ms) | 2026-11-16 and 2026-11-12 sections; **2026-11-26 at 90 Hz**: in the market the GPU is 33 - 37 % busy (nvidia-smi, RTX 4090 at 1.3 - 1.5 GHz) - not the wall, the main thread is (row 14) | after the main thread |
| 10 | Loads only: 6 143 FindFile calls for INIs a load (about 0.8 s), the first world frame's scripts (MOO, 130 - 160 ms) | 2026-11-19, 2026-10-25 (OBVR) | after the frame items |

### What could still be done (2026-12-01, ranked by what it could take off a frame)

Gains are derived unless marked measured; the rows above hold the evidence. Linux keeps 90 Hz everywhere measured;
Windows has not been measured since 2026-11-29, and its number decides how far down this list to go.

| # | Lever | Could take | Cost | State |
|---|---|---|---|---|
| a1 | A device thread: OBNG's Direct3D 9 calls queued and issued by a thread of their own (a proxy in front of DXVK, as DXVK's own command stream does behind it), the engine's setup staying on the main thread | about DXVK's 1.07 ms in the harbour less the recording, ~0.7 ms (derived) | medium to large: every call that reads back (locks, queries, render target reads, OBVR's interop) must wait for the queue | **counted 2026-12-01, not worth it** ([Probe] DeviceCallCensus, knowledge/render-thread-hardware-profile.md "The harbour's device calls, counted"): few real waits (~180 buffer locks a frame), but DXVK's d3d9 side already is a recorder before its own thread (~35 ns a call over ~30 000 calls); a second queue saves only the difference. Found instead: about half the calls are OBNG's own (eye switch, culler, instancing) - lever b takes them; the cheap part (GetViewport cached, SetStreamSourceFreq and SetTransform only on change) ~0.2 ms, a pea |
| a2 | The whole submission on its own thread, a frame behind the update (the engine's setup included) | up to ~2.5 ms (derived) | huge: a copy of everything a draw reads (transforms, properties, lights, shader state), and a frame more latency in the headset, against OBVR's late pose wait | not begun; docs/subsystems/render-prep-parallel.md (2026-11-14) kept the device calls on the render thread for these reasons |
| b | One draw for both eyes (the second eye in the backend): DXVK's half, the eye switch, OBVR's hooks and the view re-apply for the second eye | about a quarter of the scene pass (derived 2026-11-25 in the fight: ~1.9 of 7 ms) | large: the vertex programs or DXVK itself; touches OBVR | **ceiling measured**: 0.63 ms in the harbour (2026-12-03), 1.2 - 1.4 ms in the VR fight of fifty (2026-12-22, knowledge/combat-vr.md "What drawing could give back"); the first stage, `[Route] StereoTwin`, gained nothing because it switched the draw instancing off; the fix waits unmeasured on the branch `stereo-twin-1c` (docs/subsystems/single-pass-stereo.md, last section) |
| c | The EXE built from tes4decomp's source (a modern compiler, later x64 and threads) | unknown, possibly the largest | huge, and a licence question: tes4decomp has none and derives from Bethesda's and Havok's code | **Nadi's decision** (AGENTS.md); not to be started without it |
| d | A rebuilt draw path (row 23): one lean submission with its own state cache, the engine's layers and OBNG's hooks in one | 0.5 - 1 ms in the harbour (derived) | large | put back |
| e | A per-thread allocator for the heap's lock (row 4) | the crossings' lock waits (349 ms a ride, how much on the critical path unknown) | medium to large | not begun |
| f | The packed texture read on the main thread (row 13) | two missed beats in every fight run (measured) | small to medium | which texture, and who loads it |
| g | Instancing for the records that do not wait: more render passes (~115 a frame in the harbour), passes not predicted (~65) | under 0.1 ms (derived, 0.65 us a draw) | small to medium | pea |
| h | OBNG's own per-draw code (0.59 ms in the harbour: the eye switch 0.10, the culler's rectangles 0.12, the instancing's key 0.09) | 0.1 - 0.2 ms | small each | pea |
| - | The actors' update on threads | about 0.7 ms in the market (measured 2026-11-27) | small to large | parked by Nadi (2026-11-14); not to be proposed again |

### Before a first public release

- Windows measured (2026-11-26, Nadi's session, real SteamVR, the Dream Air at 90 Hz, OBNG.dll 155501cd with the one
  pass, OBVR.dll a2d66933; OBVR's ring captures OBVR-performance-2-5 and -3-4 in the Windows game folder, the two
  minutes before a save and before a crash, menu frames left out): 0.28 % and 0.16 % of the beats missed (22 of 7 850,
  13 of 8 363), CPU work between two pose waits 6.5 and 6.6 ms at the median (p99 9.4 and 10.7), the GPU's frame time
  by SteamVR (total_render_gpu_ms) 3.7 and 5.3 ms (p99 6.0 and 8.3), no dropped frame, 83 and 32 frames
  mis-presented, reprojection only as the async and motion modes' flags (12), never for CPU or GPU. Nadi: "flüssig,
  minimal ruckler selten, passt endlich"; the acceptance list 19 of 22 points passed, the quest marker not tested.
  Open from it: a crash at the jail transition (Oblivion.exe 0x005F4406, Actor::ProcessMagicEffect reading [eax+0x68]
  of what the NPC's process returned from its vtable slot 0x2D4, a freed object; called by Actor::UpdateVitals
  0x005FAAE0 <- 0x00678750 <- 0x004455E0 <- PlayerCharacter::ChangeCellAndPosition; the NPC 140045D6 of
  DLCSpellTomes.esp; no OBNG or OBVR code on the call trace; the first crash there in Nadi's crash logs - **fixed since
  2026-11-26 by Nadi's own plugin EngineCrashFixes, `[Fixes] StaleActionSequence` at 0x0064FFF0, in both games**;
  knowledge/stale-action-sequence.md has the cause; no case caught in either game's log yet), and mounted
  guards that came falling after a crime (cause not read: the game's placement of pursuing guards, or OBNG's far-actor
  rule, which lets an actor beyond 6000 units stand between its updates every 16th frame - one session with
  `ActorFarEvery=1` would tell them apart).
- A profile for players without OBVR (flat), and the Dream Air at 90 Hz in the headset.
- The class B gates: PoolPageRelease (a long run done, Nadi's look open), TextureLockSkip (Nadi's look at textures
  at crossings open).
- Other mods: SkyBSA checked (read, compatible with ArchiveLooseCheck); Mod Organizer 2's virtual file system untested
  with LooseFileList and ArchiveLooseCheck (the listing reads the folder through FindFirstFileEx); JALOD's LOD not
  installed yet (more far-cell loads at a crossing, unmeasured).
- A loose file added while the game runs is not seen by LooseFileList / ArchiveLooseCheck until the next start; say so
  on the release page.

### Harness and tools

- `obng-profile-ride-anvil.txt` pins `[Render] GameResolutionWidth/Height=4036x3376` itself: the ride renders the
  Dream Air's eye on purpose, also after OBVR's stand-in fix 2d22f2f (pulled 2026-11-19), so the rides stay comparable
  (measured: runs 20261119-145710 / -150035 still 8072x3376). Other scenarios with `--headset beyond` now render
  2568x2568; compare those only with runs of the same size.
- `tools/re/timed-spikes.py` reads only `frame:UpdateStep` spike lines; render-frame spikes were read ad hoc. Add a
  `--spike NAME` option.
- Never time RenderScene 0x0040C830's entry: OBVR's single pass hooks it, and a timed line there stops single pass
  (runs 20261119-131016 / -131340 FAIL).

## OBVR alone against OBNG as played: the release's numbers (measured 2026-11-30)

For OBNG's first release (docs/nexusmods-page.md): each place run once without OBNG.dll (moved out of the game for the
run; OBVR then draws its two passes, `Stereo=dual`) and once with OBNG.dll f5714a8d and the routes as played
(tools/as-played-ini.py), `tools/release/measure.sh 1`, 13:08 - 13:29. Linux, the stand-in Dream Air (4036x3376 an
eye) at 90 Hz, no SteamVR, the Windows mod list (73 plugins) and the Windows game's Oblivion.ini values, each run
exclusive, one run a side. Counted at the pose wait (tools/release/beats.py, the counting of
tools/re/ride-frame-split.py; the beats 0.8 - 2.6 s after a mark and menu frames left out). The run folders are in
artifacts/release/runs.txt, the numbers in artifacts/release/numbers.json.

| place, stretch | OBVR alone: frames a second, work a frame (median / p99), late beats | with OBNG |
|---|---|---|
| Anvil's harbour (Better Cities), standing 30 s | 44.5, 17.35 / 23.7 ms, 100 % | 89.6, 7.33 / 9.7 ms, 0.4 % |
| harbour, the head through eight directions | 42.2, 18.03 / 30.8 ms, 100 % | 88.4, 7.01 / 12.3 ms, 1.4 % |
| harbour, the pier out and back (the first two legs) | 43.9, 19.25 / 25.1 ms, 100 % | 89.7, 6.12 / 10.1 ms, 0.3 % |
| Market District, eight directions | 49.3, 14.66 / 27.3 ms, 78.7 % | 86.7, 7.97 / 13.8 ms, 3.8 % |
| Market District, standing 40 s | 52.4, 11.85 / 19.2 ms, 70.7 % | 87.6, 7.66 / 13.0 ms, 2.8 % |
| the ride towards Anvil, ride-30 to ride-90 | 89.4, 3.98 / 7.8 ms, 0.5 % (27 late beats, 366 ms lost) | 89.7, 3.17 / 6.7 ms, 0.3 % (15 late beats, 211 ms lost) |

- In the towns OBVR alone runs at the headset's half rate (every beat two periods long); with OBNG the work is 41 -
  68 % of it and the beat holds. On the open road both hold the beat on this machine (7800X3D, RTX 4090): what OBNG
  takes there are late beats at the cell borders, 27 to 15 in the minute.
- OBVR's capture reaches its record limit (262 144 events) after about 103 s at 90 frames a second, and its 110 s
  end before the harbour's last leg at 45: the walk counts its first two legs, the ride its middle minute, on both
  sides.
- The capture's `StartAfterSeconds` counts from the game's start, about 22 s before the hand script's first line
  (a capture asked for at 28 s began 6.4 and 7.2 s into the script).
- The film runs of the same day (tools/hand-scripts/obng-release-film-harbour.txt, `RECORD=36 RECORD_WIDTH=960`,
  every frame filmed, none dropped) run 0.5 - 0.8 ms a frame dearer with OBNG (the pan 7.84 ms against 7.0 - 7.3) and
  at 40 - 44 against 42 - 44 frames a second alone: the films' own numbers stand for the place.

## Fifty standing walkers in VR: what their update costs (measured 2026-12-27)

Steam Deck, both eyes for the stand-in headset, OBNG 7d513a1 with `JoinBodies=2` unless said, exclusive. Joining the
bodies took the walkers' render from 3.5 to 1.6 ms a frame; their update stayed at 3.7 (knowledge/asset-optimizer.md).

**Measured.** All of it is in ProcessManager::Update 0x00678510: 1.0 to 1.2 ms without walkers, 4.5 to 5.0 with fifty
(four runs, AI off). ms a frame, AI off:

| Part | ms | Calls | From |
|---|---|---|---|
| character controller 0x00896000 | 1.25 (2.1 with the AI on, walking) | 51 | the fine run |
| movement animation 0x00471C00 | 1.2 to 1.3 | 53 | the four runs |
| skeleton 0x00471F20 (`ActorUpdate`) | 0.97 to 1.00 (1.29 to 1.31 without `JoinBodies`) | 53 | the four runs |
| perception 0x006411E0, most of it line of sight 0x005F2820 | 0.85 to 1.05 | 2.4 | the four runs |
| UpdateHigh 0x00605770 itself and vitals 0x005FAAE0 | 0.5 | 56 | the fine run |
| package 0x0063A210 | 0 (0.2 with the AI on) | 51 | the fine run |

The fine run (`tools/hand-scripts/obng-walkers-update.txt` with its `-timed.ini`, one run) times 18 functions; its timers
cost about 1 ms a frame in all, most of it at the 3,000 calls of the interpolators, so the coarse runs' numbers are
taken where there are both.

**Read** (the vanilla files): a zombie's skeleton has 58 bones, and 0x00471C00 runs one NiBlendTransformInterpolator
(0x006CC3A0) for about each of them. No body part of the game's zombies is skinned to the 15 bones of the left hand's
fingers; the walk and the idle animation move them all the same.

**Derived.** Leaving these 15 out of the animation and the skeleton could take up to a quarter of both, 0.5 ms at most.
`ActorUnusedBones` (row "The loose skeleton's unused bones left out" below) covers the skeleton alone, by a list of
names of replaced skeletons, and showed no gain. Perception is being worked on in `codex/zombie-combat-deck`. The
controller's quick simulation is no way out: knowledge/complex-scene-switch.md, 112 ms with 200 walkers.

### The unused fingers left out (`[Route] ActorUnusedFingers`, measured 2026-12-27, off)

**Read.** The loop over the animated bones, BSTransCon::UpdateAllButTarget 0x0047C740, passes a bone by whose flags
(+0x18) lack bit 1 (0x0047C7FB). The engine switches that bit itself: HighProcess::EvaluateBoneLod 0x00635E20 calls
NiBSBoneLODController::SetBoneLOD 0x006FD5D0 with distance * 12 / (fLODFadeOutMultActors * iBoneLODDistMult), and the
zombie's skeleton has the fingers, hands and forearms (40 bones) in group 1, off from level 2.

**Built.** `UnusedBonesLogic.h`, `plugin/src/UnusedBones.cpp`: when the actors' route builds a body's order, the fingers
nothing is skinned to lose the bit and are left out of the run; they get it back when the body changes and uses them.
When the engine's level switches them on again the next call clears them. Left alone: an actor with an equipment bone
(every person, the player, goblin and skeleton) and a tree with a subtree the order does not list.

**Measured.** Fifty walkers within 12 m, `[Probe] UnusedFingersAlternate=1` (every second one-second window), 34 windows
a run, 18 fingers a walker (two of the ten looks have no right hand either). ms a frame saved, mean +- standard error:

| | run 1, AI on | AI off | run 2, AI on | AI off |
|---|---|---|---|---|
| movement animation 0x00471C00 | 0.262 +- 0.014 | 0.262 +- 0.056 | 0.218 +- 0.014 | 0.243 +- 0.008 |
| skeleton 0x00471F20 | 0.022 +- 0.010 | 0.028 +- 0.025 | 0.006 +- 0.012 | 0.006 +- 0.007 |
| ProcessManager::Update, in all | 0.26 +- 0.10 | 0.33 +- 0.23 | 0.19 +- 0.08 | 0.17 +- 0.10 |

About 0.25 ms of a 20 ms frame, 5 us a walker. Run 1 had a fault: it also gave the fingers of other creatures back
that the engine's level had switched off (10 bodies); run 2 is without it (0 bodies).

Without a crash: four cuts (all fingers at rest throughout, 45 a frame with three walkers) and leaving and loading a
save. **Unverified:** a body that starts to use a finger at rest did not occur, so giving it back has not run in the
game.

**Derived.** This is the best case: with fLODFadeOutMultActors=5 the engine drops the fingers itself from 833 units
(12 m), with 15 from 2,500 (36 m). Ten walkers near and the rest behind them gain about 0.05 ms.

### The engine's bone levels of detail brought nearer (`iBoneLODDistMult`, measured 2026-12-27, not taken)

**Read, derived.** The setting (1000 in the code, none in Oblivion.esm) scales every level. With
fLODFadeOutMultActors=5 the zombie's groups stop at: feet and toes 6 m, fingers, hands and forearms 12, jaw 18, calves
and the right upper arm 24, the left upper arm 30, thighs 36, the whole body 42 m; with 500 at half of each. The level
is set in the AI's step (HighProcess, 0x0063A344 -> 0x00635E20): with `tai` it never changes (run b-1, invalid).

**Measured** (`tools/hand-scripts/obng-walkers-bone-lod.txt`, fifty walkers 7 to 9 m away, AI on, switched every 5 s, 16
windows a side): bones animated a walker 55 -> 24, the movement animation 1.42 -> 0.88 ms a frame, ProcessManager::Update
0.49 +- 0.06 ms less.

**Seen** (`obng-walkers-bone-lod-look.txt`, one run, stand-in headset): with 500 the walkers at about 24 m keep one pose
while they move on, those at about 15 m walk with stiff legs; with 1000 both step. So the setting stays. Only the hands' and forearms' group nearer
would need a hook at 0x00635EFA; its look at 6 m is unverified.

`ActorUnusedBones` was marked only when an order was first built, not when a changed body had it built again: from then
on its bones ran. Since this change both are marked at every build; the older measurement was taken with the fault.

## Bravil's south gate with Better Cities, closed and with Open Bravil (measured 2027-01-01)

A place a player named as probably the most demanding of Better Cities (Nexus, 2027-01-01, redgreenandblue: closed from
the mid-30s to mid-40s to above 40 and up to 50 with OBNG; open from dips to the low to mid 20s to rarely below 30,
mostly around 40). Two scenarios that differ only in the mod's switch: `obng-profile-bravil-south.txt` and
`obng-profile-bravil-south-open.txt`, `tools/release/measure.sh <round> bravil bravil-open`. The player stands outside the
gate to the docks (Tamriel 15 -10), the head through eight directions, then 40 s still over the docks.

OBNG 0.1.6 as packed (ea00f337, the player INI) against the game without OBNG.dll, on the Steam Deck: flat, 1280x800,
uncapped, DXVK, the plugins of Better Cities 6.6.0, Better Imperial City, Unique Landscapes and the official DLCs, save
OBVRHarnessTall, each run exclusive. Frames a second:

| | turning: without | with | still: without | with |
|---|---|---|---|---|
| closed | 50.6 | 59.8, 59.1 | 51.4 | 59.1, 59.9 |
| Open Bravil | 41.9 | 49.2 | 46.3 | 56.3 |
| Open Bravil, looking north over the city (the slowest view) | 35.9 | 41.6 | | |

- So 15 to 22 % more, and the processor sets the frame time: the graphics unit is at 21 to 37 % in every run.
- Open Bravil costs 17 % of the turning frame rate with and without OBNG; still, over the docks, 10 % without OBNG
  and 5 % with it.
- The slowest 1 % while turning gained nothing clear: open 22 to 23 fps, closed 27 without and 36 and 26 with.
  Standing still, each run with OBNG had one or two hitches (37 to 129 ms) and the runs without none over 31 ms; at all
  but one (38 ms) the ChatGPT app on the same Deck took the processor in that tenth of a second
  (`tools/viblivion/beside.py`).
- The open city's first run was void: `Call BANConfig` does nothing from the console and the city stayed closed. It is
  the second closed run with OBNG in the table. The picture at the mark "above" shows which city a run had.
- In VR (stand-in headset, 1280x800 an eye, Deck) both scenarios run through with the single pass: closed PASS with its
  capture exported, open before `Ring=0` went into the scripts, so without an export. No VR frame rate is claimed.
- Not measured: Windows, a PC's view distances, the player's other mods, several runs a side for the open city. The two
  places of measure.sh have not been run through measure.sh itself (it needs the PC's mod list and save).

## Skingrad's outskirts with Better Cities and Unique Landscapes (measured 2026-12-22)

A place a player named as the worst of Better Cities (Nexus, 2026-12-21). `obng-profile-skingrad-outskirts.txt`,
`tools/release/measure.sh <round> skingrad`: cow Tamriel -17 4, the head through eight directions for 15 s, then 38 s
still over the village. The released OBNG 0.1.5 against the game without OBNG.dll, Linux, DXVK, the Windows mod list,
performance profile; VR on the stand-in headset (Dream Air, 90 Hz) without SteamVR, flat at 2560x1440 uncapped.
Frames a second, every run without other load during the capture (rounds 20261222, b, c, d in artifacts/release/runs.txt):

| | turning: without | with | still: without | with |
|---|---|---|---|---|
| flat | 156, 149, 155 | 205, 195, 208 | 129, 135 | 182, 183 |
| flat, slowest 1 % | 79, 94, 86 | 120, 125, 90 | 82, 88 | 113, 126 |
| VR | 48.5, 49.4 | 88.1, 88.8 | 44.9 | 89.4 |

- VR's work a frame at the median: 13.6 and 14.0 ms turning without OBNG, 8.1 and 7.5 with; still 14.5 against 8.3.
- **Left out**: the first round's still part (at yaw 0 the player faces a furnace that fills the picture; the script
  now looks to 180), and two flat runs beside other programs: 20261222-082247 without OBNG (117 and 97 fps, also 59 to
  70 actors loaded where the others had 35 to 57) and 20261222-084550 with it (202 and 168 fps).
- The actors loaded differ from run to run (35 to 57), so a small difference between two builds needs several runs here.
- Not measured: Windows, and the memory crashes the player also named.

## Three places players named when they saw no gain, the flat game (measured 2026-12-19)

Two Nexus comments on 0.1.x: no change of frame rate at "a busy spot on the waterfront and another by Fort Sutch",
and a drop at Water's Edge in a game without mods. The places are scenarios now (obng-profile-fort-sutch.txt,
-waters-edge.txt, -ic-waterfront-spot.txt; `tools/release/measure.sh <round> sutch watersedge waterfront-spot`), as
the market's: the head through eight directions for 15 s, then 38 s still. The flat game at 2560x1440, uncapped, the
Windows mod list, bloom, OBNG 0.1.3 (8d90c02e) against the game without OBNG.dll, one run a side, performance profile,
no other game beside (`FLAT=1`, rounds players1 and players2 in artifacts/release/runs.txt; tools/release/mangohud.py).

| place | the head turning: without -> with OBNG | standing still: without -> with OBNG |
|---|---|---|
| Fort Sutch (coc FortSutchExterior; the still view faces the ruin's wall) | 242 -> 285 fps (median 4.05 -> 3.32 ms) | 255 -> 272 fps (3.85 -> 3.80 ms) |
| Water's Edge (coc WatersEdgeExterior) | 266 -> 331 fps (3.86 -> 2.99 ms) | 265 -> 310 fps (3.75 -> 3.20 ms) |
| the Waterfront with Better Cities (cow Tamriel 2 11) | 182 -> 272 fps (4.89 -> 3.23 ms) | 244 -> 333 fps (3.82 -> 2.93 ms) |

- The Waterfront's turning stretch with OBNG had a mod's message box open for 0.9 of its 15 s (a paused world
  draws faster): its 272 is a little too good; the still stretch had none.
- The first Waterfront pair (players1) stood in a black cell (`coc ICWaterfront`, about 2 080 fps on both sides) and
  is marked invalid in runs.txt.
- So OBNG gains at all three on this machine, 7 to 36 % standing. What these runs do not say: every number of
  OBNG's, these too, is from DXVK (the Linux game, and Nadi's Windows game has DXVK's d3d9.dll as well). The players
  are very likely on Windows' own Direct3D 9, where nothing was ever measured, and where a part of the draw
  instancing is not active (the one pass's groups: DXVK only). A frame cap or vertical sync hides a gain as well. Not
  measured: a game without mods at these places, Windows without DXVK.

## Is the Linux harbour "as played"? The settings and plugins checked (2026-11-30 evening)

Nadi asked whether the Linux runs have the settings maxed as on Windows. Read: Oblivion.ini - every drawing key is
already the Windows value in a measuring run (tools/as-played-game-ini.py); OBVR.ini - no render key differs (the
differences are hand calibration, tablet and hint keys, Linux-only debug traces); the eye 4036x3376 on both (Windows
OBVR.log "two 4036x3376 eye textures ready"; SteamVR's resolutionScale for the game 100); dxvk.conf the same. Not on
Linux: three OBSE plugins of the Windows game - OBME.dll, OBSE_Elys_Pluggy.dll, Trifle.dll (+ Trifle.ini, copied
2026-11-30 14:32). Measured, the harbour with them and without, back to back (OBNG.dll 85d4dae3 as deployed, runs
20261130-184247 with, -184559 without): standing 7.11 / 7.04 ms work at the median, looking round 6.75 / 6.79, the
quay 8.98 / 9.11 - no difference. So the 2 - 3 ms Windows has over Linux in the harbour are not settings or plugins;
left: the real SteamVR compositor against the stand-in, Windows' own DXVK d3d9.dll against Proton's, the system.
A Windows capture of the harbour with 85d4dae3 is the next evidence.

## Nadi's Windows sessions of 2026-11-27 .. 29 and Anvil's harbour (read and measured 2026-11-30)

Nadi (2026-11-30): the last Windows runs were fine but for Anvil's harbour with Better Cities - in front of the tavern,
standing and walking the pier up and down. Read from the Windows game folder: OBVR's ring captures
OBVR-performance-1-56 .. 1-64, 2-7 .. 2-12, 3-5 .. 3-7 (the ring's last 120 s at a save, at the quit or after a half
rate episode), OBNG.log, the crash logs. OBNG.dll 155501cd throughout, real SteamVR, the Dream Air at 90 Hz.

**The beat by capture** (world frames only; the render from the pose wait's end to the present's end, the update
from there to the next wait; tools/re/beat-compare.py and a split by cpu_events.csv):

| captures | work between two waits, median | late beats (over 1.5 periods) | render / update, median |
|---|---|---|---|
| 1-56, 1-58, 1-60, 1-61, 1-64, 2-7, 2-8, 3-5, 2-11 | 5.0 - 8.0 ms | 0.0 - 0.9 % | 3.1 - 6.2 / 1.6 - 2.2 ms |
| 2-9, 1-63 (short) | 6.9, 7.0 ms | 6.5 %, 1.8 % | the late frames' work is 8.7 ms and their pose wait 13.3 ms: SteamVR at half rate after a miss, not the game over its time |
| **2-10 (11-28 23:02), 2-12, 3-7 (11-29 21:38): the harbour** | **11.8 - 12.9 ms** | **22 - 43 %** | **7.6 - 8.4 / 4.4 - 5.0 ms** |

A miss costs more on Windows than its frame: OBVR's log counts 43 episodes of half rate in the last session, each
22 frames or longer ("Compositor: back to full rate after N frames at half rate"). Single long frames matter.

**The harbour's capture against a good one** (2-12 against 1-61, the sampler, ms a beat): the render 7.08 against
4.86 - no new hot spot, more of everything (OBNG.dll +0.45, DXVK's d3d9 +0.27, ntdll +0.18, OBVR.dll +0.10, the rest
over the draw path: 1 900 - 3 300 draws a pass by the culler's lines); the update 4.51 against 2.04 - the wander's
reference search (0x0047F6F0, 0x004CBC20, 0x00480520: +0.51), Havok's narrow phase (+0.45), the rest spread.
In OBNG.dll at the harbour: the eye switch 24 % of its samples, the culler's decisions about 20 % (0.3 ms a beat for
1.4 - 16 % of the draws left out).

**On every Windows capture, not only the harbour's** (the sampler's samples inside ntdll, by export):
- NtDelayExecution under 0x00498F1F: the update step's deferred sleep, 0.02 - 0.26 ms a beat at the mean, in lumps of
  a sleep (knowledge/threading.md "The main loop sleeps for the path builder"; `[Route] DeferredSleep`).
- NtOpenKeyEx under the sound update's commit at 0x006AEB03: 0.04 - 0.38 ms a beat (row 20).
- NtWaitForAlertByThreadId under DXVK's d3d9 inside the render: about 0.27 ms a beat in the harbour (the main thread
  waiting on DXVK's own locks; not looked at).

**The crash logs**: both of 2026-11-29 are inside OBVR.dll (20:03 UTC a held dagger's freed reference, fixed by OBVR
the same evening; 20:30 UTC a first-chance exception in OBVR's sampler, no crash) - told to OBVR. OBNG.log: the hang
watch wrote its threads once or three times a session before the first update step (a long start, a new game's
menus); it should not count before the first step - a note, not a defect of the game.

**Why the Linux runs "as played" kept the beat there**: the Windows game's Oblivion.ini differs from the Linux
game's in more than the three display keys tools/measure-fight.sh set - `[LOD] fLODFadeOutMultObjects / Items /
Actors` 15 against 5 / 2 / 5 (the view distance sliders at their top), the grass out to 8000 against 3000,
`bShadowsOnGrass`, the shadow counts. With the Linux values the harbour draws 830 - 1 450 geometries a pass and
works 6.5 ms (run obng-profile-anvil-harbour/20261130-095307); with the Windows values 2 000 - 2 200 and 9.5 ms.
tools/as-played-game-ini.py lists the differing keys and measure-fight.sh sets them all since today
(`PLAYED_INI=0` for the old way). **Every "as played" number before 2026-11-30 was taken at the Linux view
distances** - the Market District's 7 ms among them; they are the lower bound of what Nadi's game does.

**The harbour on Linux** (tools/hand-scripts/obng-profile-anvil-harbour.txt from a copy of Nadi's autosave of the
session, OBNGAnvilHarbourNadi: on the pier in AnvilBayEast01 0000AC28 beside AnvilBay 0000AC27, at night; 90 Hz,
the stand-in headset, the Windows mod list; run -101741, build 665c81c8, the culler in mode 1):

| | standing | head sweep | walking the pier |
|---|---|---|---|
| work between two waits, median (p99) | 9.46 (12.6) ms | 9.31 (19.5) | 9.97 (17.3) |
| the render / the update, median | 6.02 / 3.40 | 5.94 / 3.43 | 6.18 / 3.63 |
| missed beats | 4.3 % | 37 % | 41 % |

By stage, standing, ms a frame ([Timed]): the scene's cull and draw 0x0070C0B0 5.16 (the eye pass 5.04 for 3 900
objects visited and about 2 150 draws, the water's reflection 0.25); the process manager 1.76 - 47.5 high updates,
of them the package 0x0063A210 0.54 with the wander's reference search 0.37 (7.5 searches a frame), the skeletons
0.42, the character controllers 0.29, detection 0.11; the cells' update 0.35 with the references' animation 0.29;
the scripts 0x004D7190 0.24 (4 500 calls a frame); Havok's step 0.08; the sound 0.03; the update step's own 0.41.
Windows is heavier in the same place (7.6 + 4.4 against 6.0 + 3.4): the commits, the sleeps and SteamVR's own
are not in a Linux run.

**What was tried there**: the culler's mode 2 - 1.3 to 2.9 ms off the scene, deployed (row 17,
docs/subsystems/occlusion-cull.md); the wander's search once a frame - 0.39 ms, deployed (row 19); the draws by size
- a pea (row 21); the deferred sleep - not asked for in the harbour on Linux (1 frame in 14 000), 118 times in the
prison bars run. **Not tried**: the culler's stand-down (counted only: it would rest where it does not pay), the far
actors' rule at these view distances, the cells' update and the scripts (0.74 and 0.26 ms).

**Before and after on Linux** (one run each, the same save and settings, 90 Hz; the standing part from six seconds
after the menu command, whose first seconds run at half rate in every run):

| | as played until today (mode 1; run -101741) | as deployed (mode 2, DeferredSleep 2, the wander's search in turn; run -111653) |
|---|---|---|
| standing: late beats, work median (p99) | 4.8 %, 9.48 (12.7) ms | 1.3 %, 7.88 (11.9) ms |
| head sweep | 39.2 %, 9.58 (19.5) ms | 7.0 %, 7.66 (15.2) ms |
| walking the pier | 39.3 %, 9.89 (19.5) ms | 1.8 %, 6.73 (11.9) ms |

Windows starts 2.3 - 3.4 ms higher in the same place, so the harbour will not be clean there yet (derived): expect
about 9.5 - 10.5 ms of work standing, at the beat's edge.

## Where the frame stands (measured 2026-11-10)

Linux, the Beyond at 75 Hz, an eye of 2568x2568, every route of today on
(stereo draw, square root, skeleton update, volatile pack; run
obng-profile-gold-road-single/20261110-111908): every Gold Road phase holds
the 13.33 ms period (median 13.32-13.34; 0-0.2 % of the frames over 20 ms
at the spots and on the walks, 2 % across the loads between the spots).
Of a frame at the second spot the render thread waits 44 % (the poses
wait and a wait in the pass), the engine's own code is 31 % spread thin
(no function above 1.6 %), D3D9 9 %, OBNG's rebuilds 6 %, OBVR 4 %. The
scene pass is 2.4-4.1 ms, the application's GPU time before submit
5.2-6.7 ms.

Windows, the Dream Air at 90 Hz, an eye of 4036x3376 (2.07 times the
Beyond's pixels), the captures left in the game folder on 2026-11-09
(OBVR-performance-1-36 and -37, 129 and 118 s; which scene they are and
which routes were on is not recorded here - unverified):

| frame length | 36: frames | 36: time | 37: frames | 37: time | what fills it |
|---|---|---|---|---|---|
| up to 11.6 ms | 89.5 % | 80.9 % | 92.9 % | 88.7 % | busy 6.0-6.7 ms, the poses wait 4 ms |
| 11.6-13 ms | 9.0 % | 9.1 % | 6.1 % | 6.3 % | no single span long; the poses wait still 3-5 ms |
| 13-60 ms | 1.1 % | 1.6 % | 0.7 % | 1.2 % | busy 10-44 ms, the scene pass 3-14 ms |
| over 60 ms | 0.4 % (38) | 8.4 % | 0.3 % (33) | 3.8 % | 134-286 ms each; in 36 inside present (103 ms), in 37 outside every timed span |

The compositor's GPU numbers there: 3.4-3.8 ms before submit, 4.9-5.2 ms
in all (p95 6.5) - the GPU is not what limits these scenes.

What this says (derived): on the Gold Road the ordinary frame fits 90 Hz
with about 4 ms to spare on the Dream Air; what is lost is lost to the
long frames (a third of a percent of the frames, 4-8 % of the time), to
the frames that miss by a millisecond although the thread waited, and to
the scenes heavier than this one, which no capture here covers.

### Corrections and the evening sessions (measured 2026-11-10, tools/re/capture-frames.py)

- The Beyond at the Dream Air's frame size (an eye of 4036x3376, run
  obng-profile-gold-road-single-dreamair/20261110-114256): the Gold Road
  still holds 13.33 ms in every phase; the application's GPU time before
  submit rises from 5.2-6.7 to 6.5-8.3 ms, the scene pass and the other CPU
  spans stay; 0.3-0.9 % of the frames at the spots are over 20 ms (0-0.2 %
  at 2568x2568).
- The long frames of captures 35-37 are not hitches of play: they come in
  clusters 45 s apart (+12 s, +57 s, +103 s), 70 % of their samples in
  ntdll under the loader's drain loop 0x00434020 (knowledge/
  background-loading.md) - the hand script's teleports. Withdrawn as an
  item.
- The frames of 11.6-13 ms are not misses: the compositor showed 99.5-
  99.7 % of the frames of captures 32, 33, 36, 37 exactly once. They are
  the frame start's jitter around the vsync. Withdrawn as an item.
- What does miss, by the compositor's count of frames shown twice or more
  (Dream Air, 90 Hz): capture 31 (2026-11-07 23:27) 29.5 %, 23 (11-02
  21:11) 13.9 %, 30 (11-07 23:18) 7.0 %, 22 (11-02 20:42) 6.2 %, 26 4.1 %,
  29 0.9 %, 28 0.6 %, 27 / 32 / 33 0.2-0.3 %. Where each was captured is
  not in the captures.
- Capture 31, the frames shown twice or more (2 929): the render thread
  busy 17.1 ms (over 10.5 ms in 88 %), the scene pass 10.3 ms (5.1 ms in
  the frames shown once), the GPU 12.7 ms (over 10 ms in 60 %); the CPU
  alone over in 30 %, both in 58 %, the GPU alone in 2 %. Capture 23 the
  same shape (CPU alone 40 %, both 46 %). Capture 30 is the GPU's: the GPU
  alone over in 57 %, the scene pass 3.0 ms.
- Capture 31's scene pass in those frames, by where the samples fall
  (17 291 samples): Oblivion.exe 43 % spread over the constant and texture
  stage functions (none above 2.6 %), D3D9.DLL 18.8 % (called from
  SetupShaderPrograms 0x0077A1F0, ApplyConstants 0x009A8E30,
  SetVertexShaderConstant 0x007830C0), OBNG.dll 9.2 %, OBVR.dll 8.3 %,
  OblivionFrameFixes.dll 6.7 % (under the stream packing 0x0076F590 /
  0x0076FE20), ntdll 5.6 %, FoliageAA.dll 3.2 %. That capture is older
  than the square root, skeleton and volatile pack routes on Windows.

What this says (derived): the large item is the scene pass of the heavy
places - it doubles there, and it is the draw path (constants and their
D3D9 calls, the stream packing, OBNG's and OBVR's own share in it), with
the GPU over its budget in the same frames.

### Anvil with Better Cities, the Windows mod list on Linux (measured 2026-11-10)

Run obng-profile-anvil-bc/20261110-121028: the Beyond at 75 Hz (its 90 Hz
mode could not be selected from SteamVR on Linux), an eye of 4036x3376,
every route of today on, the Windows installation's mod list linked in for
the run (tools/run-with-windows-mods.py: 11 403 files, 32 plugins, the load
order by file time as on Windows; Data/OBSE and Data/menus stay Linux's).
From the land gate's marker towards the harbour gate (tools/hand-scripts/
obng-profile-anvil-bc.txt; the walks with the collision off). The run
passes; the cell after the move is 0000ABE8, AnvilExterior07 (read from
Oblivion.esm). The harness' screenshots are black in this mode, so the
picture was not looked at.

| per frame | Anvil, Linux | Gold Road, Linux, same size | capture 31, Dream Air | capture 30, Dream Air |
|---|---|---|---|---|
| render thread busy, median / p90 / p95 | 8.4 / 10.5 / 11.5 ms | 5.1 / 6.8 / 7.3 | 9.9 / 19.5 / 23.3 | 7.2 / 9.3 / 10.0 |
| scene pass, median / p90 / p95 | 5.1 / 6.6 / 7.0 ms | 3.4 / 4.0 / 4.3 | 6.0 / 12.2 / 15.4 | 3.9 / 4.8 / 5.2 |
| busy over 10.5 ms (a 90 Hz frame's CPU budget) | 10.0 % | 0.8 % | 41.6 % | 3.0 % |
| compositor's GPU total, median / p90 | 12.0 / 14.0 ms | 8.9 / 10.4 | 6.7 / 14.2 | 6.6 / 9.2 |
| shown twice or more | 4.1 % (of 13.33 ms) | 0.8 % | 29.4 % (of 11.11 ms) | 6.8 % |

- The Linux GPU figure is about twice the Windows one for the same size
  (Gold Road 8.9 against 3.7-5.2 ms), so it says nothing about the Dream
  Air's GPU; only the CPU side carries over.
- The CPU side on Windows is 20-30 % above Linux on the Gold Road (busy
  6.0-6.7 against 5.1 ms; derived from two different days' runs). With
  that factor Anvil's median would be 10-11 ms on Windows - at the 90 Hz
  budget, which is what capture 31 shows (9.9 ms). Capture 31's tail (p90
  19.5 ms, the scene pass 12.2) is not in this walk: its place is heavier
  than the gate-to-gate line, or holds something this run lacks.
- The scene pass of the frames over 13.3 ms here, by where the samples
  fall: Oblivion.exe 51 % (spread, none above 2.7 %), D3D9 19 %, OBNG.dll
  8.4 %, ntdll 6 %, OBVR.dll 4 %, kernel32 3.4 %, OblivionFrameFixes 2.1 %,
  FoliageAA 1.9 % - the shape of capture 31's.

### Anvil with the occlusion culler, and OBNG's own share (measured 2026-11-10)

The run above was without [Route] OcclusionCull, which Nadi's Windows INI
has had on since 2026-11-09 (docs/subsystems/occlusion-cull.md; capture 31
is older than it). With it (run obng-profile-anvil-bc/20261110-122516,
tools/hand-scripts/obng-measure-profile-current.ini as corrected):

| per frame, Anvil on Linux | culler off | culler on |
|---|---|---|
| render thread busy, median / p90 / p95 | 8.4 / 10.5 / 11.5 ms | 6.5 / 8.8 / 9.7 |
| scene pass, median / p90 / p95 | 5.1 / 6.6 / 7.0 ms | 3.6 / 5.4 / 5.8 |
| busy over 10.5 ms | 10.0 % | 3.1 % |
| compositor's GPU total, median / p90 | 12.0 / 14.0 ms | 10.1 / 12.4 |
| reprojected (SteamVR, of the run) | 11.5 % | 6.5 % |

The culler leaves out 30-71 % of an eye pass's 380-755 draws in the town
(16-17 % at the harbour gate, 3 % before the move), 0 % unconfirmed.

What is left of the scene pass with it (31 371 samples): Oblivion.exe 45 %
spread (the pass lists 0x007AD270 3.4 %, the cull walk under 0x0070AB40
about 7 % over six functions, the stream packing with OblivionFrameFixes
about 4.5 %), D3D9 (DXVK here) 22 %, OBNG.dll 15.1 %, OBVR.dll 3.8 %,
kernel32 3.6 %, ntdll 2.6 %.

OBNG.dll's own 15.1 % by function (tools/re/dll-samples.py with the link
map the build now writes, build-plugin/OBNG.map; shares of the pass's
samples): the eye switch TimedEyeSwitch::Switch 2.9 %, the culler's
BoundRect 2.2 %, RouteDrawPrimitive 1.3 %, the culler's Collect 1.2 %,
CullDrawRenderPass 0.8 %, DecideDraw 0.8 %, Table::Find 0.7 %, the ports'
Slot 0.6 %, three unnamed pieces 2.6 % together. The culler is about 6 %
of the pass (0.2 ms a frame), the stereo route about 5.5 %. Outside the
pass OBNG.dll is 5.3 % of the samples: the skeleton route's RoutedDown
3.6 %, its Matches (the order checked against the tree on every call)
0.9 %, SkinBound 0.7 %.

### The culler's bound projection (2026-11-10, class A)

BoundRect (OcclusionProbeLogic.h) with its floor and ceil inline instead of
the C library's and with twelve divisions instead of twenty-four when the
projection's w does not depend on x and y: the same kinds and rectangles as
before in 200 000 random cases (plugin/tests/OcclusionProbeLogicTest.cpp).
A native 32-bit build: 406 -> 42 ns a call, nearly all of it the library's
floor and ceil. In the game (Anvil, run 20261110-124108 against -122516):
the culler's decide step 196 -> 173 ns a draw, BoundRect 2.2 -> 1.3 % of
the scene pass's samples, OBNG.dll 15.1 -> 13.3 % of them - about 0.03 ms
a frame; Wine's floor is not the slow one.

### Three counts in Anvil (measured 2026-11-10, run obng-profile-anvil-bc/20261110-125834)

[Route] OcclusionCullStats (every eighth eye pass's first asks noted,
DrawGroupLogic.h) and [Probe] HeapCalls, tools/hand-scripts/
obng-measure-draw-groups.ini; the 16 summary windows in the town, 2 940
passes noted.

- **Draws that share a mesh.** Per pass 1 068 asks, 624 hidden (58 %), 445
  drawn, 20 of them skinned. The 425 drawn unskinned draws have 285
  distinct model data (the shader object never splits a mesh's group
  further): instancing by mesh could leave out at most a third of them,
  and 88 (21 %) sit in groups of four or more; the largest group seen is
  24. An upper bound - textures and lights still split groups.
- **Hidden draws below hidden nodes.** Of the 624 hidden draws 448 (72 %)
  sit below a parent all of whose noted draws are hidden (72 such nodes of
  340); two levels up 394 (63 %) below 53 nodes, three levels up 377 (60 %)
  below 35 nodes, four levels up 201 (32 %) below 14. A cull at the node
  three levels up would dispose of a third of all asks with 35 decisions
  instead of 377, before the engine collects them.
- **The allocator.** Through its main entry 0x00401F00 the render thread
  makes 212 allocations a frame in 0.09 ms (340-470 ns each), nearly all
  of 64 bytes or less, and none inside the eye pass; the releases cost
  0.007 ms. Other entries reach the heap as well (more releases than
  allocations are seen), so this is a floor; the sampler's share of
  0x00402480 puts the whole at 0.1-0.2 ms a frame in play. It is 17 % of
  the long frames of capture 31: an item for loads, not for the frame.

### What Oblivion Stutter Remover did, against today's numbers (2026-11-10)

OSR (nexusmods.com/oblivion/mods/23208; its INI as quoted in the mod
page's sticky posts, read 2026-11-10) had four parts: the heap replaced
(`bReplaceHeap`, algorithms 1 FastMM4, 2 Microsoft, 3 SimpleHeap1, 5 / 6
its own thread heaps, 8 tcmalloc), critical sections hooked (the default
overrides: "Renderer+0x180", caller 0x00701748, suppressed; the MemoryHeap's
own at 0x00B32B80 made to "stutter"), hash tables resized, and frame rate
management. Nadi's Windows install has no OSR; of its plugins
OblivionPerformanceRuntime sets `LowFragmentationHeap=1` (the process
heap's, not the engine's MemoryHeap), nothing replaces MemoryHeap (the
sampler still finds its slow path 0x00402480; the probe found the entry
0x00401F00 unpatched).

Against the Anvil run: the allocator is 0.1-0.2 ms a frame (above); the
critical sections are visible in the scene pass as kernel32 3.6 % and
ntdll 2.6 % of its samples, the stack words naming the accumulator's
0x007AD270, 0x00405760 and the cull walk's 0x0070E1A0 as callers (stale
words possible) - about 0.2 ms a frame if all of it is lock traffic. Which
locks, taken how often and by which threads, is not counted yet.

The cull at the node, estimated from the same samples: the cull walk and
the accumulator's registration are about 12 % of the pass (0.4 ms a
frame); a third of the asks sit below the 35 hidden nodes, so 0.15 ms,
plus 377 culler decisions at 173 ns (0.07 ms): 0.2-0.25 ms a frame.

### The locks and interlocked calls counted, and the constant map's arranging (2026-11-10)

[Probe] LockCalls (the EXE's import slots, LockProbe.cpp), Anvil, run
obng-profile-anvil-bc/20261110-132036, one town window of 1 374 frames, a
frame:

- Critical sections: about 4 600 enters inside the eye pass and 5 000
  outside, over 45 sections; none was ever held by another thread when
  asked for, except the MemoryHeap's 0x00B32B80 (4 times in the window).
  The largest: 0x00B3FCA0 2 395 outside the pass from the one site
  0x00715629 and one thread; a heap-allocated one (0x18ADC560 in this run)
  2 181 inside the pass from 0x0077ACCC, two threads; 0x00B3F600 1 788 +
  456 from 0x006FF9DE, four threads; 0x00B33F00 601 + 1 296. At the 20 ns
  a pair the sampler's ntdll share implies, 0.1 ms inside the pass and
  0.1 ms outside.
- Interlocked increments and decrements through the import slots: 21 961
  inside the pass, 6 830 outside. Two sites in one function, 0x009A9825
  and 0x009A97FA, are 12 750 of them; the next are 0x0075FB28 1 600,
  0x00405784 620, 0x007F6CB4 590. The sampler's "kernel32 3.6 % of the
  pass" is these calls, not locks.

0x009A97B0 is the constant map's entry arranging (slot +0x48 of the three
map vtables): it walks the entries with a counted reference each and swaps
an entry of kind 1 that lies behind another kind. Rebuilt as a test
(src/engine/render/ConstantMapArrangeLogic.h, class A): arranged maps
return without the walk. **Verified** in the game (run 20261110-132658,
[Shadow] ConstantArrange): 8 575 300 calls, 7 625 100 taken as arranged
with 0 mismatches, the other 950 200 all changed by the original. Routed
(run 20261110-133045): 7.58 M of 8.50 M calls left out, the interlocked
calls inside the pass 21 961 -> 10 582 a frame, the scene pass's median
3.84 -> 3.66 ms and its p90 6.33 -> 5.55 (one pair of runs, both with the
lock probe on; the walks differ a little between runs).

### The allocator, measured at its own methods (2026-11-10, run obng-profile-anvil-bc/20261110-160830)

[Probe] HeapCalls on MemoryHeap's Allocate 0x00401AA0 and Free 0x00401D40
(every wrapper and 79 direct callers reach them; the earlier count at
0x00401F00 saw a part): the render thread makes 200-400 allocations and as
many releases a frame in play, 0.06-0.14 ms for the allocations (290-350 ns
each) and 0.007-0.012 ms for the releases, none inside the eye pass. In the
frames over 30 ms the heap is 0.1-6.6 % of the frame: the 4 048 ms load
into Anvil has 148 ms in it over 852 500 calls (3.6 %), a 426 ms frame
6.2 ms (1.4 %), the 100 ms frames 2.2-2.4 ms. The loader's threads made
6.65 M allocations in 662 ms during that load, and the heap's lock
0x00B32B80 was found held by another thread 54 203 times in that window
(50 times in a window of play). So on this install a faster heap is worth
at most 0.1 ms a frame in play and a few percent of a load; the 17 % of
capture 31's long frames (Windows, 2026-11-07) is not seen here and would
need a Windows capture with this probe to stand.

### The weather confounds the runs; the GPU side in Anvil (measured 2026-11-10)

- **The save rolls the weather and the hour anew each run.** Two Anvil runs
  with the same DLLs and INIs (20261110-165228 and -170016) differ by 2.4 ms
  a frame in the render thread's time outside the scene pass and 2 ms in the
  compositor's GPU figure; one run (-170427) held 17-34 ms a frame for 90 s
  with the GPU figure at 12-27 ms, and the node cull's second on run had 15
  such seconds. What weather or hour those were is not recorded; a forced
  thunderstorm (obng-profile-anvil-bc-storm, run 20261110-172041) is not
  it: 4.6 ms busy, the scene pass 2.7 ms, as light as clear weather. The
  Anvil scenario now sets the hour to 12, the timescale to 0 and clear
  weather (fw 00038EEE); two runs with that agree to 0.01 ms in the busy
  median (5.17 and 5.16). Every pair measured before 17:08 today carries
  this spread.
- **Multisampling**, the weather fixed, an eye of 4036x3376, the node cull
  on (runs -170851 4x, -171242 2x, -171637 none): the application's GPU
  time before submit 7.00 / 5.83 / 5.63 ms in the median (p95 9.17 / 7.89 /
  7.67); the scene pass 2.68 / 2.71 / 3.05 ms (without multisampling the
  engine takes its image-space texture route). Linux has 4x in its
  Oblivion.ini and Windows 2x, which is a part of the "Linux GPU twice
  Windows" noted above. The compositor's total stays at 8.8-9.3 ms in all
  three and is not a measure of the application's work here.
- **The pixels are not what the GPU time follows**: twice the pixels cost a
  quarter more on the Gold Road (above), and 4x to no multisampling is a
  fifth. The Dream Air's driver reports no hidden area (SteamVR's log of
  2026-11-09: HiddenArea(0.00%)), so there is no ready mask of pixels the
  lenses do not show either.
- Not run: FoliageAA's four-pass leaf supersampling off (it is on on both
  installs).

### The Windows evening of 2026-11-10 (measured: captures 39-41, six OBVR session logs, two crash logs)

With the occlusion culler, the node cull, ConstantArrange and VolatilePack
on (the Windows OBNG.ini of 15:49). Frames over 13 ms by capture
(tools/re/capture-frames.py; each about two minutes from the session's
second minute on, cut at the event capacity; GPU timing off):

| capture | place (derived from the sessions' cells) | frames over 13 ms | scene pass, in-time / slow |
|---|---|---|---|
| 31 (2026-11-07, before the culler) | Anvil | 32.9 % | 4.8 / 10.1 ms |
| 39 | Anvil with a Walkers siege | 26.1 % | 3.6 / 5.6 ms |
| 40 | Anvil, calm | 0.3 % | 2.6 ms |
| 41 | Cheydinhal | 10.3 % | 4.1 / 4.5 ms |

- Capture 39 is two halves: a minute at 0-11 % and a minute at 41-89 %.
- In 39's slow frames the render thread is the limit: 6.27 sampler hits a
  frame not waiting against 3.78 in the in-time frames (the sampler hits
  about every 2 ms here: 67 107 samples in 136 s), about 12.7 against 7.7
  ms. The difference is spread: the actor update 0x00603CA0 and its
  skeleton 0x00471F20, 0x00519D90 / 0x0051E560 / 0x004D66B0 (not read),
  the cull and draw (0x007AD270, 0x0053D7A0), Havok's Gsk. The inclusive
  counts come from eight stack words a sample and are lower bounds.
- A correction of how to read these captures: the ntdll share (41-49 % of
  the slow frames' samples) is the thread waiting in a system call - every
  such sample sits at an address ending in C, the return of a syscall stub
  (0x7773837C alone has 16 872 of capture 39's samples) - and the stack
  words behind it (0x008F0C90, 0x00908A40) are stale. It is not Havok.
- SteamVR's half rate over whole sessions (OBVR's "Compositor:" lines over
  the playtime the crash logs give): 8.7 % of the compositor's frames in
  the 10-minute session, 4.3 % in the 23-minute one. The 2026-11-07
  session of 23:45 had 35 713 frames at half rate in at most 27 minutes
  (file times), about a quarter - another course of play.
- Both crashes are at 0x0064F67C (0x0064F650 reads the flags of the
  reference a package's +0x28 record points to: the pointer was dangling),
  in packages of OblivionWalkers.esp; fixed there (794322a). OBNG.log of
  the crash sessions did not exist any more (overwritten at each start;
  kept per session since).
- The engine's heap was 91 % and 99 % carved at the two crashes (512 MB);
  33-65 % in every older crash log. Not explained. MoreHeap is at 1024 MB
  since (Nadi), the fill is logged every summary since ([Probe] Memory).
- Rare missing meshes and blue textures (Nadi, headset): not explained by
  the logs. The culler's own count of skips that its test in the same pass
  did not confirm is 0-1 % of the skips, 8 % in one window.

### The actors' frame and the heap in the crowd scenario (measured 2026-11-10, Linux, obng-actors-count)

Runs 20261110-225506 (the routes on, `obng-measure-actors-probes.ini`) and
20261110-225751 (every route off, `obng-measure-heap-plain.ini`).

- `[Probe] ProcessManager`: 0x00678510 takes 0.27 ms a frame with the
  player alone, 2.0-2.9 ms with about 54 actors, 7.2-9.5 ms with about 100
  (every frame over 3 ms); the same with the routes on and off within the
  spread.
- `[Probe] CollisionWrites`: a collision object's update wrote its own node
  in 1-4 % of the skeletons at about 54 actors and 8-15 % at about 100
  (2 % of the updates). The other 85-99 % of the skeletons touch the Havok
  world alone in their collision updates.
- The engine's heap grows at a constant actor count: flat at 239-250 MB and
  about 618 000 blocks with about 54 actors, then with about 100 actors
  about 95 000 blocks and 8-9 MB more every 10 s (1.05 -> 1.15 -> 1.25 ->
  1.34 M blocks with the routes on; 0.86 -> 0.96 -> 1.05 -> 1.15 M with
  every route off). Not OBNG's routes, then. Whether the engine alone
  (the actors fight: AI, combat, pathing), OBVR or Walkers - not separated.
  At that rate a 512 MB heap is full in a few minutes of such a crowd;
  the Windows crash logs' 91 % and 99 % fit that, without proving it.

### The actors' frame split: controller, skeletons, the rest (measured 2026-11-11, Linux, run obng-actors-count/20261111-080227)

`[Probe] ProcessManager` with the character controller and its parts, the
routes on, per frame (calls times mean over the window's frames):

| actors a frame | process manager | character controller | of it integrate / support check | skeletons (route) | the rest |
|---|---|---|---|---|---|
| 55-58 | 3.0-3.1 ms | 0.9-1.0 ms | 0.4 / 0.4 | about 1.0-1.3 | about 0.8-1.2 |
| 72-75 | 5.1-5.6 | 1.3 | 0.55 / 0.55 | about 2.0-2.7 | about 1.6-1.9 |
| 89-91 | 7.3-7.9 | 1.7-1.8 | 0.75-0.80 / 0.71-0.73 | about 2.8-3.1 | about 2.8-3.0 |
| 108 | 8.9-11.0 | 1.8-2.3 | 0.7-1.0 / 0.9-1.0 | about 3.3-4.0 | about 3.7-4.7 |

(The skeleton line and the probe's lines are written at slightly different
moments of a summary; the skeleton and rest columns are good to a few
tenths.)

- The character controller is 20-23 % of the process manager's update, 17-
  21 us a call - not the 4-5 ms derived on 2026-11-10 from "55-60 % of the
  loop" (that share was of the loop without the skeleton updates, in the
  batch's run). Withdrawn.
- 59-78 % of the controller updates have the moving bit in this scenario
  (the placed NPCs fight): skipping the support check for standing actors
  would reach a third of 0.7-1.0 ms.
- The skeletons are the largest named part (30-37 %), the rest - AI, the
  animation step, 0x00471C00, everything unread in 0x00603CA0 and
  0x00678510 - is as large or larger (37-43 %) and grows faster than the
  actor count.
- The last window (177 frames, 14.4 ms, longest 43 ms) is the scenario's
  end with long frames; not used.

### The actors' frame function by function (measured 2026-11-11, Linux, run obng-actors-count/20261111-090312)

`[Timed]` (plugin/src/TimedCalls.h, `obng-measure-actor-frame-timed.ini`):
41 functions timed at entry and return, the routes on. Per frame, the time
without the timed functions inside:

| function | 55-58 actors (751 frames) | 114-119 actors (249 frames) |
|---|---|---|
| ProcessManager::Update 0x00678510, in all | 2.71 ms | 9.78 ms |
| ApplyAnimData 0x00471F20 (the skeleton update, routed) | 1.01 (17 us a call) | 3.78 (32 us a call) |
| CharacterController::Update 0x00896000 | 0.89 | 2.37 |
| the animation step 0x00603500 | 0.02 | 1.10 |
| the high actors' loop 0x00677EC0 itself (and its untimed calls) | 0.39 | 1.06 |
| 0x005F6540 (10 and 190 calls a frame) | 0.05 | 0.71 |
| 0x00471C00 | 0.08 | 0.36 |
| Actor::Update 0x00603CA0 itself (and its 103 virtual calls) | 0.11 | 0.34 |
| UpdateHighProcesses 0x00673C10 | 0.31 | 0.12 |
| every other timed function | under 0.02 each | under 0.02 each |

- The rows add up to the whole (9.72 of 9.78 ms): the "rest" of the earlier
  split is the animation step, the loop's own part and 0x005F6540 - all
  three small with 55 actors and large with 119, where the placed NPCs
  fight. The actor update's own part with its virtual calls is small.
- The skeleton update is 39 % of the actors' frame with 119 actors, the
  character controller 24 %; a skeleton costs twice as much a call as with
  55 actors (not explained: the fight's animations, or the cache).
- The actor loop's slots +0x1D4 / +0x1DC (0x00610540, 0x00610EB0) were not
  called in this scenario.
- The first run (20261111-085559) timed nothing: the plugin is not loaded
  on the game's main thread under the Steam loader. The timed thread is now
  the first that calls the first listed function.

### Anvil's docks in front of The Flowing Bowl, the Windows mod list (measured 2026-11-11, Linux, run obng-profile-anvil-docks/20261111-092728)

`obng-profile-anvil-docks.txt` with `obng-measure-docks-all.ini`: the cell
AnvilDockGate 00005699 (-48, -8), noon, fixed weather, an eye of 4036x3376,
the Beyond at 75 Hz, every route as the Windows INI has it (the culler with
its node cull). The head through eight directions, then forty seconds
standing.

The frames (OBVR's capture, 5214 frames in 90 s): 37 % in time, 21 % near,
42 % over 15.2 ms. Busy (the frame without the wait for poses and the
pacing wait): median 11.0 ms, p75 12.7, p95 15.6 - over the Dream Air's
11.1 ms in 49 % of the frames, over 13.3 ms in 18 %. The scene pass: median
4.9 ms, p95 6.4. The GPU intervals of the capture are all 0.000 ms here
(GpuTiming=1 gives nothing on this path).

Where the update goes while standing ([Timed], two windows of about 600
frames, per frame, own time):

| part | ms a frame |
|---|---|
| the actors: ProcessManager::Update 0x00678510, in all (58 skeletons a frame) | 5.05-5.20 |
| - the skeleton updates 0x00471F20 (33 us a call) | 1.91-1.93 |
| - CharacterController::Update | 1.06-1.10 |
| - the animation step 0x00603500 | 0.57-0.62 |
| - the high actors' loop itself | 0.57-0.68 |
| - UpdateHighProcesses, 0x005F6540, 0x00471C00, Actor::Update itself | 0.34-0.36, 0.27-0.32, 0.16-0.26, 0.14 |
| the cells: GridCellArray::Update with Havok's step 0x004CCCE0 (0.28-0.63) and the cells' selected nodes (0.50-0.52) | 0.78-1.15 |
| 0x00440400 on g_TES (not read) | 0.71 |
| sound, input, IO, time globals, the rest of the timed callees | under 0.05 each |
| the render routine 0x0040D4D0 (the scene pass, the interface, present, and OBVR's waits inside it) | 6.4 |
| the update step itself (untimed callees: the player's update, the world's update 0x00707370, OBVR's hooks and waits) | 2.9-3.1 |

- The actors are the largest part of the update here too: 5 ms with 58
  actors, more per actor than in the crowd scenario (2.7 ms with 55).
- The culler: 701 draws a pass, 95 skipped (13 %); 13.6 of 15 candidate
  nodes left out a pass.
- A collision object's update wrote its node in 24 % of the skeletons
  (15 % of the updates) - more than in the crowd scenario (8-15 %).
- The engine's heap: 451 of 512 MB carved (88 %) after two minutes with
  this mod list, 1.96 M blocks. The address space: 3284 of 4095 MB used
  (80 %, the Linux process).

### The installed skeleton is four times the game's (read 2026-11-11)

Both installs carry a loose `Meshes/Characters/_male/skeleton.nif` (and the
same file as `skeletonbeast.nif`); block types counted from the NIF headers:

| file | bytes | NiNode | NiTransformController | bhkBlendController | bhkBlendCollisionObject |
|---|---|---|---|---|---|
| the game's (Oblivion - Meshes.bsa) | 28 856 | 71 | 70 | 18 | 18 |
| Linux, loose (2026-11-05) | 95 298 | 289 | 286 | 108 | 18 |
| Windows, loose (2013-05-06) | 96 302 | 295 | 292 | 114 | 18 |

The actors' route splits its calls by subtree size (the "actor update by
subtree size" line). At the docks (run 20261111-092728, a window): 19 609
calls with 201-400 entries at 39.0 us (244 controller walks firing 321
updates each) and 12 254 with 51-100 entries at 16.1 us (34 walks, 20
updates). The large class is 76 % of the skeleton time. That the large
class is the loose skeleton and the small one a tree of the game's size is
derived from the counts (289-295 nodes against 71), not shown per actor;
which actors still have the small tree is not known.

Derived: were the large class as cheap as the small one, the docks'
skeleton updates would be about 0.75 ms a frame less (19 609 x 23 us over
about 600 frames). What else scales with the bones (the animation step,
the blend controllers in the Havok world) is not measured.

The Linux game's MoreHeap is at 1024 MB since 2026-11-11 (Nadi), as the
Windows one since 2026-11-10.

### Who the docks' actors are, and the unused bones left out (measured 2026-11-11, Linux, runs obng-profile-anvil-docks/20261111-101335 and -101643)

`[Probe] ActorCensus` (ActorCensus.cpp), one frame's Actor::Update calls
every ten seconds, standing in front of The Flowing Bowl with the Windows
mod list (the run's load order: 02 Better Cities Resources.esm, 20
LivingOblivion.esp, 38 OblivionWalkers.esp, 3B Better Cities Full.esp, 3F
Maskar's Oblivion Overhaul.esp):

- 48-50 actors a frame: 33-34 NPCs (type 0x23), 15-16 creatures (0x24).
- By distance from the player (game units, about 70 a metre): 3-4 within
  1000, 5 to 2000, 10-12 to 4000, 5-6 to 8000, 23-25 beyond 8000.
- The far half is one cluster at 10 000-11 700 units: 14-15 creatures with
  base forms of OblivionWalkers.esp (0x38) and Maskar's Oblivion Overhaul
  (0x3F), and 8-9 NPCs with base forms made at run time (0xFF).
- No actor's scene node had the hidden bit (flags bit 0) set; whether the
  engine has another mark for "not in view" that this census misses is not
  known.

`[Probe] UnusedBones` / `[Route] ActorUnusedBones` (SceneUpdateLogic.h
UnusedBones; 189 names in the Linux game's OBNG-unused-bones.txt): a large
skeleton's order has 325 entries, 148 of them unused, with 230 controllers
in their chains - NiTransformController (vtable 0x00A79634; its update
0x006C3C40 writes its target's local transform from its interpolator, read)
and bhkBlendController (0x00A97AC4; its update 0x008AAD60 only stores the
time when the target has no blend collision object, read with 0x00497420).

Left out against not (the first docks run of 09:27 against the run of
10:16; two separate runs): a large tree's update 39.0 -> 31.8-33.4 us (321
-> 176-201 controller updates fired) - but the small trees, which have
nothing left out, went 16.1 -> 13.0-13.6 us in the same pair, the same 17
%. The gain is therefore not shown: between nothing and about 7 us a large
tree. The census run between them (same code, nothing left out) had large
trees at 55-67 us; the machine's state differs between runs by more than
the effect. An alternation inside one run would settle it.

### Far actors' skeletons at a quarter rate, alternating inside one run (measured 2026-11-11, Linux, run obng-profile-anvil-docks/20261111-104859)

`[Route] ActorFarEvery=4`, `ActorFarDistance=6000`, `ActorFarAlternate=1`
(`obng-measure-docks-far.ini`): the lower rate on in every second summary
window, the docks with the Windows mod list as before. In this run the
engine updated 96-100 actors a frame (the Walkers hordes had gathered:
twice the 50 of the runs an hour earlier), 73-79 of them beyond 6000 units.

Per frame, the windows' means (five on, four off):

| | off | on (75 % of the far actors' calls left out) |
|---|---|---|
| ProcessManager::Update, in all | 8.77 ms | 7.45 ms |
| ApplyAnimData (the skeleton updates) | 2.67 | 1.52 |
| the flat run alone | 2.31 | 1.19 |
| CharacterController::Update | 2.20 | 2.17 |
| the animation step | 0.67 | 0.66 |
| the high actors' loop itself | 1.42 | 1.34 |

The skeleton part drops by 1.15 ms (43 %), the actors' frame by 1.3 ms;
the character controller and the animation step do not move, as expected.
The scenario passed. What it looks like - a far actor in the open moves its
figure at a quarter of the frame rate - nobody has looked at.

A lesson for reading these logs: a summary writes the route's lines before
the [Timed] lines; pairing them by the first timed line shifts them by one
window (it made "on" look slower at first).

## Put back


| item | class | measured or derived gain | cost | state | where |
|---|---|---|---|---|---|
| Skeleton down passes on several threads | B | at best 1.6 ms with 97 actors, 0.3 ms with 34 (derived from 2.15 / 0.37 ms measured); about 1 ms of a 12.7 ms slow frame in the Windows siege (sampler, a lower bound) | large; the collision objects must leave the down pass first (85-99 % of the skeletons allow it, measured), the controllers' statics shown by a write watch | the reordering is built (`[Route] ActorBatch`), one thread, not accepted | docs/subsystems/actor-batch.md |
| Character controller: no support check for a standing actor | C | about 10 us a standing actor: 0.4 ms in the crowd scenario, up to 1.3 ms with 134 standing (derived) | medium; a standing actor must still notice the ground moving away | not started | knowledge/threading.md |
| Character controller: far or unseen actors every second frame | C | by their share, not measured | medium | not started | knowledge/threading.md |
| Character controller on several threads | B | at best about 2 ms with 134 actors | large; the state machine and the contact callbacks may write into the world | not started | knowledge/threading.md |
| Volatile pack: the compare once a frame instead of once a pack | A | the compare is about 1.0 sample a frame in a crowd | small; needs a safe frame signal | put back | knowledge/skinned-vertex-streams.md |
| The cells' selected update (`[Route] GridUpdate`) | A | none measured against the original | built and verified | off | docs/subsystems/scene-update.md |
| A cull at the scene node (`[Route] OcclusionCullNodes`) | C | built 2026-11-10: the scene pass's median 3.33 -> 3.07 ms in Anvil in one pair, the tail unclear | built; a second pair, a long run and the headset look are open | off | docs/subsystems/occlusion-cull.md |
| The render path's critical sections | C | counted: 4 600 enters a frame inside the pass and 5 000 outside, never contended, 0.1 ms each side; each lock is its own case | small to medium a lock | not started | this file |
| Instancing of draws that share a mesh | C | at most a third of the drawn unskinned draws in Anvil, 21 % in groups of four or more | large | not started | this file |
| The engine's allocator replaced | C | measured: at most 0.1 ms a frame in play and 1.4-6.6 % of the long frames on Linux; 17 % of capture 31's long frames on Windows unconfirmed | medium, and the riskiest item here (errors show late) | put back; a Windows run with [Probe] HeapCalls would reopen it | this file |
| OBNG's own code in the scene pass: the eye switch, the culler's BoundRect / Collect / Find, the draw route | A | 15 % of the pass in Anvil, about 0.5 ms a frame; half of it looks reachable (not measured) | small to medium, our own code, the link map names the functions | not started | this file |
| The skeleton route's Matches on every call | A | 0.9 % of the samples outside the pass | small | not started | this file |
| The animation step 0x00603500, the high actors' loop itself, 0x005F6540 | ? | 1.1 + 1.1 + 0.7 ms with 119 fighting actors, under 0.5 ms together with 55 (measured 2026-11-11) | small to look: [Timed] one level down | not started | this file |
| The engine heap's growth in a crowd | ? | no frame time; it ends sessions (full heap) | small to look: [Probe] HeapCalls by call site while it grows, the scenario with OBVR and Walkers off | found 2026-11-10, not explained | this file |
| The loose skeleton's unused bones left out (`[Route] ActorUnusedBones`) | C | not shown: between nothing and about 7 us a large tree (0.3 ms a frame at the docks at best); the 0.75 ms derived before was wrong - the bones left out are the cheap ones | built 2026-11-11, off; an alternation inside one run would measure it | built, not accepted | this file |
| Far actors' skeletons at a lower rate (`[Route] ActorFarEvery`) | C | measured at the docks with 98 actors, 75 of them beyond 6000 units, every 4th call: the skeleton updates 2.67 -> 1.52 ms a frame, the actors' frame 8.77 -> 7.45 | built 2026-11-11, off; the headset look (a far figure at a quarter rate), and what reads a far actor's bones between two updates, are open | built, not accepted | this file |
| 0x00471C00 before ApplyAnimData | ? | 0.74-0.78 ms with 117 actors (6-7 us a call) | small to look | not started | knowledge/threading.md |
| Actor shadows at rest (`[Route] ActorShadowEvery`) | C | measured in the Market District at every 4th step: the step 0.70 -> 0.42 ms (0.28 ms a frame; lights drawn 2.5 -> 1.3 a step) | built 2026-11-12, off; a long run and the headset look are open | built, not accepted | this file |
| Keep a geometry's render passes when its light set did not change (`[Route] PassListKeep`) | A | counted in the Market: one to seven pass builds a frame, 3-6 us each - under 0.05 ms; nearly every relight leaves the key as it was (the sampler's 5-8 % were stale stack words) | built 2026-11-12, off | put back: nothing to gain | knowledge/culling-and-draw-setup.md |
| The render pass records from a pool instead of three heap allocations each | A | one to seven builds a frame make few records (counted 2026-11-12); who calls the allocator 0.49 ms a frame in the eye pass is open | small to medium | put back | knowledge/culling-and-draw-setup.md |
| Fewer passes: lights merged into fewer passes, the actor shadow folded into the base pass | C | about half of the eye pass's draws are further passes of a geometry (922 of 1 801 asked in the Market), about 5 us each | large to huge: own shader programs | not started | knowledge/culling-and-draw-setup.md |
| The actor shadows' receivers filtered by size or distance (`[Route] ActorShadowReceiverMin` / `MaxGap`) | C | measured in the Market: no small receiver at all (every one 128 units or more); beyond 256 units 25-30 % of them, about 27 receiver draws a frame, about 0.2 ms (derived) | built 2026-11-12, off | built, not accepted: little to gain, a visual risk at a low sun | this file |
| The update of frame N+1 beside the render of frame N | B | read 2026-11-12: about 0.35 ms without separating anything; about 1.2-2.3 ms after splitting the per-actor update into logic and 3D (a queue for the AI's side effects) and copying the shadow step's list, the camera and fixedStepMs; the rest only behind a full render snapshot | large (the split) to huge (the snapshot); the split's open part settles with a differential check of the AI slots, detection and the controller | not started | knowledge/threading.md |
| The actors' down passes on threads (`[Route] ActorThreads`) | B | checked in the Market 2026-11-12: no skeleton qualifies - every one has about three AddRotation collision objects (another update) and the hard set writes the node from the body; a repair design would leave about 0.3-0.6 ms | built (check and threads), off | put back as built; the repair design not built | docs/subsystems/actor-batch.md |

## Far actors: the engine's own process levels and where the frame time comes from (2026-11-11, read)

Read in the decompiled functions (pseudocode, not yet checked against the
instructions), for the question of throttling a far actor's whole update:

- ProcessManager::Update 0x00678510 calls all four loops with a time
  argument of 0: 0x00673C10 (level 3), 0x00673E90 (level 2), 0x00674200
  (level 1), 0x00677EC0 (level 0, high). The first three run only on frames
  a random draw (0x009828C0 against 50 and 10) and the accumulator at +0x24
  let through.
- Levels 1 and 2 call the same Actor::Update vfunc +0x1C0 as the high loop,
  but only when 0.15 s (level 1, 0x00674200) or 0.3 s (level 2, 0x00673E90)
  have passed since the actor's last update (0x006599B0 against 0x00402BD0).
- Actor::Update 0x00603CA0 does not take the frame time as its argument: it
  reads frameSeconds 0x00B33E9C directly in seven places and hands it to the
  animation step 0x00603500 (which reads it in six more). Its argument is
  only tested against 900.
- Derived: a throttle of our own (skip n-1 calls at the high loop's call of
  +0x1C0, run the n-th) must put the summed time into 0x00B33E9C around that
  one call and restore it after, or far actors run n times slower. Main
  thread only, so the swap is safe there; unverified which callees keep
  their own clocks.
- Derived: moving far actors to level 1 is a change of the process object
  (0x0067B260), not a flag; what a level-1 actor shows (animation, 3D) is
  unverified.

## Anvil's docks after Walkers 4.11c (2026-11-11, measured, one run)

Run artifacts/shadow/obng-profile-anvil-docks/20261111-115649 (Windows mod
list, obng-measure-docks-census.ini, Walkers DLL 774206fe, LINK++):

- The census at the docks: 30 to 51 actors updated in a frame over nine
  summaries, 12 to 20 of them beyond 8000 units (the run before 4.11c: 96 to
  100 actors, 75 beyond). Whether the drop is 4.11c or where the hordes
  happened to be is not separated by one run.
- ProcessManager::Update 0x00678510: 4.2 to 4.6 ms a frame at about 44
  skeleton updates a frame (before: 8.77 ms at 98). About 90 to 100 us an
  actor in both runs, so the cost follows the actor count (derived from the
  two runs).
- Of the last summary's 30 actors, 11 are creatures with FF references of
  base forms in plugins 3F (MOO) and 38 (OblivionWalkers.esp) standing
  10 600 to 11 800 units away: actors that far are still updated as high
  process. Walkers' reading: they stand in cells within two of the player's
  cell (-48,-8), so inside the 5x5 loaded grid; an actor outside the grid is
  still unmeasured. The Walkers log of the run shows one horde of four and no
  wait or hold line of 4.11c, so the drop from 96-100 actors is not shown to
  be 4.11c's.

## Far actors' whole update in one frame of 16 (2026-11-11, measured, one run)

[Route] ActorFarWhole=1 with ActorFarEvery=16 beyond 6000 units, alternating
by summary window, run artifacts/shadow/obng-profile-anvil-docks/20261111-131630
(Windows mod list, OBNG.dll 8ef8cf3e, about 37 of 57 actors far):

- ProcessManager::Update 0x00678510 a frame: off 5.80 / 5.07 / 4.39 / 3.97 ms,
  on 3.10 / 2.98 / 2.78 / 2.53 / 2.58 ms - about 2 ms less. 94 % of the far
  actors' calls left out.
- The harness passed, no crash. Not looked at: whether far actors move at
  their speed with the summed time, and what the long steps do to their
  physics. Class C; the gate is Nadi's look in the headset.
- The run before (20261111-130350) is void for the picture: its clock ticked
  on the player's update, which runs more than once a frame, so every call
  got summed time.
- On Windows for the evening of 2026-11-11: ActorFarWhole=1, ActorFarEvery=16.

## Windows session 2026-11-11 13:49-14:27 (Dream Air, full mod list, ActorFarWhole n = 16)

Source: the game folder's `OBNG.log` (227 summary windows of 10 s), `OBVR.log`,
`OBVR-performance-1-42/` (OBVR's capture: the first 105 s after its start delay,
the tutorial dungeon only). All **measured** in that one session unless marked.

- Nadi's look in the headset: far actors moved fine with `ActorFarWhole=1`,
  `ActorFarEvery=16`, `ActorFarDistance=6000`; smooth but for dips at Anvil's
  market, Chorrol's south gate and a Walkers horde at Anvil's gate. No crash.
- Far actors: 94 % of the far calls left out in every window; 12 to 36 of 70 to
  105 actors were far at Anvil, so the ProcessManager still took 3.5 to 5.6 ms a
  frame there (the near actors), 0.1 to 1.2 ms elsewhere.
- The dips at Anvil (windows 95 to 105) are the render walk on the CPU, not the
  actors: 1400 to 1700 draws a pass, two passes a frame, the cull driver (walk
  and finish) 5 to 8 ms a pass - 10 to 16 ms a frame against a period of
  11.1 ms, plus the ProcessManager's 4 to 5.6 ms. SteamVR went to half rate in
  186 episodes, 16591 frames (about 184 s of 38 min), most of them there.
- GPU: 3.5 ms median, 5.4 ms at the 99th percentile of total render GPU time -
  in the tutorial dungeon only. The capture ended (capacity) before the first
  exterior; the GPU at the dips is **unmeasured**.
- Memory: game heap at most 449 of 1024 MB, address space at most 2527 of
  4095 MB.
- Defect seen by Nadi in the tutorial dungeon: behind the cell's bars the floor
  stayed blue for seconds and NPCs lacked arms or the chest, fine once the door
  opened. **Unverified** suspicion: the occlusion cull takes the bars' door for
  an occluder (a see-through surface that writes depth) and leaves out what
  stands behind it. The log shows skips there (up to 104 of 626 draws a pass,
  593 unconfirmed in a window) but not which draws. To settle: the same place
  with `[Route] OcclusionCull=0` and `=1`, eye dumps compared.

### The prison cell looked at on Linux: the defect does not reproduce in a still look

Runs 20261111-151757 (culler off), -152235 (culler on, no nodes), -152713
(culler with nodes), `tools/hand-scripts/obng-cull-prison-bars.txt`, the
Windows mod list linked in, `coc ImperialDungeon01` from OBVRHarnessMOO.
**Measured:** no pixel of the clear colour in any left-eye dump at any of the
ten marks in all three runs, the mean brightness equal within 1 of 100, both
first-person hands drawn; with the nodes the culler left out 30 of 34
candidate nodes and 29 of 500 draws a pass there. So neither the bars nor the
spot under the window make the culler drop something visible while the head
stands. What the runs lack against Nadi's session: a new game with the
tutorial's scene (NPCs behind the bars), the first seconds after the load,
real head motion. The defect's cause stays **unverified**.

### A new game's prison, standing: no defect, but the scene did not begin

Runs 20261111-155710 (culler with nodes), -160744 (off), -161816 (on, no
nodes), `tools/hand-scripts/obng-cull-newgame-bars.txt` (the way in from
OBVR's newgame-hands.txt), the Windows mod list. **Measured:** the world ran
from the first mark on (the tutorial's box closed), 150 s of looking at the
bars and back: no pixel of the clear colour, the brightness equal within 1 of
100 between the runs at each of 31 marks. But nobody came to the bars in any
run - 11 actors updated a frame, none in the picture: the tutorial's scene
does not begin while the player stands at the spot the game puts them. The
defect with the NPCs is therefore still not looked at. The script now steps
back to the door first (taken to start Valen Dreth's taunt; unverified).

### The new game's prison with the scene running: the guard at the bars is whole

Run 20261111-165457 (culler with nodes, as on Windows), the script stepping
back to the door and `setstage charactergen 6` from the console (the stage
read by OBVR's newgame fork from Oblivion.esm). **Measured:** the scene plays
(skinned draws rise from 67 thousand to 243 thousand a window; from the mark
at 50 s a Blade stands in the corridor before the door), no pixel of the
clear colour at any of 32 marks, the Blade drawn with head, chest, arms and
legs where the door's bars do not cover him. The camera stood within a step
of the door, so a bar and the frame cover the picture's left half. One run,
the head moved in jumps. The Windows defect is not reproduced on Linux in a
still cell, a new game standing, or the running scene; what is left untested
is Windows itself and real head motion.

### 2026-11-11 evening: the node log in the new game's prison, and the far actors' travel at the docks

Two runs on Linux with the Windows mod list linked, OBNG.dll of 7a64685.

**The node log** (`[Route] OcclusionCullNodeLog=400`, run
`artifacts/shadow/obng-cull-newgame-bars/20261111-181303`, measured): 50 nodes
were left out for the first time in the whole run, all of them before the
`prison` mark - during the race menu, which already renders the cell. They are
other rooms of the cell (`IDWall01`, `IDCeiling01`, `IDColumnShort..`, the
other cells' gates) and the tutorial's NPCs waiting off stage near
(-505, 480, 241): the whole nodes of Glenroy, Baurus and the Emperor, and
parts of them (`UpperBody` of Glenroy and of Captain Renault, `Bip01 Pelvis`,
`SideWeapon`, `Bip01 Neck1`, `BSFaceGenNiNodeBiped`, the Emperor's `Amulet`);
2 to 5 skinned draws a pass were skipped as well. From the `prison` mark to the
end (the scene running, the guards at the bars) exactly 1.0 node a pass was
left out, 0 skinned draws were skipped and 1496 to 1502 particle draws a
window were counted. So: the culler does take actors' part nodes and skinned
draws out by their bounds (the mechanism Nadi's missing arms and chest would
need), but in this run it did so only while they stood behind walls. Whether
it misfires on Windows is not shown; which node the constant one is is not
known (the log names a node's first leaving out only). The particle loss of
the standing run did not repeat here.

**The far actors' travel** (run
`artifacts/shadow/obng-profile-anvil-docks/20261111-182322`,
`obng-measure-docks-far-whole.ini`, the route alternating by 10 s window,
measured): the far actors that move made

| window | lower rate off | lower rate on (every 16th) |
|---|---|---|
| moving ones, units/s | 79.2, 70.4, 81.5, 66.3, 74.5 | 34.5, 30.1, 30.7, 33.8, 38.0 |
| all far ones, units/s | 59.6, 51.5, 63.4, 51.1, 56.7 | 21.1, 23.4, 23.6, 25.3, 26.6 |

With the whole update on every 16th frame a far actor walks at about 45 % of
its speed: the summed time in frameSeconds 0x00B33E9C does not carry the
movement in full. Which part reads another time (the character controller's
step is the first suspect - unverified) is the next thing to read. Until then
`ActorFarWhole` is not accepted (class C: the gate was this measurement).

### 2026-11-11 evening: why the far actors were slow, and the fix

Three probe runs and one run of the fix at the docks (`[Route] ActorFarProbe`,
`obng-measure-docks-far-probe.ini`, the route alternating by window).

- **The controller gets the summed time** (measured, run 20261111-190646):
  every update of the character controller 0x00896000 inside an update run
  with summed time was handed exactly the summed seconds (100 % in every
  window, 0.22 s an update on average). The guess of a step capped by Havok's
  fMaxTime is refuted.
- **The way it is asked to go is one frame's** (measured, run
  20261111-191058): 62-73 units/s asked in updates with the frame's own time,
  4-5 units/s in updates run with summed time - about 1 unit an update. Read
  in 0x00896000: the way (the argument's floats 4..6) is multiplied by the
  step's reciprocal into the velocity.
- **The animation runs past the lower rate** (measured, run
  20261111-191517): the animation update 0x00476D10 (__thiscall of the
  animation data: the actor, the step, a time or -1; proposal for the name) of
  far actors was called about 32 000 times a window, with the lower rate and
  without, never inside Actor::Update 0x00603CA0. Read in 0x00476D10: it
  zeroes the step at +0x0C..+0x14 at its entry, adds its step argument to the
  time at +0x94 and writes the frame's root motion to +0x0C..+0x14 at its end;
  0x004723A0 reads that as the way to go. So an update on every 16th frame
  found one frame's way. (Correction: +0x94 of the animation data is its time,
  a float - 0x00471F20 hands it to NiAVObject::Update as the time; the text in
  knowledge/render-thread-outside-the-pass.md calls it a node.) It also means
  the lower rate does not save the far actors' animation.
- **The fix** (`[Route] ActorFarRootMotion`, on by default, fb124b7): the
  steps of the frames between are summed per actor
  (ActorFarUpdateLogic.h AddRootMotion / TakeRootMotion) and written to
  +0x0C..+0x14 before the update that runs. Measured, run 20261111-192034:

  | moving far actors, units/s | windows |
  |---|---|
  | lower rate off | 94.6, 106.1, 118.2, 102.4 (the first window 76.4, warming up) |
  | lower rate on, steps summed | 97.6, 104.2, 102.0, 93.6, 92.8 |

  The way asked of the controller is 76-79 units/s with the lower rate against
  85-94 without. So the speed is within about 7 % of the original's on
  average, inside the windows' spread; whether the rest is a real loss (the
  clamp in 0x004723A0, a loop wrap of the animation) is not shown by one run.
  812 to 1075 updates a window got the summed step, 0 to 44 had none.

Open: the far actors' animation could be put on the lower rate too (the time
it costs is not measured; their limbs would move at the lower rate, visibly).

### 2026-11-11 evening: what the far actors' lower rate gains, and what their animation costs

The docks runs alternate the route by 10 s window; the timed entries
([Timed], logged after the route's lines of the same window) give ms a frame.

| run | far actors a frame | actor updates a frame off -> on | ProcessManager::Update 0x00678510 off -> on | UpdateStep 0x0040D800 off -> on |
|---|---|---|---|---|
| 20261111-182322 (before the root motion fix) | 64-74 | 82-93 -> 23-26 | 7.98-8.34 -> 3.34-3.90 ms | 20.4-22.2 -> 13.6-16.4 ms |
| 20261111-192034 (with the fix) | 18-24 | 40-45 -> 23-24 | 4.04-4.48 -> 2.72-2.98 ms | 13.5-15.8 -> 13.4-13.8 ms |
| 20261111-193818 (with the fix) | 21-29 | - | 4.12-4.59 -> 2.74-2.93 ms | 13.3-15.7 -> 13.3-13.8 ms |

(measured; why the first run had three times the far actors is not looked
into - Oblivion Walkers deployed a new build between the runs.) About 70-80 us
a left-out update. With 20 far actors the whole update step stays at about
13.4 ms either way; whether a frame cap hides the gain there is not checked.

The far actors' animation update 0x00476D10, which the lower rate does not
reach (run 20261111-193818, [Route] ActorFarProbe, measured): 37-46 calls a
frame for 21-29 far actors (more than one call an actor), 0.12-0.16 ms a frame
in the steady windows (3.2-3.8 us a call; 0.24-0.96 ms in the first three
windows, while the head turns and the scene settles). Putting it on the lower
rate too could gain at most that, about 0.15 ms a frame here, for limbs that
move at the lower rate: not worth it. The caller's other work a frame is not
in this number.

### 2026-11-11 night: the second driver pass a frame (read, not yet measured apart)

Where the Anvil profile stopped. In the docks runs the culler's driver
(ShadowSceneNode::OnVisible 0x007C78D0) begins two passes a frame (1476
passes in 738 frames, run 20261111-193818), in the prison one; on Windows the
windows with 1500-1800 passes in 10 s are the ones whose draws also go to a
1024x1024 viewport (OBNG.log of 2026-11-11). Derived: the second pass is the
water's reflection (WaterManager::RenderReflections 0x0049BEF0, a mirrored
camera, OBVR's map size) - unverified. Read in OcclusionCull.cpp: with eye
data given BeginEyePass does not ask whether the target is the frame's, so
that pass counts as an eye pass (the frame counter, the batch, the node
candidates' ages all step twice a frame); its draws are let through by the
viewport test in DecideDraw. The log's "ms a pass" is therefore the mean of
two different passes. Next: the driver's time and visits by the culling
process's vtable in one docks run (what the second pass is and costs), then
an eye pass only for the frame's own pass.

## 2026-11-12: the second driver pass is the water's reflection (measured), and the culler no longer takes it for an eye pass

`[Route] OcclusionCullDriverLog=1` (a measurement, off by default; `tools/hand-scripts/obng-measure-docks-driver.ini`)
splits the driver's outermost calls of a summary window by caller, culling process and render target. Anvil docks,
Linux harness, Windows mod list, run `artifacts/shadow/obng-profile-anvil-docks/20261112-085440` (measured):

| call | process vtable | target | calls a frame | ms a call | objects visited | nodes left out |
|---|---|---|---|---|---|---|
| the frame's | 0x00A7E610 NiCullingProcess | 8072x3376 | 1 | 3.7-4.5 (walk and finish) | 2700-3100 | 25-27 |
| the reflection's | 0x00A3F380 TESWaterCullingProcess | 1024x1024 | 1 | 0.30-0.46 | 220-430 | 0 |

Both arrive through NiCullingProcess::Cull's call of the object's slot +0x7C (return address 0x0070E02F). So the
"ms a pass" of the node summary was a mean of these two (about 2.2 ms); the frame's own driver call is about 4.2 ms
here and the reflection's walk about 0.3 ms. The 10-16 ms a pass of Nadi's Windows session are therefore a mean as
well; what the frame's pass costs there is not measured apart yet (the driver log is in the Windows build only after
the next deploy).

The defect (read, then measured): with the route's eye data `BeginEyePass` did not look at the render target, so the
reflection's pass was begun as an eye pass too - the frame counter went up twice a frame (a verdict's hold of two
"frames" was one), the results were collected twice, and the reflection's draws went through the eyes' decision (77
a pass "outside eye 0's viewport"). The flat game had the check already (`FlatTargetIsFrame`). Fix:
`cull::EyeTargetIsFrame` - a pass is an eye pass only when its target holds both eyes' ports (`[Route]
OcclusionCullEyeTarget`, on; 0 is the earlier behaviour). Run `20261112-085817` with it (measured): 747-751 eye
passes a window for as many frames (before: 1416-1462), "1494-1502 into other targets" (the reflection is asked
twice, at the driver and at the finish), 0 draws outside eye 0's viewport, per frame 1310 draws asked and 176
skipped (13 %, as before: 2 x 88), 25.0 nodes left out (before 25.8). The driver's time is unchanged (4.1-4.5 ms);
the frame time cannot show a gain here because the run sits at the 75 Hz cap (UpdateStep 13.2-13.6 ms in both).
Not checked: whether the reflection looked wrong before (nodes hidden from the eyes left out of the reflection's
walk were 0.0 a call in the windows measured, so probably not at this place).

Also answered (Oblivion Walkers, 2026-11-12): run 182322 of 2026-11-11 had three times the far actors of the later
runs because a Walkers deploy at 18:53:54 (`[Horde] GateHordesMost=1`) sends all but one horde a gate out of the
loaded grid (the deploy is measured by its file time; the effect on the count is derived).

### The frame's pass apart: walk against finish (derived from run 20261112-085817's own lines, no further run)

Per frame at the docks: the driver's call 4.06-4.47 ms (measured, driver log); the eye pass's finish with the culler
3.70-3.74 ms (measured, the cull summary's "eye pass", which also holds the 0.17 ms of collecting before the
driver's timer starts). So the cull walk over 2995 objects is about 0.5-0.9 ms and the finish about 3.5 ms, of which
the culler's own work is 0.68 ms (decide 0.26, end tests 0.25, collect 0.17) and the drawing of about 1130 draws
about 2.9 ms (derived: about 2.5 us a draw). A rebuild of the frame's pass has to start at the drawing, not at the
walk. Linux (DXVK, headless) only; the Windows build with `OcclusionCullDriverLog=1` was put into the Windows game
on 2026-11-12 so that Nadi's next Windows session gives the same split there.

### The draw side at the docks under the single-pass route (measured 2026-11-12, run obng-profile-anvil-docks/20261112-100131)

`[Probe] PassSteps=1` with the route as played but the occlusion culler off (they share entries;
`tools/hand-scripts/obng-measure-docks-steps.ini`), two steady windows of 750 and 747 frames, per frame:

| step | calls a frame | ms a frame | us a call |
|---|---:|---:|---:|
| FinishAccumulating 0x007AE070, all sites | 8-9 | 4.52-4.56 | |
| - at the eye-pass site 0x007C7D56 (the frame's and the reflection's) | 2 | 4.35-4.45 | |
| - at 0x0070E152 (the shadow maps) | 4-6 | 0.22-0.42 | |
| Do_RenderShape 0x007693E0 | 1224-1251 | 3.44-3.48 | 2.75-2.84 |
| slot 13 SetupTransformations 0x007C9230 | 1207-1234 | 0.18 | 0.15 |
| slot 15 PrepareGeometry 0x0077A310 | 1357-1385 | 0.43-0.44 | 0.31 |
| slot 14 SetupShaderPrograms 0x0077A1F0 | 1247-1275 | 0.59 | 0.47 |
| ApplyConstantMap 0x009A8E30 (inside slot 14) | 3069-3125 | 0.49-0.50 | 0.16 |
| SetVertexShaderConstant 0x007830C0 | 2622-2679 | 0.10 | 0.04 |
| SetVertexShaderConstantArray 0x00783180 | 45-52 | 0.02 | 0.35 |

(DrawSkinnedPrimitive 0x00767520 has no line in this run: the route holds its entry.)

Derived: the three shader slots are 1.20 ms; Do_RenderShape without them is 2.25-2.28 ms a frame, 1.8 us a shape -
two thirds of the draw side. That rest holds, per shape, the route's eye switch (the second eye's viewport and
constants) and two device draws; what each of them costs is not measured apart. Against the dual pass of
2026-10-30 (0.9 us a shape for one eye's rest, the three slots 1.25 us a shape and eye) the single pass pays the
slots once for both eyes (0.97 us a shape here) and the rest twice. The finish outside Do_RenderShape is about
1.1 ms (the list walk, DrawRenderPass, the shader states' begin and end, the skinned draws, the probe's own
timers). Linux and DXVK; the culler off, so about 13 % more draws than in play.

### The whole draw by step (measured 2026-11-12, runs obng-profile-anvil-docks/20261112-101334 and -101722)

`[Route] StereoDrawTimer=1` (a measurement, off by default) times, inside the route's whole draw, the device's
draw calls, every shader slot 10..19 and the render state's two calls
(`tools/hand-scripts/obng-measure-docks-draw-timer.ini`: the culler and the pass-steps probe off). Three steady
windows of 747-750 frames, about 1 190-1 240 whole draws a frame, per frame:

| step | ms a frame | us a draw | what it is |
|---|---:|---:|---|
| the whole draw (RouteDrawPrimitive's rebuild of 0x007672F0) | 3.06-3.17 | 2.57-2.58 | |
| slot 12 | 0.61-0.63 | 0.51 | 0x0077A1B0 for the three commonest shader classes (read in their vtables 0x00A90634, 0x00A9405C, 0x00A92844): a call of slot 2 of the object at shader+0x3C with a trailing 0 (pseudocode; Gamebryo's SetupRenderingPass, a proposal) |
| slot 14 SetupShaderPrograms 0x0077A1F0 | 0.47-0.50 | 0.40 | the constant maps |
| the device's draws (two eyes) | 0.48-0.50 | 0.19 a call, about 2 550-2 700 calls | DXVK |
| the eye switch | about 0.4 (derived: 0.35-0.37 us a switch) | | OBNG's own |
| slot 15 PrepareGeometry 0x0077A310 | 0.34-0.38 | 0.29 | the packing |
| slot 11 | 0.33-0.34 | 0.28 | 0x007C9F30 for the commonest class (vtable 0x00A90634, read), 0x008067F0 and 0x007F13B0 for the next two; Gamebryo's UpdatePipeline, a proposal |
| slot 13 SetupTransformations | 0.13-0.14 | 0.11 | |
| slot 10 | 0.06 | 0.05 | |
| slots 16-19 together | 0.05 | | |
| the render state's two calls | 0.02 | | |
| not named (the logic, the timers) | about 0.15 | | derived |

What that settles: the device's draw is cheap here (0.19 us a call), so one draw for both eyes is worth at most
0.25 ms at this place; the eye switch is 0.4 ms; and no single step holds the draw - six steps of 0.3-0.6 ms each.
Slots 11 and 12 (about 1 ms together) had no timer before. The draw side scales with the number of shapes at about
2.6 us each, so fewer shapes (the culler, instancing) reach every step at once, while a faster single step reaches
0.3-0.6 ms at best. Not measured: how often slot 12 sets a pass the device already holds from the shape before.
Linux and DXVK only.

### Slot 12 mostly repeats the pass object, hardly ever the states (measured 2026-11-12, run obng-profile-anvil-docks/20261112-104249)

The same switch counts, at every slot-12 call of the whole draw, whether the pass object (shader+0x3C) is the one
of the call before, and whether the property and effect state handed in (the renderer's +0x0C and +0x10) are the
same too. Eight windows at the docks: 90-91 % of the calls meet the pass object of the call before, 1.6-3.4 % also
its two states; 30-34 distinct pass objects a window. Upper bounds - skinned and direct draws between two whole
draws are not seen.

So a plain "the same as before, leave it out" in front of slot 12 reaches 2-3 % of its calls (about 0.015 ms a
frame): not worth building. What stays open is whether the pass setup has a part that depends on the pass object
alone (its render states) beside a part that depends on the shape's states (its textures) - then nine in ten calls
could leave the first part out. That needs slot 2 of the pass object read (not done), not another count.

### What slot 12's pass setup does (read 2026-11-12; no run)

Slot 12 0x0077A1B0 calls slot 2 of the object at shader+0x3C. For an NiD3DPass (vtable 0x00A882DC by RTTI
`.?AVNiD3DPass@@`, slot 2 = 0x0075FD90, read in the image; that the object is always of this class is unverified -
RTTI names no class derived from it) the body is 0x0075FD90..0x0075FE20 (read in the instructions; the export has
no file for it, the vtable is its only reference):

- It ends in `ret 20h` and reads none of its eight arguments: the setup depends on the pass object and on global
  state alone, not on the geometry or the property and effect state handed in. So the 2-3 % of "the same states"
  measured above was the wrong question - the arguments do not matter.
- Step 1: the pass's shader program at +0x58 (its slot +0x50 gives a handle) or the byte at +0x5C goes to slot +0xEC
  of the object at [0x00B42040].
- Step 2: when +0x30 is set, 0x007726C0 walks two linked lists of (state, value) pairs and hands each to slot +0x64
  of the object at [0x00B427A4] (pseudocode): the pass's render states and sampler states.
- Step 3: for each of the +0x2A (word) stages in the array at +0x24, 0x00772400 configures the stage: 0x007721E0
  sets the stage's texture (stage+4, prepared through the renderer's object at +0x8B8) with slot +0xE0 of
  [0x00B42758] and then the stage's states (pseudocode).
- Step 4: 0x00771790 switches the stages after the last one off, up to the limits at 0x00B28CB0 / 0x00B28CB8.

Derived: steps 1, 2 and 4 depend on the pass object's own fields; step 3 depends on the stages' textures, which
change from shape to shape while the pass object stays (the shader writes them before slot 12; where, is
unverified). With 90 % of the calls on the pass object of the call before, steps 1, 2 and 4 are repeats in nine of
ten calls - if the objects behind 0x00B42040 / 0x00B427A4 / 0x00B42758 do not already drop a state the device
holds (unverified; then the repeats cost only their loops). What share of the 0.6 ms a frame steps 1, 2 and 4
hold is not measured. A skip would be class C, and its risk is a render state left over from a draw this count
does not see (the skinned and direct draws, the eye switch).

### The pass setup's steps timed (measured 2026-11-12, run obng-profile-anvil-docks/20261112-105825) - put back

Four `[Timed]` entries beside the step timers (`tools/hand-scripts/obng-measure-docks-draw-timer.ini`, F40-F43).
The timers inflate everything: 6-7 million timed calls a window took the frame rate from 75 to 52-72 a second, and
slot 12 itself read 0.81 us a draw against 0.51 without them (about 30 ns a timed call, derived). Three windows:

| step | calls a setup | share of the setup's time | us a call (with the timer) |
|---|---:|---:|---:|
| the setup 0x0075FD90 as a whole | 1 | 100 % | 0.78-0.85 |
| step 3, the stages' configure 0x00772400 | 6.8 | 65-66 % | 0.075-0.082 |
| step 2, the render state lists 0x007726C0 | 1.05 | 6.6-6.8 % | 0.051-0.054 |
| step 4, the stage tail 0x00771790 | 1.3 (it has other callers) | 5.9-6.1 % | 0.038-0.040 |
| its own body (step 1 and the loop; holds the children's timer cost) | | 24-25 % | |

Derived: the part that depends on the shape (step 3) is two thirds of the setup; the parts that depend on the pass
object alone (steps 1, 2 and 4) are a third at most, with the timers' cost taken out about 0.2 us a draw at most -
under 0.25 ms a frame, of which nine in ten calls repeat. A stage's configure costs about 45 ns without the timer,
so the engine's state objects do drop most of what the device already holds (derived from the cost, not read).
Verdict: a skip of the pass-only part is worth 0.2 ms a frame at the very best against the risk of a left-over
render state - put back. The draw side's lever stays the number of shapes.

## 2026-11-12: the actors one level down at the docks, without the far throttle (measured)

`tools/hand-scripts/obng-measure-docks-actors-down.ini`: the far actors' routes off (they hold 0x00603CA0's and
0x00476D10's entries), `[Timed]` on the per-actor chain. Read first: the high actors' loop 0x00677EC0 calls the
actor's slot +0x1C0, which is 0x00605770 for Character (vtable 0x00A6FC9C), Creature (0x00A710F4) and
PlayerCharacter (0x00A73A0C) (read in the image by RTTI); 0x00605770 calls Actor::Update 0x00603CA0 and, on the
actor's process (+0x58), the HighProcess's (vtable 0x00A71814) slots 3 / 4 (0x0063BA30 / 0x0063A210) and 8
(0x00643640), and the actor's slot +0x368 (0x005FAAE0) (pseudocode).

Run `artifacts/shadow/obng-profile-anvil-docks/20261112-111142`, a window of 589 frames with 73 actors a frame;
run `-111523`, a window of 730 frames with 47-49 actors a frame (the timers took the first run to 48-60 frames a
second; the ranking holds, single numbers are inflated):

| item | ms a frame (73 actors) | us an actor (run 1 / run 2) |
|---|---:|---:|
| ProcessManager::Update 0x00678510 | 6.66 | |
| the skeleton update, ApplyAnimData 0x00471F20 (the flat route inside) | 2.27 | 31 / 34 |
| the character controller 0x00896000 | 1.34 | 20.2 / 20.1 |
| the animation step 0x00603500 | 0.72 | 10.8 / 12.8 |
| the animation update 0x00476D10 | 0.56 | 6.2 / 3.1 |
| 0x00471C00 | 0.55 | 7.6 / 1.6 |
| the high process's slot 4 0x0063A210 (run 2 only) | 0.40 at 47 actors | - / 8.5 |
| UpdateHighProcesses 0x00673C10 | 0.34 | |
| 0x005F6540 | 0.33 | 5.0 / 5.3 |
| Actor::Update 0x00603CA0 itself | 0.17 | 2.3 / 2.5 |
| the actor's slot +0x368 0x005FAAE0 (run 2 only) | 0.10 at 47 actors | - / 2.1 |

- The 0.90 ms a frame that 0x00605770 held without a timed callee in run 1 (12.7 us an actor) are the high
  process's slot 4 (8.5 us), the actor's slot +0x368 (2.1 us) and the timers of slot 8's 38 calls an actor (run 2:
  0x00605770's own part is 0.02 ms a frame).
- The character controller is the largest item nobody has worked on: 20 us an actor in both runs, 1.34 ms a frame
  with 73 actors - more than the animation step and 0x005F6540 together. The two entries in "Put back" (no support
  check for a standing actor, far or unseen actors on a lower rate) now have a measured base; the far throttle
  (`ActorFarWhole`) already leaves the controller out for far actors with the rest of the update.
- 0x00471C00 and the animation update differ by a factor between the runs (1.6-7.6 and 3.1-6.2 us): they depend on
  what the actors do, not only on their number.

### The character controller's parts at the docks (measured 2026-11-12, run obng-profile-anvil-docks/20261112-112300)

The existing `[Probe] ProcessManager=1` (`tools/hand-scripts/obng-measure-actors-probes.ini`: no far throttle, no
culler) with the docks script; six windows with 56-67 actors a frame:

| | per update | share of the updates |
|---|---:|---:|
| the controller's update 0x00896000 | 20-22 us | 100 % |
| the support check 0x008AE890 | 10 us | 100 % |
| the integrate 0x008902B0 | 13-14 us | 60-71 % |
| the moving bit set | | 50-67 % |

Per frame with 64 actors: the controller 1.41 ms, of it the support check 0.64 ms and the integrate about 0.59 ms
(derived from the calls and means; the means are printed to a microsecond). The same split as in the crowd scenario
of 2026-11-10/11 (knowledge/threading.md).

What that says about "no support check for a standing actor" (Put back): the actors whose integrate the engine
already leaves out are 29-40 % of the updates here, so the skip reaches 0.19-0.26 ms a frame at the docks without
the far throttle (derived), and less with it. Medium cost, and a standing actor must still notice the ground
leaving - it stays put back. The support check of the moving two thirds (about 0.4 ms) is the ground under a
walking actor and is not a repeat.

## 2026-11-12: near actors by where the camera looks (measured, a count only)

`[Route] ActorViewCount=1` (off by default; `tools/hand-scripts/obng-measure-docks-view-count.ini`) sorts every
update call of a near actor (within `ActorFarDistance`, so not throttled) by where it stands for the camera:
inside a cone of 75 degrees half angle around the eye pass's direction, in front but outside it, or behind; and by
its distance from the player in three bands. The place is the player's (with a head's height), the direction the
last eye pass's: the renderer's camera position (+0xA00+0x30) is 0 0 0 at that moment - the render is
camera-relative (measured in the run's samples; knowledge/culling-and-draw-setup.md has the origin global
0x00B3F92C) - while column 2 of the view is the world-space forward (measured: -0.616 -0.788 0 at the script's
heading of 218 degrees). The first run (20261112-112847) used the renderer's position and is void.

Run `artifacts/shadow/obng-profile-anvil-docks/20261112-113230`, the nine windows with actors after the first
(5 796 frames; the script turns the head through eight directions, so this is a mean over directions, not one
view), the far throttle on:

| band (units from the player) | near actors a frame | inside the cone | in front, outside | behind |
|---|---:|---:|---:|---:|
| under 1000 | 1.0 | 86 % | 14 % | 0 % |
| 1000-3000 | 9.7 | 60 % | 22 % | 18 % |
| beyond 3000 (to 6000) | 8.3 | 52 % | 29 % | 20 % |

19.0 near actors a frame (and 88 far ones, throttled). Outside the cone and beyond 1000 units: 7.9 a frame, 42 %
of the near actors; behind and beyond 1000 units: 3.4 a frame.

Derived: an update of a near actor is about 80 us without the throttle (Actor::Update 71 us and the high process's
slot 4 8.5 us, measured above). The far rule's rate (every 16th call) on the 7.9 would take about 0.6 ms a frame
at the docks; on the 3.4 behind only, about 0.25 ms. Occlusion is not in the count (an actor behind a wall inside
the cone counts as inside). Open before anything is built: an actor outside the cone can come into view within a
few frames of a head turn (the cone's 20 degrees of margin are five frames at 300 degrees a second), so it must
run at once when it enters the cone; and an actor in combat behind the player must not fight at a sixteenth of the
rate.

## 2026-11-12: the view rule for near actors (`[Route] ActorViewRule`, built, off by default; class C)

A near actor that stands outside a cone around the main camera's direction (`ActorViewConeDegrees`, 75; 90 = only
behind), at least `ActorViewMinDistance` units away (1000) and not in combat gets the far actors' rate (`ActorFarEvery`,
with the summed time and the summed animation steps); when it enters the cone its next call runs, as for a far
actor that comes near. It rides on `ActorFarWhole=1` (the same detour of Actor::Update 0x00603CA0).
`ActorViewAlternate=1` switches it by summary window for a measurement.

- The direction's source is the world scene graph's camera ([0x00B333CC]+0xDC; its world rotation at +0x64, first
  column, and its world translate at +0x88), not a render pass - so the rule does not depend on the culler, the
  stereo route or the pass mode. Measured in three docks runs with the head turned through eight directions:
  single pass (`obng-profile-anvil-docks/20261112-114811`: equal to the last eye pass's direction in every
  sample), dual pass (`obng-profile-anvil-docks-dual/20261112-115118`) and the flat game with `[Render] Enabled=0`
  (`obng-profile-anvil-docks-flat/20261112-115350`): the same sequence of directions in all three, the place the
  player's plus about 110 units. OBVR writes the head into that node (read by the OBVR session in its
  src/camera/CameraHook.cpp). Not run: the game without OBVR.dll at all.
- Combat: the actor's slot +0x334 (xOBSE: Actor::IsInCombat(bool), slot 0xCD; 0x005E6110 for Character and
  Creature, read: the process's package of type 0x0C or 0x0D), asked only for an actor the rule would take. No
  actor fought in the runs (0 kept for combat): the exception is covered by the unit flows and the read, not by a
  game run.
- Gain, single pass, alternating by window (measured): ProcessManager::Update 2.70-3.19 ms a frame with the rule
  against 3.35-3.69 without, about 0.6 ms; it took 6.4-10.9 of about 20 near actors a frame (and 41-47 far ones
  were throttled already).
- Open: the look in the headset on a head turn (an actor that enters the cone has stood still for up to sixteen
  frames and then moves that time's way at once); a run with a fight behind the player; occlusion (an actor behind
  a wall inside the cone is not taken).

### The view rule with a fight behind the player (measured 2026-11-12, run obng-view-rule-combat/20261112-120131)

`tools/hand-scripts/obng-view-rule-combat.txt` on the Gold Road (the Linux mod list, Walkers' hordes about): the
rule always on. The ten of the opening's cast placed 1500 units behind the player did not fight - from their
placement on, 7 440-7 510 calls a window stood behind in the 1000-3000 band and the calls at the lower rate rose by
about as many: the rule took them, as it should take actors that stand about. But a fight was already going on
behind the player beyond 3000 units (not placed by the script; which actors is not read - the hordes of this mod
list are the likely ones): for five windows 5 483-9 012 calls a window were kept at the full rate for combat (7 to
12 actors a frame), falling to 343 and 0 as that fight ended, while the calls at the lower rate rose by the same
amount. So the exception works in the game: an actor the engine counts as in combat is not taken, and it is taken
again when its combat ends. Not shown: that the fight went as it does without the rule (no comparison run); an
actor that flees or is attacked without a combat package (not read).

Put into the Windows game on 2026-11-12 with `ActorViewRule=1` (Nadi's go), cone 75 degrees, from 1000 units.

### A follower that a script puts beside the player (fixed 2026-12-31, in 0.1.6)

A player's report (Nexus, 2026-12-30): followers that teleport to the player (Vilja, Fergus, CM Partners, DK Follower)
overshoot the player, sometimes land above, and seem to teleport from a shorter distance.

- **Read** (tes4decomp): the scripts run before the actors' updates of the same frame (`TES::RunScripts`, then
  `UpdateProcessLists`), and `MoveTo` gives the actor its target's heading. **Derived:** a follower running up out of
  sight is at the view rule's rate. Put beside the player it is near, so its next update runs in that same frame -
  with the time and the animation steps of the calls left out on the road before, along the player's heading: past the
  player. The same kind of fault as the horse's leap after a dismount (0.1.2).
- **The fix** (`ActorFarUpdateLogic.h` NoteMoved): the update is what walks an actor. When calls were left out and the
  actor stands more than 16 units from where its last update left it, something else put it there; nothing is owed and
  the call runs at once with the frame's own time and step. No setting of its own; `ActorFarWhole=0` turns the route off.
- **Measured** with `tools/hand-scripts/obng-follower-teleport.txt` (flat, no other mods, about 18 ms a frame, one run
  each, eight teleports a run), the way of the first update after the teleport:

  | Run | Calls left out before | First update | From the player 60 calls later |
  | --- | --- | --- | --- |
  | Before the fix | 0 - 11 | 5.8 - 56.7 units | 28 - 59 units |
  | With the fix | 0 - 13 | 5.5 - 7.4 units | 26 - 43 units |
  | Before the fix, `ActorViewRule=0` | 0 | 5.5 - 7.8 units | 26 - 38 units |

  Before the fix the step mostly grew with the calls left out: 26 units after 3, 37 after 5, 50 after 10, 57 after 11.
- **The shorter distance: not seen.** From 5000 units behind, without a teleport, the actor was within 200 units after
  19.2 s before the fix, 17.1 s with it and 17.7 s with `ActorViewRule=0`. The fix does nothing on that way, so the
  2 s between the first two are the spread between runs.
- **Landing above: not seen.** At most 10.6 units above the place of the teleport before the fix and 3.9 with it, on a
  slope. Not run: the mods named in the report, a town or an interior.
- **What the rule saves is kept.** The release build's log in a run of its own: all eight teleports recognised, after 1 to
  15 calls left out (after 15 the call would have been handed 107 units); an actor moved away out of sight runs once
  and is then left out again. At the Anvil docks no actor counted as moved. There 3 070 - 4 331 calls were left out in
  a 10 s window, against 4 019 - 5 640 in the run before the fix: fewer near actors stood outside the cone (1 259 -
  2 252 calls against 2 145 - 3 383), and in both runs the calls left out are what the rates give, 3 of 4 inside the
  cone and 15 of 16 outside.
### The view rule's hidden part (`[Route] ActorViewHidden`, built 2026-11-12, off by default; class C)

An actor inside the cone whose scene node (the reference's +0x3C) the occlusion culler left out of the walk in one
of the last two eye passes - its bound drew no pixel against the frame's depth - gets every
`ActorViewHiddenEvery`-th call (4; gentler than the far rate, because it can come round a corner with no margin of
angle), from the same distance on and not in combat. Only where the culler's node cull runs (the single pass, or
the flat game with `OcclusionCullFlat=1`); elsewhere the cone alone decides. `ActorViewAlternate=2` switches only
this part by summary window. The answer comes from the depth test, so what shows through a grating's gaps is not
hidden (Nadi's condition, 2026-11-12: "not at gratings one can see through").

- The docks, single pass, the part alternating (run `obng-profile-anvil-docks/20261112-120931`, measured): of
  13-17 near actors a frame inside the cone the culler left out 0.3-2.7; ProcessManager::Update in the standing
  windows 2.31 / 2.32 ms with the part against 2.51 / 2.30 without - no gain that shows (two actors at three
  quarters of 80 us would be 0.12 ms). The docks are an open place; a walled town or an interior is not measured.
- The new game's prison (run `obng-cull-newgame-bars/20261112-121203`, measured, the distance set to 0 for the
  run): the part took one actor a frame throughout - Baurus (00032A17), waiting behind the walls, which is also the
  "one node a pass" the node log of 2026-11-11 left open - and for a window each Glenroy (00032A16) and the Emperor
  (00032A18) at the same place. Nobody else: the count of calls taken equals one actor a frame, so the prisoner
  in the cell opposite, behind the bars, was never taken as hidden. Not shown: the Blades standing at the bars
  (the run does not say that they came that far), and Windows, where the bars defect of 2026-11-11 is still open.

### The hidden part in a walled town: the Market District (measured 2026-11-12, run obng-profile-market/20261112-124619) - put back

`tools/hand-scripts/obng-profile-market.txt` (the docks script's head turns at `coc ICMarketDistrict01`, the
Windows mod list, single pass), the cone rule on, the hidden part alternating. The first run (20261112-124259)
stood still after thirteen seconds: a mod's "Quest added" box pauses the world; the script closes menus at every
mark since. Ten windows:

- 20-34 near actors a frame and none far (the district is its own world space); 8-18 of them inside the cone, and
  2-8 of those nearer than 1000 units, where the rule takes nobody.
- Inside the cone and left out by the culler: 0.05-1.9 a frame. The part took 0.2-1.8 a frame in its windows.
- ProcessManager::Update with the part 3.10-4.06 ms a frame, without 2.61-5.46: the spread between windows (a fight
  began in the second half: up to 5 911 calls a window kept for combat) is larger than anything the part could
  gain - at one to two actors and three quarters of 80 us that is about 0.1 ms.

With the docks (0.3-2.7 a frame) that is two places where the culler's node cull leaves out one or two actors of
the ten to eighteen inside the cone. The part works and holds Nadi's condition at the bars on Linux, and gains
about 0.1 ms: it stays off and is put back. What would change the picture is a count of actors hidden as a whole
that the node cull does not reach (it asks only nodes whose draws were all hidden before) - not looked at.

## 2026-11-12: the references' animation update (`[Route] ReferenceAnimEvery`, built, off by default; class C)

What 0x00440400 on g_TES is (read; the backlog had it as "not read", 0.71-1.0 ms a frame): it clears
[0x00B33C28] and jumps - in an interior into TESObjectCELL::UpdateReferenceAnimations 0x004CCC50 (proposal) for
the one cell ([tes+0x34]), outside into 0x00482470, which calls 0x004CCC50 for every cell of the grid ([tes+0x08]:
its size at +0x0C, the cells at +0x10, eight bytes each). That is the caller knowledge/render-thread-outside-the-
pass.md left unverified. 0x004CCC50 calls slot +0x160 of each reference of the cell that is no actor (or an actor
with +0x78 set, or 0x0045A500), 0x004E3F30 for a plain reference.

Measured at Anvil's docks with the Windows mod list (`tools/hand-scripts/obng-measure-docks-ref-animations.ini`,
run `obng-profile-anvil-docks/20261112-130655`): 25 cells and about 4 760 calls of 0x004E3F30 a frame; 0x00482470
0.89-1.68 ms a frame with a timer on every call, the cells' own walk 0.13-0.14 ms of it.

The route (`plugin/src/ReferenceAnimRate.cpp`, `src/engine/scene/ReferenceAnimRateLogic.h`): a reference found
with nothing to do (0x004E3F30's own gates, read again after its call) is called again only in one frame of n from
the cell's loop; one with something to do every frame; any other caller gets the original. Lights and references
with an NPC's or a creature's base (types 0x1A, 0x23, 0x24, for which 0x004E3F30 calls slot +0xFC first) are never
left out. `ReferenceAnimAlternate=1` switches it by window. n = 4 in the runs.

Run `obng-profile-anvil-docks/20261112-133246` (the route timing the calls that run, by kind; per frame, the
steady windows):

| kind of reference | calls a frame | ms a frame without the route | with it |
|---|---:|---:|---:|
| nothing to do | 4 709 (1 182 with the route) | 0.30-0.32 (0.06-0.07 us each) | 0.05 |
| an NPC's or creature's base | 71-76 | 0.18-0.36 (2.6-4.8 us each; 1.0-1.1 while the head turns) | the same |
| a controller manager with sequences | 10 | 0.003 | the same |
| lights | 1 | 0.003 | the same |
| animation data on a plain reference | 0 | | |

- The gain is the idle references' 0.26 ms a frame (0x00482470: 0.51-0.70 ms with the route against 0.62-0.77
  without). Not the 0.6-0.7 ms hoped for: an idle reference's gate costs 60-70 ns here, not the cold loads the
  sampler showed on 2026-11-08; n = 16 would add 0.03 ms.
- What stays is the 71-76 actors' call - the animation update 0x00476D10 outside Actor::Update that the far
  actors' fix sums (2026-11-11: 0.12-0.16 ms a frame for the far ones; here all of them, and three times dearer
  while the head turns).
- Noticed late: one reference in ten windows (found with something to do on its turn); 0 in the run before
  (`...-132903`). No call ran without a slot in the table.
- Open: the look at doors, levers and flames in the headset (a start up to three frames late); interiors.

### What makes the actors' animation call dear: the arrival, not the head's turning (measured 2026-11-12, run obng-profile-anvil-docks-still-first/20261112-134643)

`tools/hand-scripts/obng-profile-anvil-docks-still-first.txt` stands forty seconds before the eight head turns
(`obng-measure-docks-anim-phases.ini`: the references' route on with its time by kind, a summary every 5 s). The
windows mapped onto the marks by the clock both logs share (the HandScript marks' "tick" and the culler's "totals
qpc"). The cells' loop's call for the 44-185 actors a frame (an NPC's or creature's base - 0x004E3F30 steps their
animation through 0x00476D10):

| phase | windows | us a call | ms a frame | ProcessManager::Update | frames in 5 s |
|---|---|---:|---:|---:|---:|
| the forty seconds after the arrival, standing | w09-w16 | 17-77 | 1.8-6.4 | 3.7-11.2 ms | 88-260 |
| standing on | w17-w18 | 5.5-9 | 0.7-1.2 | 3.5-4.0 | 195-274 |
| the eight head turns | w19-w24 | 5.5-8.6 | 0.49-0.80 | 3.2-4.1 | 242-373 |
| standing after the turns | w25-w33 | 6.8-28 | 0.6-1.6 | 3.7-7.2 | 138-302 |

So the head's turning costs nothing extra; the earlier reading "three times dearer while the head turns" was the
arrival, which the docks script's turns used to follow at once. For about thirty seconds after arriving the
actors' animation calls cost ten times their later price and the frame rate falls to 18-52 a second (Linux,
harness); later in the run it rises again (w29-w31, standing) without a turn. Not known: what the call does then
(first sequences, blends, loads - 0x00476D10's callees were not timed), and whether Windows shows the same.

### The three routes together (measured 2026-11-12, run obng-profile-anvil-docks/20261112-134958)

`tools/hand-scripts/obng-measure-docks-three-routes.ini`: the far actors' whole update (every 16th call beyond
6000 units), the view rule (75 degrees, from 1000 units) and the references' rate (every 4th frame) switched on
and off together by 10 s window, the culler on in both. The steady windows after the turns, per frame:

| | ProcessManager::Update | 0x00482470 (references) | the two | UpdateStep |
|---|---:|---:|---:|---:|
| all three on (w11, w13) | 2.69 / 2.72 ms | 0.64 / 0.83 | 3.33 / 3.55 | 16.3 / 18.2 |
| all three off (w10, w12, w14) | 4.93 / 4.97 / 4.47 | 0.81 / 1.00 / 0.84 | 5.74 / 5.97 / 5.31 | 18.4 / 22.6 / 17.5 |

The three together: about 2.0-2.6 ms a frame on the measured parts at the docks (about 40 far actors left out a
frame, 6-8 near ones taken by the view rule, 3 530 references left out). The whole run was slower than the
morning's docks runs (27-61 frames a second against 75; UpdateStep 16-30 ms against 13.2) - not explained; the
OBVR.dll in the game changed between them (a59e316b) and nothing here separates that from other causes. This is
what the Windows game now has on (the three keys are set there).

### The arrival: first-time work, and how much depends on what is cached (measured 2026-11-12, three runs)

The same still-first docks run three times in a row (Linux, Windows mod list, single pass):

| run | after | the thirty seconds after the arrival | the actors' animation call | frames in 5 s |
|---|---|---|---:|---:|
| `...-still-first/20261112-134643` | OBVR's own runs with a new OBVR.dll | UpdateStep 41 ms, RenderFrame 20 ms; Input 0.18 ms and Sound 0.24 ms (0.03 later) | 1.8-6.4 ms a frame | 88-260 |
| `...-still-first/20261112-140045` | the run above | UpdateStep 18-31 ms for about 25 s | 1.4-2.4 | 161-297 |
| `...-still-first/20261112-140513` | the run above | none after the load's own window | 0.2-1.1 for 10 s | 341-376 (75 a second) |

- Run 3 timed the animation update's callees (`obng-measure-docks-arrival.ini`): in the load's window and the ten
  seconds after it the time is in 0x00474070 (22.5 ms a frame in the load's 26 frames, about 1 ms a frame after;
  5 calls a frame) - the function that adds an animation to the actor's keyframe manager (its error string
  "Unable to add '%s' to keyframe manager on '%s'", read in re/export/rea-all 0x474070.c): the actors' first
  animations being set up on the main thread. The other callees stay under 0.1 ms.
- Run 2 had `tools/thread-sampler.py` beside it (each thread's CPU time from /proc twice a second): in the
  arrival the main thread ran 0.74 of each second against 0.81-0.87 later, the DXVK thread and the sound mixer
  no more than later, and the machine was busier (35 % of its sixteen threads against 19-23 %) - the main thread
  waited, on something outside the game's own threads. Input and Sound six times dearer in run 1 point the same
  way (both are system calls under Wine). Derived, not measured: files not yet in the page cache (the Windows mod
  list lives on an ntfs3 NVMe partition) and, for RenderFrame, first-time shader work.
- So: the first arrival after other work is slow for up to half a minute, a second arrival at the same place
  hardly. What a modern engine does instead: animations (and meshes, textures) streamed in on worker threads
  before they are needed, not set up on the main thread on first use. Not measured on Windows; not yet measured
  with a cold page cache on purpose (needs `drop_caches`, root).

### The arrival with a cold page cache: not the disk - the number of actors (measured 2026-11-12, run obng-profile-anvil-docks-still-first/20261112-141835)

Nadi dropped the page cache (`drop_caches`, fincore: the archives 0 bytes resident), then the still-first run with
`tools/thread-sampler.py` now also counting each thread's reads (/proc/<pid>/task/<tid>/io):

- The load itself (ready to placed, 12 s): the main thread read 45 MB a second from the disk. The thirty seconds
  after it: 1.3 MB a second from the disk (17 MB a second through read calls, served from the cache), 0.2 and 0.0
  later. The disk is not what the arrival waits on; the derivation above ("files not yet in the page cache") is
  refuted.
- The arrival was moderate again: UpdateStep 17-26 ms for about 35 s, the keyframe manager's adds (0x00474070)
  0.6-4.5 ms a frame for 25 s.
- What differs between the four still-first runs is the number of actors: skeleton updates and far actors' calls
  a frame in the windows after the arrival - run 134643 (severe) 21-25 / 31-113, run 140045 (moderate) 21-28 /
  42-77, run 140513 (none) 21-25 / 16-27, the cold run (moderate) 21-31 / 80-226. The run without an arrival cost
  had a quarter of the far actors. Derived: the half minute after an arrival is the actors who come into the
  loaded area getting their first animations set up on the main thread, and it grows with how many come - where
  that number comes from (the town's NPCs, Oblivion Walkers' hordes, both) is not separated.

### Who the actors at the docks are (measured 2026-11-12, run obng-profile-anvil-docks-still-first/20261112-142459)

`tools/hand-scripts/obng-measure-docks-arrival-census.ini`: the actor census on (it takes Actor::Update's entry,
so the far actors' route is off in this run), the keyframe manager's adds 0x00474070 timed. The plugin indices
from the run's load order as `tools/run-with-windows-mods.py` builds it (the Windows list, then what only Linux
has, masters first - reconstructed, not read from the game): 00 Oblivion.esm, 02 Better Cities Resources.esm,
38 OblivionWalkers.esp, 3F Maskar's Oblivion Overhaul.esp; FF = made in the game.

- After the arrival 52-63 actors are updated a frame, 18-23 of them within 6000 units. Half have a reference
  made in the game (FF): 23 in the first window after the load, growing to 35 over the next thirty seconds while
  the other prefixes stay. By base: 15-17 from OblivionWalkers.esp (the hordes), 8-21 Better Cities, 10-17
  Oblivion.esm, 7-9 bases made in the game, 3-5 Maskar's Oblivion Overhaul.
- The keyframe manager's adds: 659 a frame for the load's 14 frames (41.7 ms a frame - the hitch of the load
  itself), then 5-23 a frame at 0.9-1.8 ms a frame for thirty seconds - while the actors made in the game go
  from 23 to 35 - and none after. So the arrival's tail is mostly actors that are made or come in after the load,
  each setting up its first animations on the main thread; Walkers' hordes are about a third of the actors, not
  most of them, and which of the twelve that came later were Walkers' is not separated.
- Without the far route the actors' frame stays at 4.3-8.3 ms (ProcessManager::Update) and UpdateStep at 15-33
  ms through the whole run - the route (on in play) is what keeps the docks near 75 frames a second.

### How far the docks are from 11.1 ms (derived 2026-11-12 from run obng-profile-anvil-docks-still-first/20261112-140513)

The thread sampler beside the warm run (the far actors' route and the references' rate on, the culler on, no view
rule; 74.6 frames a second, the harness's 75 Hz cap): the main thread used 0.78 / 0.73 / 0.80 s of CPU a second
standing / turning / standing - 10.5 / 9.8 / 10.7 ms a frame against the 11.1 ms of 90 Hz. Unverified: whether a
part of that is a spin-wait (OBVR's frame clock, a driver) rather than work; on Windows nothing of this is
measured.

### The main thread's 10.5 ms are work, not a spin (derived 2026-11-12, no further run)

OBVR's capture of the same warm run (`.../20261112-140513/OBVR-performance-1-2-report/report.md`) has the frame's
waits: `poses_wait` (WaitGetPoses) 2.50 ms mean, `present` 1.01 ms, `pacing_vsync` 3.09 ms - the last is not a
wait but an interval OBVR marks from the poses to the predicted vsync (read in OBVR's src/render/
HeadsetRenderer.cpp, the Mark call with posesTick and m_vsyncTick). At 74.6 frames a second the frame is 13.4 ms;
the main thread was off the CPU 2.7-3.6 ms of it (the sampler: 0.73-0.80 s of CPU a second), which is the poses
wait and a part of the present - so the waits block, they do not spin, and the 9.8-10.7 ms a frame are the
game's, OBNG's and OBVR's work. At the docks on Linux that leaves 0.4-1.3 ms to 11.1 ms. Also in the capture:
`present` p99 12.6 ms and `scene_pass` max 50 ms - single long frames, not looked at.

## 2026-11-12: OBNG's own code in the scene pass, measured by step (R1)

The eye switch's port steps timed (`[Route] StereoDrawTimer`, `tools/hand-scripts/obng-measure-docks-switch-steps.ini`,
run `obng-profile-anvil-docks/20261112-151057`, the docks, the culler off; three windows of 633-737 frames, about
1 410 applied switches a frame). Per applied switch (a switch to the second eye and back):

| step | calls a switch | ns a call | ms a frame |
|---|---:|---:|---:|
| GetVertexShaderConstantF (c0..c47, before and after the re-apply) | 2 | 34-35 | 0.095 |
| the constants' re-apply (the engine's own map) | 1 | 90 | 0.13 |
| SetTransform(VIEW) (there and back) | 2 | 20-22 | 0.057 |
| SetVertexShaderConstantF (the carry and the restore) | 1.17 | 31-32 | 0.051 |
| SetViewport (there and back) | 2 | 11-12 | 0.031 |
| write rows / read view / GetViewport (the draw's eye check) | 2 / 1 / 1.1 | 8-14 | 0.055 |
| the rest: the switch's own logic (axes, rows, the carry's compares) and the timers | | | about 0.2 |

The switch is 0.44-0.46 us with these timers and 0.37 without (this morning): about 0.6 ms a frame timed, 0.5
untimed. Each device call is cheap (11-35 ns); the re-apply is the engine's and needed. What is reachable in the
same computation (class A): the switch's own logic (a part of about 0.1 ms) and possibly the two SetTransform
calls for draws with a vertex shader (0.06 ms; whether any routed draw uses the fixed-function transform is
unverified). The culler's own work at the docks was 0.68 ms a frame (decide 0.26, the tests' issue 0.25, the
results' read 0.17; run 20261112-085817): ~1 000 tests a pass, 82 % of them confirming a draw that is visible.

## 2026-11-12: S3 - the culler tests a visible draw in one frame of four; the eye switch's clock reads only for a measurement

- **`[Route] OcclusionCullVisibleEvery`** (class C, built, 1 = as before): a draw found visible is tested again in
  one frame of n (its turn from its handle, and anyway after n frames); a draw skipped on a hidden verdict, one
  with a hidden verdict on record and one never tested are tested every frame as before
  (`OcclusionCullLogic.h` TestDue, its flows in `plugin/tests/OcclusionCullLogicTest.cpp`). The culler can only
  skip less, never more: a draw that has just become hidden is drawn up to n - 1 frames longer, as without the
  culler. `OcclusionCullVisibleAlternate=1` switches it by window.
- Run `obng-profile-anvil-docks/20261112-152535` (`tools/hand-scripts/obng-measure-docks-cull-visible.ini`, n = 4,
  alternating; the culler's own lines per eye pass, one eye pass a frame):

| per eye pass, the steady windows | rule off (w06, w10, w12) | rule on (w05, w09, w11, w13) |
|---|---:|---:|
| tests | 995-1 019 | 369-393 (613-628 visible ones left out) |
| the tests' issue (end tests) | 0.238-0.246 ms | 0.101-0.106 |
| the results' read (collect) | 0.182-0.187 ms | 0.077-0.088 |
| draws skipped | 13-14 % | 13-14 % |
| skips unconfirmed (the popping's bound) | 0-40 | 0-108 (0 in the last three) |
| the eye pass with the culler (pass ms) | 3.67 (paused windows), 3.89 | 3.37-3.58 |

  So about 0.24 ms a frame of the culler's own CPU time, and the eye pass 0.1-0.3 ms shorter; the GPU's share
  (the test rectangles rasterized) is not measured. In the windows w10-w13 the world stood (a message box after
  the "still" mark: ProcessManager::Update 0 calls) - the scene was drawn the same; the docks script now closes
  menus every ten seconds of its last forty.
- **The eye switch** (class A): the switch reads the clock only with `StereoDrawTimer` (four reads a switch
  before), and the view probe's eye phase is a plain store (two locked exchanges a switch before; writer and
  readers are the render thread's). Derived from the instruction counts: 0.05-0.1 ms a frame at 1 410 switches.
  Not shown by measurement: the baseline run with the previous DLL (`...-152303`) had an eye pass of 3.69-3.85 ms
  in its steady windows against 3.67 in the new run's paused ones - within what two runs differ by.

## 2026-11-12: U1 - how many of an eye pass's draws could be one instanced draw (measured)

`[Route] StereoDrawTimer`'s instance count (`plugin/src/InstanceGroupLogic.h`, `StereoDrawTimer.h`): every eighth
frame, every pass setup (slot 12) of the whole draw for the eyes, keyed by the geometry's model data (+0xB4) and the
pass object (shader+0x3C), then also by the property state's ten slots and the effect state's five dwords. The culler
off (`obng-measure-docks-switch-steps.ini`). Runs `obng-profile-anvil-docks/20261112-153638`,
`obng-profile-market/20261112-153910` and `-154248`:

| place | pass setups a pass | groups by mesh and pass | draws in groups of 4+ | largest | and the same property pointers |
|---|---:|---:|---:|---:|---:|
| Anvil docks | 1 078-1 113 | 655-718 (34-39 % fewer) | 226-345 | 12 | 0-1 % fewer |
| Market District | 758-979 | 462-550 (39-44 % fewer) | 172-351 | 25-30 | 4-8 % fewer |

Which property differs between two draws of one mesh and pass (Market District, 23 495 and 30 299 pairs): the
material property (slot 2) in 86-93 %, the shader property (slot 4) in 84-91 % - but its class (vtable) in 0 % -, the
alpha property in 22-23 %, vertex colour 18-20 %, stencil 13-15 %, the texturing property (slot 6) in 2 %. So the
copies of a mesh share their textures and their shader class; each has its own material and shader property object
(whether their contents differ is not read). The effect state adds nothing beyond the properties.

Derived: instancing could merge about a third to two fifths of the eye pass's whole draws (groups up to 12 at the
docks, 30 in the town), about 0.9-1.1 ms a frame at the measured 2.6 us a draw - if the merged draw runs its own
vertex and pixel shaders that take per instance what the engine uploads per draw now: the world transform, the
lights in model space (0x007C9140), the material and the shader property's values. That shader work is what makes it
huge; the textures do not stand in the way.

## 2026-11-12: V1 - what an instanced path would have to carry per instance (measured)

The instance count extended (`plugin/src/StereoDrawTimer.cpp`, read under SEH; `InstanceGroupLogic.h`): within a
group of one mesh and pass, besides the ten property slots, the material's values (NiMaterialProperty +0x1C..+0x53,
xOBSE NiProperties.h), the shader property's flags (+0x1C) and alpha (+0x20), its lights (BSShaderLightingProperty's
list, head +0x70, count +0x78; walked with Gamebryo's node layout next +0 / element +8 - unverified), and the pass's
two programs (pass +0x44 / +0x58). Runs `obng-profile-market/20261112-155012` and `obng-profile-anvil-docks/20261112-155207`:

| differs within a group of one mesh and pass | Market District | Anvil docks |
|---|---:|---:|
| the material object / its values | 79-90 % / 20-35 % | 91-92 % / 16-17 % |
| the shader property object / its class / its flags / its alpha | 77-90 % / 0 / 0 / 19-35 % | 96-97 % / 0 / 0 / 16-17 % |
| the lights (set / count) | 0-2 % / 0-1 % | 7-11 % / 7-11 % |
| the textures (texturing property) | 0-2 % | 0 % |
| the programs | 0 % | 0 % |

The grouped draws' pass objects: up to 8-17 a pass; 2-4 of them cover 80 % and 3-6 cover 90 % of the grouped
draws, the largest alone 56-81 %.

Derived: the copies of a mesh mostly share textures, programs and lights; what differs per instance is the world
transform, the lights' model-space positions that follow from it (0x007C9140), and - for a sixth to a third of them
- the alpha (material and shader property together: fading objects). An instanced path would need instanced
versions of the programs of two to six pass objects, taking the world transform and an alpha per instance and the
lights in world space once. Not yet read: which programs those are (their names and constant maps).

A crash in the Market District run (the first of its kind in the artifacts): an access violation reading 0x5A4 at
0x0048E811 in 0x0048E740, called from TESObjectREFR::RunScripts 0x004D7190 (xOBSE) - a list walk on a reference's
script data hitting a bad node, after the scripted head turns. Not attributed: OBNG's code in that run only read
(the count under SEH, the timers); the far actors' route was on; OBVR.dll was its new build a59e316b (the "Yield"
and "Stagger watch" lines just before), Walkers and the Windows mod list's quests were loaded.

## 2026-11-12: W1 - the programs of the groupable draws (measured, read)

The instance count names the largest pass objects with the device's programs (runs
`obng-profile-anvil-docks/20261112-160123`, `obng-profile-market/20261112-160355`); the bytecode matched against the
shader packages and disassembled - the table and what it means in `knowledge/draw-instancing.md`. The largest pass
(56-81 % of the grouped draws at both places) draws with SLS2003.vso (33 instructions) and SLS2003.pso (22): a
directional light with fog and a projected map. Per instance: the world transform and an alpha. The instanced path
sized (derived): instanced versions of 1 (most of the gain) to 4-5 program pairs of 22-43 vertex and 22-88 pixel
instructions (SM3LL011.pso with 185 is the exception, 4 % in the town), plus the collecting draw path - large, no
longer huge.

## 2026-11-12: Y1 M2/M3 - the instanced draw of SLS2003 groups (`[Route] DrawInstancing`, built, off by default; class C)

What is built and what it must share: `knowledge/draw-instancing.md`, "The instanced path as built". Runs (Linux,
DXVK, the Windows mod list, single pass, the routes as played):

| run | what | result |
|---|---|---|
| `obng-profile-anvil-docks/20261112-170441` | mode 1, every light in the key | 631 of 915 records a frame waited; ModelViewProj, light, pixel constants, textures, programs equal for every copy; ShadowProj derived apart for 22 % |
| `-171014` | the first light only | nothing more apart; splits: vertex colour 75 032, stencil 3 720, alpha 2 232 records split off their mesh by property pointer |
| `-171607`, `-171912` | small properties by value, both shadow forms | groups at the mesh's limit (280 732 against 279 995 by pass and mesh); ShadowProj = the copy's own world rows, error 0; c7.y (fog) apart for 734 |
| `-172316` | the record's dword in the key | every check clean; the one ModelViewProj case over 1e-4 in the run 2.0e-4 |
| `-173641` | mode 2, on in every second frame | 109 instanced groups a frame for 360 copies, 0 fallbacks; the pass lists' draws 0.25-0.27 ms a frame less in the frames with it on (2.85-3.76 against 3.10-4.01 ms) |
| `obng-anvil-bc-eyedump/20261112-173950` | the eye frames, alternating | the barrels' iron bands apart (their highlight pass) |
| `obng-anvil-bc-eyedump/20261112-174831` | geometries with more passes drawn at once | no difference beyond frame-to-frame noise |
| `obng-profile-anvil-docks/20261112-175454` | mode 2 as it stands | 0.15-0.26 ms a frame less (3.62-4.29 against 3.84-4.49 ms), 4-6 %; 81 records a frame left out as multi-pass |
| `obng-profile-market/20261112-175728` | the same in the Market District | no gain (-0.07 to +0.07 ms): of 341 records a frame 108 multi-pass and 79 skinned, 87 waited |

Costs inside (docks): the record step 0.10-0.18 ms a frame, an instanced device call 0.8 us with everything it sets
and puts back (two a group, one an eye). The earlier window-by-window comparison (`-172611`, `-173157`) showed the
eye pass 0.3 ms slower in the on windows - the windows differ in what the camera looks at; the frame-by-frame split
of one window is the comparison that holds.

Derived: as it stands the path is worth about 0.2 ms a frame where copies of single-pass meshes dominate and nothing
in a town; the barrier is the multi-pass geometry. Next lever: clip positions bit-identical to the engine's
(ModelViewProj per copy and eye computed with the engine's own matrix calls), so that multi-pass geometries may wait
too - not built, not measured.

### A0: what multi-pass geometry would add in the Market District (measured 2026-11-12, run obng-profile-market/20261112-180719)

Mode 1 with `DrawInstancingMultiPass=1` (`tools/hand-scripts/obng-measure-instancing-multipass.ini`): every record
that could wait if bit-identical positions were built. Steady windows: 640-830 records a frame in the pass lists,
212-279 waited, in groups that leave 56 records a frame out at most (last window: 182 474 records in 140 526 groups,
748 frames); the rest at once - other programs than SLS2003 ("pass not predicted") 270-310 a frame, skinned 64-194,
first of list 33. Every constant check clean for the multi-pass copies too (ModelViewProj largest 8e-5, ShadowProj as
the copy's world rows exact). Derived: the bit-identical positions (option A) would reach about 56 draws a frame
here, at about 2-3 us each 0.1-0.15 ms before their own overhead - not worth building; the town's draws are other
programs and skinned bodies. Draw instancing stays off by default, worth about 0.2 ms at the docks; put back.

### P2: draw instancing on in the Windows game (2026-11-12)

OBNG.dll of 1bdaca1 (md5 990d8837...) into the Windows game, `[Route] DrawInstancing=2` in its OBNG.ini (backups
of the DLL of a014c88 and the INI before the change in the session's scratchpad). Untested on Windows and in the
headset until Nadi says otherwise. Whether the Windows build of the stack answers the device's Get calls (the
instanced draw reads the vertex registers back) is unverified there; where it does not, every group falls back to
single draws (the summary's "fell back: device").

## 2026-11-12: P1 - the Market District's frame as played (measured, run obng-profile-market/20261112-182234)

The routes as played on Windows after P2 (`tools/hand-scripts/obng-measure-market-play.ini`), the Dream Air's frame
size (an eye of 4036x3376), Linux and the Beyond at 75 Hz, `tools/thread-sampler.py` beside the run, OBVR's capture
and render sampler.

- **Frame rate**: 41-72 frames a second by window (411-723 frames in 10 s) - the town does not hold 75 Hz here; the
  compositor showed 40 % of the frames more than once.
- **GPU** (the compositor's frame timing, 4 765 frames): the application's GPU time before submit 9.75 ms median
  (p75 11.2, p95 14.0), after submit 4.2 ms, in all 14.6 ms median (p95 20.8) - over the 13.3 ms of 75 Hz and far
  over the 11.1 ms of 90 Hz. OBVR's own GPU timing (`GpuTiming=1`) wrote zero durations in this run (for OBVR).
- **Main thread** (thread sampler, steady phase): 0.68-0.78 s of CPU a second at 41-57 frames a second - 14-18 ms of
  work a frame (the docks: 10.5 ms).
- **Where the main thread's frame goes** (the [Timed] lines, a steady window of 418 frames, ms a frame): UpdateStep
  23.8 in all, of it RenderFrame 10.9 (the driver - cull walk and finish - 7.9, of that the eye pass's finish 6.0
  with 1 364 draws a pass and 291 left out by the culler; the rest of the render 3.0), the actors' process manager 4.5
  (the high actors' loop 4.25, ApplyAnimData 1.48 for 25 actors), the cells 1.8 (grid update 0.67, the references'
  animation 0.59, the selected nodes 0.55), 0x004424D0 0.68; the waits (the poses 3.9 ms mean) fill the rest.
- **The render sampler** (in-pass samples of the steady phase, 14 194): the engine's own code 45 %, D3D9 (DXVK)
  18 %, OBNG.dll 16 %, Oblivion Frame Fixes' copier 4 %, OBVR 4 %.

Derived: in a town at the Dream Air's size the GPU is the first wall - 14.6 ms of the application's GPU work a frame
against 11.1 ms at 90 Hz, the same hardware on Windows (unverified there) - and the main thread the second, 14-18 ms
against 11.1. Neither is one item: the GPU needs about a quarter off, the main thread about a third. What fills the
GPU's 9.75 ms is not measured (OBVR's timer gave zeros).

## 2026-11-12: G1, G0, C1, C2 - the Market District's GPU by step, two frame sizes, the actors, the eye pass's draws

### G1: the GPU time by step (`[Probe] GpuPasses`, built; measured, run obng-profile-market/20261112-183740)

`plugin/src/GpuPassTimer.{h,cpp}`, `GpuPassTimerLogic.h`: Direct3D 9 timestamp queries around the actor shadows step
0x004073D0, every non-empty pass list of every accumulator finish (by finish, pass id, records, the first record's
shader class by RTTI) and the image space step 0x007B48E0, one frame of four, read back without waiting
(`tools/hand-scripts/obng-measure-market-gpu.ini`). 0 frames lost, 0 disjoint. Per frame, the routes as played, the
Dream Air's frame size:

| window | frames in 10 s | actor shadows | eye pass's lists | all lists | image space | first stamp to last |
|---|---:|---:|---:|---:|---:|---:|
| heavy (w03-w05) | 236-449 | 1.67-2.26 | 2.81-4.38 | 5.82-7.76 | 0.39-0.42 | the frame's length |
| steady (w10-w12) | 749-750 | 1.08-1.22 | 1.15-2.30 | 3.23-3.50 | 0.35 | 13.3 |

The span from the first stamp to the last is the frame's length in every window: the GPU's timeline has long gaps
between the stamped steps, and a step's time is an upper bound of the GPU's work in it (a stamp is written when
the GPU gets there; inside a step it can wait for the CPU's next commands). Derived: the GPU waits for the CPU in
this town - **P1's "the GPU is the first wall" is withdrawn**: the compositor's 9.75 ms before submit hold those
waits too.

### G0: the Beyond's frame size against the Dream Air's (measured, run obng-profile-market-beyond/20261112-184108)

The same INI with an eye of 2568x2568 (`tools/hand-scripts/obng-profile-market-beyond.txt`): the image space 0.21
ms against 0.35-0.36 (it goes with the pixels, 1.7 times for 2.07 times the pixels); the eye pass's lists 0.6-3.5
ms against 0.9-4.4 - not with the pixels; the heavy windows drop to 437-579 frames in 10 s at the small size as at
the large one (the AI makes each run's crowd its own). Derived: the town is bound by the main thread at both sizes.

### C1: the actors (measured, run obng-profile-market/20261112-184435, the timers inflate)

`tools/hand-scripts/obng-measure-market-actors.ini`. The heaviest window (655 frames, 31.4 high updates and 25.9
skeleton updates a frame), ms a frame: the process manager 3.70, the high actors' loop 3.19, the high update
0x00605770 2.88 (92 us a call); inside it the skeleton update ApplyAnimData 1.35 (52 us an actor - 31-34 at the
docks), the character controller 0.48 (19.5 us), the animation step 0.47 (18.9 us), 0x005F6540 0.32, the high
process's slot 4 0.32 (10.5 us), slot 8 0.14 (1 614 calls), 0x00471C00 0.12; once a frame UpdateHighProcesses
0.50; the cells 1.4 (grid update 0.49, the references' animation 0.50, the selected nodes 0.44).

### C2: the eye pass's draws (measured, the culler's lines and G1's lists, heavy windows)

Whole shapes 804-896 drawn a pass (206-217 left out by the culler), skinned 97-217, direct strips 99-101 (49-50
left out), direct shapes 16. By pass id (records a frame): 132 (ShadowLightShader, SLS2003) 338-392, **375 =
0x177 (ShadowLightShader) 126-201**, 139 29-70, 141 (SkinShader) 28-63, 185 35-42, 367 0-59, 287 0-68, 14
(SpeedTreeLeafShader) 13-16. Passes 0x177..0x17A are the ones SetupTransformations gives six clip planes from the
shadow light (knowledge/culling-and-draw-setup.md, step 8): the receivers of the actors' projected shadows, drawn
again in their own pass - 126-201 draws a frame beside the shadow maps themselves (the actor shadows step, finishes
#0-#1, 256x256 targets).

Derived: the town's frame is the main thread's - the actors (3.7 ms), the eye pass (about 1 300 draws with the
culler) and the actor shadows (their step and the receiver pass, together the largest item not looked at yet).

## 2026-11-12: S1 - the actor shadows at rest (`[Route] ActorShadowEvery`, built, off by default; class C)

Built without a measurement first (Nadi: "Ja dann Bau das"); the measurement is built in.

What the step does with its lights, read 2026-11-12 in the instructions (re/export/perf-levers/0x004073D0,
re/export/actor-shadow-rest/; knowledge/actor-shadows.md "A light's frame"): the reset 0x007C5BE0 gives every
light's map (+0x114) back to the pool [0x00B42F50] and hides the light; the registration shows again the lights of
the casters it accepts; the walk places, fades and collects the geometry of each shown light; 0x007C6770 draws the
map of each shown light, 0x007D46C0 taking a map from the pool and storing the light's projection at +0x10. So
the map, the projection and the geometry list of a light last from its draw to the next step's reset - a light can
keep them through more steps if the reset leaves its map with it and nothing places or draws it.

The route (`plugin/src/ActorShadowRest.{h,cpp}`, decisions in `src/engine/render/ActorShadowRestLogic.h`, every flow
in `tests/ActorShadowRestLogicTest.cpp`): with `ActorShadowEvery=n` a light rests - keeps its map through the reset,
is counted by the walk without being placed, its map render left out - when it was drawn or at rest in the step
before, its caster is the same and its bound centre within `ActorShadowStill` units (4 by default) of where it
stood at the light's last draw, it holds its map, was in view and faded in (+0xDC 1, +0xE0 past the fade time,
+0xD8 at least 0.05), it is a casters' light (+0xF5 0) and it is not its turn (one step of n, the turns given in
order so the lights spread over the steps). A step after a gap (over 100 ms) or with another map count than the
step before keeps nothing: the pool is resized right after the reset (0x007C2710 pops a shrinking pool's free list
without a check). A light kept but not at rest (its caster not registered, the count reached) gives its map back
before the maps' render; one the walk shows again to fade out (target 0) is drawn into the map it holds.

Tolerance (class C), held by construction: a resting shadow is at most n - 1 steps old and its caster within
`still` units of the drawn place; the camera's fade and view of a resting light are as old. Five patches, all
checked against the game's bytes before any is written, the step's call written last: the scene render's call of
the step 0x0040C91B (numbers and times the step), the reset's release 0x007C5C61, the walk's draw block 0x004078DA,
the maps' render's call 0x00407A4B and its call of a light's map 0x007C6943. Not the step's entry (OBVR's shadow
share and `[Probe] GpuPasses` take it).

Unit tests: 61 checks over the flows of the logic.

### Measured (run obng-profile-market/20261112-195635, Linux, the Dream Air's frame size)

`tools/hand-scripts/obng-measure-market-shadows.ini` (the routes as played, ActorShadowEvery=4, ActorShadowStill=4,
alternating in blocks of four steps), `tools/hand-scripts/obng-profile-market.txt`, OBNG.dll 0c6b27ff178c07b5. The
harness passed, no crash. Ten windows in the town (w03-w12, 2 663 steps on and 2 660 off), ms a step and lights a
step:

| | the step's own time (TSC) | lights drawn | at rest |
|---|---:|---:|---:|
| off | 0.696 | 2.51 | - |
| on | 0.415 | 1.34 | 1.18 |

By window the step saves 0.19-0.44 ms (0.28 over the ten). Derived from the two sides: about 0.24 ms of the main
thread a drawn light (its placement, fade, the walk over the scene for its geometry and its map) and about 0.09 ms
for the step's fixed part. G1's 1.1-2.3 ms for the step (GPU timestamps) were mostly the GPU waiting for these
commands, as G1 already suspected. The shadow scene's list held about 25 lights a step, nearly all of them hidden
lights of casters not accepted ("new" in the reasons); a kept light was never left without rest (released 0), a
light fading out was drawn into its own map 0-3 times a window. Steps after a gap over 100 ms kept nothing (23-72
light questions a window).

Derived: 0.28 ms a frame in a town at every 4th step - small against the 3-7 ms the town's frame is over 11.1 ms.
Open: a long run, the headset look (a standing figure's shadow up to three frames old; a walking one within 4
units), a device Reset while lights rest. What resting cannot touch: the receivers' pass (0x177, 126-201 draws a
frame in the Market) draws every frame.


## 2026-11-12: E1 - the eye pass's 9 ms in the Market District, by kind of work (measured, from the sampler)

Run obng-profile-market/20261112-195635 (S1's run: the routes as played, the Dream Air's frame size, Linux), phase
"still" to "done" (40 s, about 50 frames a second). OBVR's render sampler: 16 299 of its samples (882 a second) fell
inside the scene pass - about 9.2 ms a frame, matching the culler's driver lines (the eye pass 8.7 ms a call, the
1024x1024 reflection pass 0.38). Exclusive samples (the eip is exact; the eight stack words can be stale,
knowledge/render-thread-outside-the-pass.md), ms a frame derived as share x 9.2:

| Kind | Share | ms a frame |
|---|---:|---:|
| the engine's own code | 48.8 % | 4.5 |
| - of it the allocator (MemoryHeap 0x00402480 and its wrappers) | 5.4 % | 0.49 |
| - plane tests (the cull walk 0x0070DFD3, the shadow lights' range 0x007D2EA0, 0x0047DA70) | 5.2 % | 0.48 |
| - memcpy | 2.4 % | 0.22 |
| - the constant maps (0x009A56D0, 0x009A8E30) | 1.7 % | 0.16 |
| - the skinning palette (0x0053D7A0, 0x007655F0, 0x00718A80) | 1.7 % | 0.16 |
| - the rest, spread over hundreds of functions (none above 1.3 %) | 33.5 % | 3.1 |
| OBNG.dll | 17.3 % | 1.6 |
| D3D9.DLL (DXVK), winevulkan, d3dx9_27 | 18.3 % | 1.7 |
| kernel32, ntdll (critical sections, interlocked) | 4.3 % | 0.40 |
| Oblivion Frame Fixes (the stream pack's copier) | 4.1 % | 0.38 |
| OBVR.dll | 3.6 % | 0.33 |
| FoliageAA | 1.2 % | 0.11 |

OBNG.dll's 17.3 % by function (build-plugin/OBNG.map, the run's DLL 0c6b27ff178c07b5): the stereo route (the eye
switch 2.7 %, RouteDrawPrimitive, RouteDrawSkinned, the routed device, constant re-apply) 5.9 % = 0.54 ms; the
culler (CullDrawRenderPass, DecideDraw, its table, BoundRect, CullVisit) 4.3 % = 0.40 ms; memcmp 3.0 % = 0.27 ms,
all of it under the volatile pack's PackerReplacement (the heads' positions compared with their last pack); draw
instancing (ReadFacts, the node book, the list hook, DecideRecord) 2.4 % = 0.22 ms - which saves nothing in the
Market District (P2's measurement).

The allocator's callers in the pass: 0x007E2370 (a small record that allocates an array of its argument count of
dwords, read in the pseudocode) is on the stack of 3.6 % of the pass's samples, called from 0x0085AAC0, 0x00859880
and 0x00857750 under 0x0085AE20 and 0x007D85D0 - records built anew every frame (unverified what they are; names
owed).

Walk against draws (from the stack words, approximate): the cull walk's functions in 5.6 % of the samples, the
finish's (0x007AE070, 0x007AD270, 0x007ACF40, 0x007AC9A0, 0x007A9820, 0x0077A310) in 48.5 %, and most of the rest
under the per-draw shader setup (0x009A56D0, 0x0077A1B0, 0x0075FBA0, 0x007830C0, 0x007721E0). Derived: the walk is
about 0.5-1 ms; 7-8 ms are the draws - 1 801 asked a pass, 294 left out by the culler, 922 of them repeats of a
geometry already drawn in an earlier pass of the list; each draw goes to Direct3D twice (the two eyes, about 1 560
eye switches a frame). About 5 us of the main thread a draw.

## 2026-11-12: L1/L2 - the render passes kept through a relight (`[Route] PassListKeep`, built, off; class A) - nothing to gain

Built after E1's sampler reading (the pass lists rebuilt for much of the town every frame): `plugin/src/PassListKeep.{h,cpp}`,
decisions in `src/engine/render/PassListKeepLogic.h` (tests/PassListKeepLogicTest.cpp, every flow). It patches the two calls
of RelightGeometry 0x007C6100 in RelightSubtree 0x007C7050 (0x007C70F0, 0x007C716E - the entry is OBVR's relight clock) and the
pass getter's vtable slot +0x5C of BSShaderPPLightingProperty, SpeedTreeBranchShaderProperty and
SpeedTreeShaderPPLightingProperty (all 0x007D85D0); a relight that ends with the property's lights exactly as before gives the
cache key back (2), or marks it for a rebuild that is compared with the cached passes (1).

Measured with the check (run obng-profile-market/20261112-205225, `tools/hand-scripts/obng-measure-market-passkeep-verify.ini`,
the routes as played; harness passed): in the town's steady windows 1 300-1 480 relights in 10 s, nearly all "key not cleared" -
the relight left the passes valid by itself; the getter about 1 000 calls a frame but **one to seven builds a frame, 3-6 us
each**; one compared rebuild, the same. The sampler's reading (8.3 % under the getter, 4.3 % under the builder) came from stale
stack words. L1 and L2 are put back; the route stays in the code, off, as the counter it turned out to be.

## 2026-11-12: L3's census - which passes the Market District's eye pass draws (measured, run obng-profile-market/20261112-205546)

`[Probe] GpuPasses` with its new second line, the pass lists by records (`MostRecordsLists`), the routes as played
(`tools/hand-scripts/obng-measure-market-gpu.ini`, ActorShadowEvery off), the last five windows (steady). The eye pass is
finish #3 (target 8072x3376): 860 records a frame in 23 lists. Records a frame by pass id there:

| Pass | Records | What makes it (knowledge/culling-and-draw-setup.md) |
|---|---:|---|
| 0x84 (132) | 268.7 | the base pass without point lights (0x00856D60) |
| **0x177 (375), 0x179 (377)** | **167.7 + 6.4** | **the actor shadows' receivers: one more pass per shadow light on the geometry** |
| 0x16F (367) | 44.0 | (builder not read) |
| 0x8B, 0xB9, 0x86 (139, 185, 134) | 30.8, 28.2, 11.9 | base pass variants (0x00856D60, 0x008580E0) |
| 0x8D, 0x87 (141, 135), SkinShader | 25.5, 4.7 | skinned base passes |
| 0x11F, 0x11C (287, 284), SkinShader | 22.0, 8.1 | one pass per light (0x00859880) |
| 0x88 (136) ParallaxShader, 0x0E leaves, 0x90 branches | 14.1, 11.9, 11.9 | |
| 0x49, 0x176, 0x190 (73, 374, 400) | 11.3, 11.2, 9.0 | |

No pass of two or three further lights (0xE8..0xFC) at noon in the town: merging lights into fewer passes has nothing to
merge here (nights and interiors not counted). The actor shadows' receiver pass is the largest further pass: 174 of the
860 records, 20 %, from two to three shadows (iActorShadowCountExt 3 on Linux). Derived: at the eye pass's 7.5 ms of draws
for 860 records, about 1.5 ms a frame, beside the shadow step's own 0.7 ms - the actor shadows cost about 2.2 ms a frame
in the town.

## 2026-11-12: B - the actor shadows' receiver filter (`[Route] ActorShadowReceiverMin` / `ActorShadowReceiverMaxGap`, built, off; class C)

`plugin/src/ShadowReceiverFilter.{h,cpp}`, decisions in `src/engine/render/ShadowReceiverFilterLogic.h`
(tests/ShadowReceiverFilterLogicTest.cpp): the entry of AddGeometry 0x007D5790; for an actor shadow light (+0xF4 set, a
caster at +0x130) a geometry is not taken as a receiver when its world bound radius is under r, or when its bound sphere
lies more than g units from the caster's bound centre. The summary counts the shadow lights' receivers by radius and by
that distance ("gap") either way.

Measured in the Market District (runs obng-profile-market/20261112-210651 with r = 16 and 20261112-211231 with g = 256,
both alternating by summary window, `tools/hand-scripts/obng-measure-market-receivers.ini`; harness passed both times):

- **Every receiver has a radius of 128 units or more, none is skinned**: 180-250 receiver calls a frame for the two to
  three actor shadows, all of them large meshes. The radius rule leaves nothing out (r = 16: 0 a frame).
- By gap (a frame, steady windows): the caster inside the receiver's bound sphere 70-150, up to 64 units 3-7, 64-128
  6-12, 128-256 11-24, 256-512 16-45, 512-1024 9-22, beyond 1 024 8-20.
- g = 256 leaves out 42-62 receivers a frame (25-30 %); the receiver passes in the GPU census (pass ids 0x177..0x17A
  over every finish) 99 a frame in the windows with it against 126 without (five against four windows, the crowd
  differing between them). Derived: about 27 draws a frame fewer, about 0.2 ms at the eye pass's 8-9 us a draw. The
  driver's time a call is not comparable between these windows (the scene grew heavier in the second half).

Derived: the receiver pass's cost is the large meshes around the actor - the ground and building pieces whose bound
sphere holds the actor (60 % of the receivers): each actor shadow draws them once more in full. Leaving out the far ones
gives about 0.2 ms with a visual risk (a long evening shadow on a wall more than 256 units away); the near ones can only
go with the shadow itself (fewer actor shadows) or folded into the base pass by own shader programs. Built, off.

## 2026-11-12: OBNG's own code in the Market District's eye pass, looked at item by item (measured, read)

Run obng-profile-market/20261112-211231 (DLL c262a48337145196, build-plugin/OBNG.map): OBNG.dll holds 16.7 % of the eye
pass's samples, about 1.5 ms a frame. By function and what can be had:

| Item | Share | What it is | What can be had |
|---|---:|---|---|
| memcmp under the volatile pack's PackerReplacement | 3.3 % | the heads' positions and normals compared with their last pack: 37 compares a frame, about 80 KB each (18 417 skips and 749 changed packs in 10 s, 5.4 GB not copied) | none cheaply: about one pack a frame a record (no repeat to share), the compare is memory bound; only skipping the morph itself upstream would remove it |
| the eye switch (EyeSwitch::Switch) | 2.5 % | two calls a draw (to the second eye and back), about 70 ns a call | small: the view rows could be shifted once a pass instead of a draw |
| the culler (CullDrawRenderPass, DecideDraw, its table, BoundRect, CullVisit, BeginEyePass) | about 4.5 % | it leaves out 290 draws a pass and pays for itself many times; per new draw it asks the device's viewport and copies the view, projection and origin | about 0.05-0.1 ms: those copies once a pass |
| draw instancing (ReadFacts, DecideRecord, the list hook) | about 1.6 % | every record's facts read, nothing groups in the town | about 0.1 ms: a list that grouped nothing for a while asked again only now and then |
| the stereo route (RouteDrawPrimitive, RouteDrawSkinned, the routed device, Apply, IssueDraws) | about 3 % | the double draw itself | little without drawing both eyes in one call (own vertex shaders) |

Derived: of the 1.5 ms about 0.2 ms can be had with small work; E1's "0.5-0.8 ms" was too high. Put back as small gains
(Nadi's order: the large items first).


## 2026-11-13: the Windows session of 2026-11-12 22:32-22:48 read (Dream Air, 90 Hz, the full mod list; measured from its logs)

Sources: `OBNG-logs/OBNG-2026-11-12_22-48-35.log` (84 ten-second windows), `OBVR-logs/OBVR-2026-11-12_22-48-39.log`,
`OBVR-performance-1-43/` and `-44/` in the Windows game folder. No run of mine.

- **The captures do not cover the slow places.** 43 is the session before (menus, 174 s); 44 starts 120 s after the
  start and ends at its record capacity after 122 s - the tutorial dungeon: 94 % of its frames in time, the GPU 2.7 ms
  before submit (p95 3.7), 22 of 10 619 frames shown more than once. Nothing to gain there.
- **The eye pass on Windows is half the Linux one.** The driver (cull walk and finish) per eye pass: 4.9-5.6 ms at
  1 200-1 360 draws a pass with 896-900 passes in 10 s (windows 18-19: 90 frames a second held), 3.0-5.7 ms in the open
  world of the session's end. Linux, the Market District: 8.7 ms at about 1 500.
- **Where the frames are lost** (windows of play under 880 passes): about 5 600 frames in all, 3 400 of them in the last
  17 windows (the ride to Anvil and Anvil). OBVR's log counts 59 episodes of SteamVR's half rate with 3 366 frames
  shown twice (the longest 507 frames) - derived, not aligned by time: about 60 % of the lost frames are the half rate
  that follows a dropped frame, not frames that were themselves late.
- **Two different states at the end.** Windows 70-78 (the open world, 3 000-3 900 objects visited a pass): the process
  manager 1.2-2.4 ms mean, but single calls of 15-28 ms, 2-61 calls over 3 ms a window - hitches. Windows 79-85
  (Anvil, 17-50 character controllers a frame): the process manager over 3 ms in 375 of 455, 299 of 299, 335 of 669
  calls, mean 2.4-5.4 ms, beside a driver of 2.8-5.7 ms - a steady load. What fills the rest of those frames is not in
  the logs (no [Timed] lines in play, no capture there).

Derived: on the target system the draw path is not the first item - the hitches of the actors' loop and the half rate
they set off are, then the actors' steady load in a crowd. Owed: a capture or [Timed] lines from the slow places on
Windows (OBVR's capture ends after two minutes of a session; a later start or a larger record count would cover them).

## 2026-11-13: A - the ride towards Anvil on Linux, the long frames by call chain (measured, three runs)

`tools/hand-scripts/obng-profile-ride-anvil.txt` with `obng-measure-ride.ini` (the routes as played, the process
manager probe, no [Timed] lines), the Windows mod list, the Dream Air's frame size, the Beyond at 75 Hz: the player
flies level without collision (tcl, z 11 100) from the cell -33 -4 on the heading 258 degrees at 350-550 units a second,
32 000-40 000 units in all. `tools/re/long-frame-chains.py` (new) resolves the render sampler's samples of the frames
over 20 ms to call chains. Runs obng-profile-ride-anvil/20261113-142230, -142737 (crashed, no capture), -143121.

| | run 142230 (the first of the day) | run 143121 |
|---|---:|---:|
| frames over 20 ms in the capture's 130 s | 37 (six over 60 ms, the longest 184) | 42 |
| their time | 1 722 ms | 1 340 ms |
| samples: the main thread waiting in the task manager's lock 0x004322B0 | 23 % | 4 % |
| - through the texture load 0x00442890 < 0x0052D2C0 | 126 | 46 |
| - through the model loader's lookups 0x00439FF0 / 0x00439EB0 (under 0x00475D80, 0x004E3490, 0x0041A610) | 201 | 0 |
| samples under Havok's 0x008E4590 (the broad phase, knowledge/cell-change-hitches.md) | 9 % | 11 % |
| samples under the draw (0x0070AB40, 0x007AD270, 0x0077A1B0, 0x007693E0) | 12 % | 13 % |
| samples under the grid's move 0x00444FB0 (the heap's free 0x004021A3 first) | 5 % | 6 % |
| samples with the process manager on the eight stack words | 1 % | 3 % |

- **The lock** (read, re/export/rea-all/functions/0x4322b0.c): 0x004322B0 raises the manager's pause count and waits
  for every IO worker's event - the main thread stands until the worker's running task (a NIF parse, a texture) is
  done. It is taken whenever the main thread's lookup misses the model cache or loads a texture itself
  (knowledge/background-loading.md). The share falls from 23 % to 4 % between the day's first run and the third
  (derived: the page cache - the worker's tasks are shorter when the files are in memory; unverified).
- **The process manager's own long calls** are in the probe's lines (the longest 16.4, 64.6, 56.7, 18.1, 17.3 ms; 3-14
  calls over 3 ms a window on the ride, up to 67 in run 142737) but not in the chains: eight stack words do not reach
  0x00678510 from a leaf. What they do is not attributed.
- **Not one cause.** No chain holds more than 9 % of the long frames' samples apart from the lock in the cold run.
- **A crash, one run of three** (142737, at -167 400 -19 500, after 95 s of flight): an access violation reading
  0x00000005 at 0x0055E020 (NiTPointerMap's lookup 0x0055E000 walking a bucket with the node 0x00000001) called from
  0x004637C0 ("TESSaveLoadGame::LoadForm"), the form 0x000629CF in ebx and ecx, on thread 584 - not the render thread
  404. Cause not known; whether it needs OBNG's routes is not tested.

Derived: the Windows session's hitches of 15-28 ms inside the process manager are reproduced on Linux by the probe
but not explained by the sampler. Owed: a probe that names, for a process manager call over 3 ms, the actor and the
step that took the time.

### The same ride with Oblivion Walkers' replacement off (measured 2026-11-13, runs -144403 and -144605)

Nadi's question: do the hitches come from Oblivion Walkers or its log? The three runs above had `[Replace] Enabled=1`,
MaxCount 10 (read in the runs' Walkers logs; the 0 first read in the Linux INI was the Walkers session's own test
value). Two more runs with `[Replace] Enabled=0` (`OBNG_GAME_INI=<OblivionWalkers.ini> tools/with-game-ini.sh
Replace:Enabled=0 -- ...`, the file back byte for byte, md5 checked):

| run | replacement | frames over 20 ms | process manager: calls over 3 ms / longest | end |
|---|---|---:|---:|---|
| 142230 | on | 37 (1 722 ms) | 26 / 64.6 ms | passed |
| 142737 | on | - | 155 / 17.3 ms | crash, 0x0055E020 on thread 584 |
| 143121 | on | 42 (1 340 ms) | 57 / 56.7 ms | passed |
| 144403 | off | - | 125 / 155.4 ms | crash, 0x004025D2 on thread 588 |
| 144605 | off | 58 (2 688 ms) | 86 / 18.0 ms | passed |

- **The replacement does not make the hitches** (derived from five runs with a wide spread): they are no fewer with
  it off. OblivionWalkers.dll is on the eip or the twelve stack words of at most 0.7 % of the long frames' samples
  (`tools/re/long-frame-modules.py`, new).
- **The log**: Walkers' build of the Windows session of 2026-11-12 opened, wrote and closed its log file for every
  line (the Walkers session, its commit 3d73866 of 2026-11-13 ends that; its own measurement: spikes of up to 6.7 ms).
  That session's Walkers log has 6 392 lines in 16 minutes, 900 of them in the last stretch at Anvil. Whether that was
  felt on Windows is not measured; it is gone from the build deployed there on 2026-11-13.
- **Two crashes in five runs, both off the render thread and of different kinds**: the second an access violation
  writing 0x5FA80825 at 0x004025D2 (inside the heap's small-block pool 0x00402480) on thread 588, 40 s into the flight.
  A corrupted map node in the first and a corrupted free list in the second (derived: memory written by someone else,
  or a race of the background loader). Not known: whether the original game does this on such a flight, or one of
  OBNG's routes, or another plugin. Owed first: the same flight with OBNG's routes off.

### The same ride with OBNG's routes off (measured 2026-11-13, runs -145036, -145408, -145740)

`tools/hand-scripts/obng-measure-ride-plain.ini`: every route off but the stereo draw (OBVR's single pass needs it),
Walkers' replacement on as in the first three runs.

| | routes as played (five runs) | routes off (three runs) |
|---|---:|---:|
| crashes | 2 | 0 |
| seconds of flight in all | 435 | 240 |
| frames over 20 ms a run | 37, 42, 58 | 39, 43, 50 |
| the process manager's mean call | 0.81-1.19 ms | 1.66-2.11 ms |
| its calls over 3 ms a run | 26-155 | 177-1 954 |
| its longest call | 17-155 ms | 16-22 ms |

- **The hitches are neither made nor removed by OBNG's routes**: the frames over 20 ms are as many with them off.
- **The routes halve the actors' loop** on this ride (0.8-1.2 ms against 1.7-2.1 ms a call).
- **The crashes are not settled.** At one crash in 217 s of flight, 240 s without one happen in a third of the cases
  by chance. Both crashes show memory written by someone else (a map node of 0x00000001, a broken free list in the
  heap's small-block pool) on a background thread; a route that keeps an engine pointer past the object's unloading
  and writes through it would look like this (unverified; no route is shown to do it).
- **Three of the eight runs stopped flying after about 60 s at x = -166 900** (the process manager's calls end there:
  6 790-6 806 against 10 700-10 860): the game is paused there in some runs (derived: a message box; the script
  closes menus only at the start). Those runs have 60 s of flight, not 120.

Owed: a flight that turns back before x = -166 000 and lasts four minutes, three runs with the routes off and then
the routes switched on by halves; beside it a read of every route for engine pointers kept across a cell's unloading.

### The crashes do not need OBNG's routes (measured 2026-11-13, 24 runs of the flight to Anvil)

`tools/hand-scripts/obng-stress-ride.txt` with `tools/stress-ride.sh` (150 s west in god mode - without it the
tutorial's "Your Fatigue is low" box pauses the game after a minute, which is what stopped three of the first eight
runs at x = -166 900 - then 60 s back), the Windows mod list, the Dream Air's frame size. A run counts as ended when
the game is gone before the script's end, with a crash record or without.

| routes | runs | ended early | where |
|---|---:|---:|---|
| as played, the DLL of 13:20 (first version of the flight: forty-second legs between x = -135 000 and -149 800) | 3 | 0 | - |
| as played, the DLL of 13:20 | 1 | 1 | kernel32's InterlockedDecrement on 0xFFFFFFFE+4, from ~BSShaderPPLightingProperty 0x007D7490 (its third texture array's first entry) |
| as played, the DLL with the far actors' animation data fix (304c4a2) | 3 | 1 | 0x004025D2 (the heap's small-block pool) |
| as played but the actor shadows' rest off | 6 | 4 | 0x0043E2B8, 0x00560944, 0x00517449, one without a record |
| every route off but the stereo draw (obng-measure-ride-plain.ini) | 6 | 4 | 0x006FF9F0, three times 0x004025D2 |

- **With OBNG's routes off the game ends as often** (4 of 6) and in the same place (the heap's pool at 0x004025D2,
  a free-list link two below an aligned address in several of the records - a count taken down twice in a freed
  block, derived). The three clean runs without the routes on the first ride were chance on a shorter flight. The
  stereo draw, the probes and OBNG.dll itself were in every run; so were OBVR, Oblivion Walkers and the Windows mod
  list.
- The far actors' fix (304c4a2) stays: the stale case it closes was counted 0 times in three runs.
- Not known: whether the original game alone ends on such a flight (fast travel across cells with the background
  loader), or a plugin or mod does it. The next cut is not OBNG's alone: the flight without OBNG.dll (OBVR's dual
  pass or flat), without Oblivion Walkers, with the Linux mod list.

### The flight's crashes come with the Windows mod list (measured 2026-11-13, twelve more runs)

| variant (the routes as played, the DLL of 304c4a2) | runs | ended early |
|---|---:|---:|
| without OblivionWalkers.dll (`tools/without-plugin-dll.sh`), the Windows mod list | 6 | 3 (0x7BE7FCA1 from kernel32's InterlockedDecrement on address 2, 0x0040163F, one without a record) |
| the Linux game's own mod list (`OBNG_STRESS_MODS=linux tools/stress-ride.sh`), Oblivion Walkers in | 6 | 0 |

- **Oblivion Walkers is not the cause**: the flight ends as often without its DLL. (The Walkers session read its own
  source for kept references and found none that takes a count down; its follow packages' raw pointer to a horde's
  leader stays an open point of its own.)
- **With the Linux mod list the flight runs through six times in six**, with OBNG's routes, OBVR and Oblivion Walkers
  all in; at the Windows list's rate of about one run in two that is chance in under 1 % of the cases. Derived: the
  crashes need what `tools/run-with-windows-mods.py` adds - the 32 plugins of the Windows list (Better Cities,
  Unique Landscapes and the rest), their 11 407 linked files, or the mix itself: the save OBVRHarnessMOO was made
  under the Linux list and is loaded with 32 plugins it does not know, in an order set by file times.
- Not known: which of the 32, and whether the Windows game with its own saves does this at all - the only evidence
  from there is the one crash of 2026-11-12 (0x006450DA). OBVR's DLL was a test build (042f8c82) in these twelve
  runs; it exports no capture at the window's end, so the runs read FAIL for the missing "Performance: export" alone.
- For the measurements: a run with the Windows mod list on the Linux game can end by this fault at any time; a
  missing run is not a finding about the route measured.

### Living Oblivion left out, and the crashes gone either way (measured 2026-11-13 evening, eleven more runs)

Nadi's guess: Living Oblivion (the Windows crash of 2026-11-12 was at one of its creatures). The flight with the
Windows list, `OBNG_WITHOUT_PLUGINS="LivingOblivion.esp"` (tools/run-with-windows-mods.py), then with it again:

| variant | time | runs | with a crash record | ended without one |
|---|---|---:|---:|---:|
| the Windows list, all variants before | 14:27-17:36 | 22 | 11 | 3 |
| the Linux list | 17:41-18:12 | 6 | 0 | 0 |
| the Windows list, from a loaded game (the new-game script's clicks missed) | 18:15 | 1 | 0 | 0 |
| the Windows list without LivingOblivion.esp | 18:43-19:13 | 6 | 0 | 1 |
| the Windows list with it | 19:13-19:34 | 4 | 0 | 0 |

- **Leaving Living Oblivion out is not what ends the crashes**: the four runs with it are as clean, at the same
  builds. Whether it has a part cannot be told from these runs.
- **Since about 17:40 the flight does not crash with the Windows list either** (eleven runs; at the earlier rate of
  one in two that is chance in 0.05 % of the cases). What changed in the game in that time: OBVR.dll at 18:12
  (cac356a8, its ring capture made opt-in) and Oblivion Walkers' DLL and ESP at 18:33 (8dee2d4); the one run between
  the two (18:15) ran through. Not known which of them, if either, it is - or the machine's load: a race of the
  background loader would depend on timing. So "the crashes come with the Windows mod list" holds for the builds
  before 17:40 only; the Linux list's six clean runs fall into the clean time as well and prove less than it seemed.
- **The ends without a record** (four in all) are at x = -220 000 on the way back in runs that flew fast (570 units a
  second), far west of Anvil over the sea: a different fault, not looked at.
- The probe for the process manager's long calls is built (`[Timed] SpikeName`, commit 0b7c0b0), not yet run.

## 2026-11-13: the process manager's long calls named - a voice line's MP3 decode, one actor's character controller, a catch-up loop (measured)

The `[Timed]` spike watch (`SpikeName=actors:ProcessManager`, `SpikeMs=8`, `SpikeActor=actors:HighUpdate-0x00605770`;
plugin/src/TimedCalls.cpp, TimedCallLogic.h; `tools/hand-scripts/obng-measure-ride-spikes.ini`) writes every call of
0x00678510 over 8 ms with what the 28 timed actor functions did inside it, the reference of the longest high update
and the call's end on the performance counter; `tools/re/spike-samples.py` reads OBVR's render sampler inside those
spans, `tools/re/esm-form.py` names the forms. The flight to Anvil with the Windows mod list, four runs
(obng-stress-ride/20261113-203418, -203927, -204509, -204823): 17, 19, 70 and 21 spikes. Three kinds:

1. **One actor's AI step starts a voice line and the engine decodes the MP3 on the main thread: 7-20 ms.** The high
   process's slot 4 0x0063A210 holds the spike in one call (e.g. 18.05 of 19.51 ms; its usual cost is 10 us). The
   samples inside these spikes (195 in 20 spikes of runs -204509 and -204823) lie to three quarters in 0x006B5840,
   0x006B57E0, 0x006B32F0, 0x006B4820, 0x006B1EA0, 0x006AF750 under 0x006B66A0 < 0x006B3AE0 < 0x006A9E00, and
   0x006A9E00 is the voice player (read: its strings "CreateSoundBuffer failed while playing voice %s", "MP3 file
   '%s' is not compatible with current decoder", "MP3 file '%s' not found"). Whose: Oblivion Walkers' camp people
   (`WalkersCampKit0Person00`.. of `WalkersRefugee00`.., refs xx000A04-xx000A19) in most of them, a dynamic reference
   of the base 0003DC42 and the Walkers' dungeon runner in others - any actor that speaks does it. About two thirds
   of the spikes of the three runs without kind 2.
2. **One actor's character controller 0x00896000 takes 18-28 ms a call, call after call**: 60 of run -204509's 70
   spikes, 1 273 ms, all by the reference xx010E1F of Better Cities Full.esp - `BANAnvilCargoShipSailor03`, a sailor
   placed at -190146 -37089 272 on Anvil's cargo ship. The samples inside lie in Havok's 0x008CE690 and 0x008CE770
   under 0x008CED20 < 0x00935C20 < 0x00935CC0 (a query against a shape; not read). One run of four.
3. **A catch-up**: one call of UpdateHighProcesses 0x00673C10 with 1 188-2 471 calls of the high update inside it
   (9-19 ms), the same counts in every run (1 596, 1 188, 2 471, 2 306) - derived: the scenario's console lines (the
   clock set to noon, the cell change); in play the same would come with waiting, sleeping and fast travel
   (unverified).

Derived: the hitches of the Windows session's ride (single calls of 15-28 ms) have this shape. Kind 1 is the engine's
own - a synchronous decode whenever a line starts - and Oblivion Walkers' camps make it frequent; kind 2 is one
actor in one mod's cell. Not measured: how often each comes in play on the ground, and on Windows (the decoder may
cost another time there). The timers inflate every timed call; the spikes' shares are what was read.

| lever | class | gain | cost |
|---|---|---|---|
| The voice line's MP3 decoded off the main thread (or the decoded lines kept) | C | 7-20 ms a line started, a whole frame's hitch each | medium to large: 0x006A9E00 and the decoder 0x006B3AE0 to read first; the risk is the line's start against the lip sync |
| The sailor's controller: why a query takes 20 ms (the shape he stands in) | - | 18-28 ms a frame while he is in high process | small to read (0x00896000's query, the ship's collision); the fix may be the mod's data |

Also in these four runs: two more ended by the heap fault (0x004025D2; -203927, -204509) - with OBVR's and Oblivion
Walkers' builds of the evening, so neither deploy ended the crashes; the nineteen clean runs before were not a fix.

## 2026-11-13: the voice lines' decode off the main thread (`[Route] VoiceDecode`, built, on by default; classes B and C) - not yet run

Measured before (Linux, runs obng-stress-ride/20261113-205845 and -210328, `[Probe] VoiceLines`): 75 calls of the
voice player 0x006A9E00 over 1 ms in two flights, 420 ms together; median 3.9 ms, mean 5.6, the longest 27.8 - all
the game's own voices (oblivion.esm 72, knights.esp 3), greetings and idle conversations for the most part, the time
with the line's length. Read: the function decodes the line's whole MP3 into its DirectSound buffer before it returns
(knowledge/voice-lines.md).

Built (plugin/src/VoiceDecode.cpp, src/engine/sound/VoiceDecodeLogic.h and Mp3Frames.h, third_party/minimp3): the
same buffer and returned duration, the line's first 150 ms decoded at the call, the rest on one worker thread into
the playing buffer; mode 1 with the game's decoder (class B), mode 2 with minimp3 (class C), mode 2 the default
(Nadi: "Wir bauen A und B mit default erstmal B"). The sound's destructor is hooked to take the worker off a dying
buffer. Unit tests: the path, the buffer's size and flags, the duration, the lead, the slots, the summary, minimp3's
frames on a tone in the voice files' format.

**After: not measured.** Nadi asked for no further harness runs and tests on Windows; the DLL there has the route
on. The numbers owed: the call's time a line from the route's summary line ("the call N ms a line (longest N)"),
against the 5.6 ms mean and 27.8 ms longest above; the expected call is the file's read, the buffer's creation and
six frames - under a millisecond (derived, not measured). Open: DirectSound from a second thread, the line's start
against the lips, mode 2's samples against the game's (`VoiceDecodeCheck=1`).

## 2026-11-14: the Windows session of 2026-11-13 21:44-22:23 read (Dream Air, 90 Hz, the full mod list, OBNG c34e1b0; measured from its logs)

Sources in the Windows game folder: `OBNG.log` (231 ten-second windows, 193 of them with play), `OBVR.log`,
`OBVR-performance-1-45/` (the ring's last 120 s, written at the quit), `OblivionWalkers.log`. No run of mine. Nadi's
report: the prison's culling is right now, the torch bearers' shadows too; rarely NPCs in the distance stutter; the far
LOD landscape flickers too much when a new cell is entered. No crash in 38 minutes (no new file under `Crash Logs`).

- **The voice route ran: 310 lines, 0.50 ms a call on the mean, 1.19 ms the longest** (the 236 lines of the windows
  without a line left to the game; before, Linux: 5.6 ms mean, 27.8 the longest). 1 860 frames decoded at the calls,
  37 334 on the worker; no line whole at the call, none cancelled, no buffer refused, no lock failure on the worker.
  DirectSound took the worker's Lock/Unlock on a playing buffer on Windows. Nadi named no sound defect (not stated as
  accepted). Mode 2's tolerance is still not measured.
- **45 lines were left to the game's function, 9.4-12.6 ms each** (28 windows; the longest call of every such window
  lies in that range). Derived, not verified: all of one length - the game's decoder costs about 0.03 ms a frame
  (this session's lines: about 150 frames, the earlier median 3.9 ms), so 10 ms are about 310 frames, and
  `Data\OBSE\Plugins\Elys_USV.mp3` (Elys' Universal Silent Voice, the stand-in for a line without a voice file) is
  8.17 s, mono 44.1 kHz 64 kbit/s = 313 frames. The route's own existence check (through 0x00B27E50) says "no file" for
  such a line and hands it back; where that plugin swaps the path is not read (its DLL is packed). Owed: the path and
  the reason of every line left to the game in the log, then the stand-in taken by the route as well.
- **Frames:** 98 662 in 1 930 s of play (51 a second on the mean); 22 windows held 90, 45 had 60-88, 87 had 30-60, 39
  under 30 frames a second. OBVR's log: 315 episodes of SteamVR's half rate, 37 642 frames shown twice (the longest
  3 066), against 59 episodes and 3 366 frames in the 16 minutes of 2026-11-12.
- **The timed parts of the main thread do not fill those frames.** By stretch (play windows only):

  | windows | what (derived from the draws and the node names) | frames/s | process manager ms a frame | of it controllers | eye pass ms | draws a pass | skinned draws a frame |
  |---|---|---|---|---|---|---|---|
  | 42-61 | the open world after the load | 42 | 1.79 | 0.61 | 5.90 | 2 003 | 175 |
  | 81-87 | a fight among many actors (51 controllers a frame) | 51 | 4.07 | 1.35 | 2.50 | 819 | 108 |
  | 88-113 | the open world | 57 | 1.67 | 0.30 | 2.98 | 1 067 | 104 |
  | 114-131 | a crowd (Anvil, 20 controllers a frame) | 41 | 2.82 | 0.49 | 7.71 | 2 017 | 672 |
  | 132-153 | Anvil | 44 | 2.18 | 0.54 | 5.33 | 1 712 | 192 |
  | 154-161 | Anvil's harbour | 24 | 11.68 | 7.09 | 7.64 | 2 361 | 247 |

  In the open world the process manager and the eye pass together are 4.7-7.7 ms of frames that take 17-24 ms: what
  holds them is not in these logs - the GPU at 8 072 x 3 376, the rest of the main thread, or the half rate. The
  ring's capture covers only the last two minutes (an interior and menus: 90.9 % of 10 557 frames in time; the 408
  frames of 13-60 ms spend 13.9 ms in the present). **Owed again: a capture from a slow place** ("Save the last minute"
  there, or the ring written by itself after a run of late frames - OBVR's).
- **Anvil's harbour: one character controller, about 20 ms in every frame.** Windows 154-161: the controller update
  0x00896000's longest call 20.8-27.1 ms in every window, its integrate 0x008902B0 6.25 ms a frame on the mean over
  the stretch (window 158: 9 881 calls of 0.425 ms mean, 254 over 0.1 ms in 221 frames, the longest 25.2 ms - one call
  of about 19 ms a frame), the process manager 25.5 ms a call there, 22 frames a second. The same shape as the Linux
  flight's kind 2 (`BANAnvilCargoShipSailor03`, 18-28 ms a call); the actor is not named on Windows (no spike watch in
  that INI) - derived. Also single calls of 19-33 ms in windows 140-142 and 148-150.
- **The crowd (windows 121-129): the eye pass 12-22 ms a pass** at 2 300-3 800 draws, about 2 000 of them skinned
  (window 123: 3 825 draws, 2 728 of them repeats of a geometry in a further pass, 16.3 ms the eye pass, 27 frames a
  second). Skinned records are drawn at once; the instancing takes none of them.
- **The occlusion culler:** 26.7 M skips confirmed hidden by their own pass's test, 170 065 not (0.6 %, the popping's
  upper bound by the bound). Read (OcclusionCullLogic.h): a verdict is kept by the geometry's address alone and a
  hidden one is acted on for two frames; a geometry made at the address of one that was hidden a frame before is left
  out until its own test is read. And a thing that becomes visible is drawn one to two frames late by design - 11-22
  ms at 90 frames a second, 44-66 ms at 30-45. Whether either is what Nadi saw on the far land is not measured: the
  log does not say what was skipped (the node lines end at 2 000). The land LOD hangs under "LandLOD" under "LODRoot"
  0x00B333A8 (read, 0x00406950); the loaded cells under "ObjectLODRoot" 0x00B333AC. Since the session of 2026-11-12
  (the culler on, no such report) the culler changed in one point: the tests go out before the first blended record
  (1b77009).
- **Far actors:** an actor beyond 6 000 units gets its whole update on every 16th call - 5.6 times a second at 90
  frames, 1.5-2.8 times at 24-45. The moving ones travel 60-134 units a second (the log's travel lines): steps of
  20-90 units at those rates. Derived: that is the stutter in the distance; the view rule's camera is the headset's.
- Memory: the address space 2 629 of 4 095 MB at its peak, the game heap 646 of 1 024 MB.

## 2026-11-14: after the Windows session - the culler's guards, the contact pass, far actors in view, lines without a voice file (measured on Linux flights)

Nadi: "go. 1-5" on the five items of the session's reading. The flights are `tools/stress-ride.sh` with
`tools/hand-scripts/obng-measure-ride-checks.ini` (the ride's routes plus the checks) and the Windows mod list; runs
obng-stress-ride/20261114-064600, -080839, -081539, -082454, -083028, -083530, -084405. Five of the seven ended in
the known heap fault (0x004B29CE at x = -152 026, 0x00401642 at -168 256, 0x004025D2 at -186 025 and -202 914,
kernel32 at -166 204; 0x00560944 at -220 020) - as with every route off on 2026-11-13; -083530 ran through.

### 1. The far land's flicker at a cell change: the culler is not shown to be its cause; it is ruled out for the far LOD now

- **A verdict belongs to its object** (`OcclusionCullGuardLogic.h` Identity: name, parent, model data, the place of the
  bound's centre). Measured (run -080839): 41-94 verdicts a ten-second window were made for another object than the
  address holds now, 3 of them in the whole flight hidden within the age - a new object left out for a frame or two by
  another's verdict happens, but three times in a flight. In the 32 passes after each of eleven cell changes: 3-14
  verdicts dropped, none hidden. **Not the flicker's cause.**
- **The far LOD** (everything under "LODRoot" 0x00B333A8: the land's pieces, the distant objects, the trees): 130-183
  pieces asked a pass, and in about 40 000 passes of four flights **not one had a hidden verdict within the age**
  (`OcclusionCullLod=2`, the count). The flights pass at standing height through the terrain, so near hills do stand
  in front; on foot it is not measured. `OcclusionCullLod=0` (the default now) never leaves a far piece out and does
  not test it: whatever the culler did there on Windows, it does not any more, and up to 180 tests a pass are saved.
- After a cell change the culler leaves less out for a while (128 of 17 273 draws, 0 of 14 589 in the 32 passes after
  some changes against 8 631 of 27 171 after others) - derived: new objects fade in blended, the pass's first blended
  record comes early, and the tests go out before most of the opaque depth is drawn (1b77009). More is drawn, nothing
  is missing; the frames after a change are dearer by it. Not measured in time.
- What is left for Nadi's observation (derived, not shown): the frames at a cell change were long and SteamVR's half
  rate followed (315 episodes in that session against 59) - a far silhouette judders under reprojection. If the
  flicker stays with `OcclusionCullLod=0`, it is not the culler's leaving out.

### 2. Far actors: the glide does not earn its place; the ones in view get a rate of their own

- **`[Route] ActorFarGlide`** (class C, off): the actor's node shifted between its updates by the animation's summed
  step times a gain measured at its last update, or by its steady speed. Measured (runs -082454, -083028): of the
  updates with an offset shown before them the leap is left under half in a quarter to a half; on the mean 62-110 %
  of the leap is left (single steady walkers: 31 % left). The way an update makes is not the step it took times a
  constant - the controller, the slope and the path turn it - and many creatures move with no step noted. Read on the
  way: a loaded actor's world transforms are composed from the local ones every frame, update or not (a shift written
  into them was gone by the next call in 93 % of 60 000 cases); the node's local translate is not rewritten between
  updates (0 of 100 000).
- **`[Route] ActorFarSeenEvery=4`**: a far actor inside the view cone (75 degrees, the rule's) gets every 4th call
  instead of every 16th - 22 steps a second at 90 frames, 7-11 at 30-45. Measured (run -083530 against -083028,
  windows without combat): 31 % of the far actors' calls lie inside the cone; the far updates that run rise from 6.7 %
  to 12.4 % of the calls, 1.1 to 2.9 a frame. In time not measured apart (the two flights differ in length and
  place); derived at about 80 us an update: 0.15 ms a frame. Nadi's word of 2026-11-11 was 16 for all; this departs
  from it for the ones he can see.

### 3. Anvil's harbour: the contact pass 0x008CE770 rebuilt (`[Route] ContactDedup`, class A)

knowledge/character-controller-contacts.md has the reading. The check (`ContactDedup=2`: the original on the game's
array, the rebuild on a copy, compared bit for bit): **0 mismatches in 120 000 passes** of four flights (-080839,
-081539, -082454, -083028; the first memo), among them 16 684 passes with up to 235 hits
at Anvil. With the second memo (trusted by the cast and the last hit, 3a84ab4): **0 mismatches in 451 000 passes**
more (-084405, -085851, -090320), among them 129 435 passes of one window with up to 347 hits - more than the memo
held then (256; 1 024 now), so those passes ran the original's loops.

| the integrate 0x008902B0 with 220-235 hits in the collector | longest call | plane tests in the window |
|---|---|---|
| the original (run -081539, the check's window; the rebuild beside it) | 28.0 ms | 47.7 M predicate calls |
| the rebuild, the memo compared and copied whole each pass (run -083530) | 7.1 ms | 24 123 |
| the rebuild, the memo trusted by cast and last hit (run -091325, 172-185 hits) | 4.3-6.1 ms | 21 943-81 438 of 21.7-51.4 M |

### 4. Lines without a voice file

`[Probe] CodePatches` (the running code against Oblivion.exe on the disk: 649-678 patched places on Linux, by
module) found inside the voice player: Elys' Universal Silent Voice jumps from the not-found place 0x006A9EB7 into a
stub that hands the function's path buffer to its routine and goes on at 0x006A9ECE (the file's opening); and
another plugin's byte at 0x006A9FC5 turns the buffer's capability mask 0xA0 into 0x80A0 (DSBCAPS_GLOBALFOCUS), which
the route's copy of the constant did not have - a routed line would have gone silent when the window lost the focus.
The route now reads both masks from the code and, for a line with neither MP3 nor WAV, asks that stub's routine for
the file. Measured on Linux with the plugin's three files in the folder for the run (-083530): the routine gave
`Data\OBSE\Plugins\Elys_USV.mp3`, 312 frames, taken by the route. On Windows such a line cost 9.4-12.6 ms (45 in 38
minutes); the routed call is not yet measured there. Every call still left to the game is written with its path, the
reason and what the game's function returned.

What is left of such a call is the geometry's own work (the casts against 170-350 triangles), and the actor stuck in
the ship stays a defect of the mod's data. The mean of the integrate in those windows: 0.018-0.022 ms a call.

## 2026-11-14: a candidate from Oblivion Walkers - a quest's first stage loads its icon on the main thread (reported, not measured here)

Oblivion Walkers' session, from its harness runs of 2026-11-14: SetStage on a new quest costs 43 ms on the main
thread; the render sampler's samples lie in d3dx9_27's texture loading and `__read_nolock` under the "quest added"
menu, the file the game's own `icon_miscellaneous.dds`. Derived there: the menu's icon is read and decoded from the
disk when the message opens. Not read or measured in this repository. A lever would be the icon loaded ahead (or
kept): class B/C, small once the menu's loader is read; the gain one frame of 43 ms per quest added.

## 2026-11-14 midday: the flight with Oblivion.esm alone - begun, stopped after five flights (measured)

Nadi's question: was the flight to Anvil ever flown without the mods' plugins? It was not - the "Linux list" is 38
plugins beside Oblivion.esm. The cut is built: `tools/with-plugin-list.py` (Plugins.txt reduced for a run and put
back), `tools/hand-scripts/obng-stress-ride-menu.txt` (the flight from the main menu by the console, no save),
`tools/stress-arms.sh` (the arms in turn, a run each a round, every run without OblivionWalkers.dll; OBNG.dll of
ef83347, OBVR.dll of its main 067c94f). Loose files of the installed mods and the other OBSE plugins stay in every
arm. Stopped on Nadi's word (a Windows test) after:

| arm | runs | result |
|---|---:|---|
| vanilla: Oblivion.esm alone, from the main menu | 2 | one flown through (20261114-122740), one ended by me at the stop after about four minutes of flight without a crash (-130310) |
| windows: the Windows list, from the main menu | 1 | flown through (-125133) |
| save: the Windows list, the save OBVRHarnessMOO | 1 | flown through (obng-stress-ride/20261114-123456) |

- **No heap crash in these flights**, the save arm included - the arm that ended early in ten flights of eleven
  between 06:46 and 09:13 the same day, with the same OBNG.dll. Between the two lies OBVR's restart of SteamVR (its
  compositor had been aborted by a watchdog at 09:09). Not shown that this is the cause: four flights at an earlier
  rate of ten in eleven are chance in under 0.1 % of the cases, but the rate has changed by the hour before
  (2026-11-13). **The cut itself is open**: no arm crashed, so the arms cannot be told apart yet. To go on:
  `tools/stress-arms.sh 5 vanilla windows plain save`.
- **A crash of its own at a start from the main menu** (not the flight's): with the main menu still up when `cow`
  loads the cell, the first game frame ends at obse_1_2_416.dll+4B976 reading 0xC4 through a null pointer - xOBSE's
  `GetMapMarkers` (read: the command table's entry for the function at +4B8C0) takes entry 22 of the menus' array
  0x00B13974, the map menu, and reads its list without a check (read). Called by Maskar's Oblivion Overhaul and
  Ultimate Leveling (read: their script texts), both in the Linux and the Windows list; twice in two runs
  (-123242, -123346), with OBNG's routes on and off. With `CloseAllMenus` ten seconds before the `cow` the same list
  flies (-125133). A game loaded from a save is not affected (the save arm). Not checked: whether the menu's
  closing creates the map menu or only delays the scripts.

## 2026-11-14: the Windows session of 13:29-14:13 read (Dream Air, 90 Hz, the full mod list, OBNG ef83347, OBVR main 67680b2; measured from its logs)

OBNG.log (265 ten-second windows, 238 with frames: 163 298 frames), OBVR.log and the captures OBVR-performance-1-47
and -2 to -14 (five saved by OBVR's ring by itself at half-rate stretches, the others by Nadi and at the quit). The
route: Anvil's inn, out of the main gate, into the town (AnvilMainEntrance 0000569A, AnvilWest02, AnvilArenaMain),
north past Whitmond and Hrota Cave to Lord Drad's estate, then interiors. No crash. An earlier session of the day
ended at 13:29; its OBNG.log is overwritten.

- **The frame rate by window**: median 81.9 frames a second, 125 of 238 windows at 80 or more, 75 under 60 (the
  loads and menus among them). SteamVR at half rate: 187 episodes, 17 886 frames (11 %); the session of 2026-11-13
  had 315 episodes and 37 642 of 98 662 frames (38 %) - another route, so no before and after.
- **The contact pass (`ContactDedup=1`)**: 3 106 943 passes, none left to the original (another thread 0, size 0),
  1 863 297 on a remembered array, the most hits in one collector 158; 512 283 plane tests where the original's loops
  would have made 187 974 538 predicate calls. The integrate 0x008902B0: 1 231 635 calls, mean 0.012 ms, **the
  longest 1.00 ms** in the whole session (2026-11-13 at the harbour: about 19 ms a frame). Whether Nadi stood at the
  sailor's ship is not in the logs (the cells logged are the town's, the harbour's are not among them).
- **The voice route (`VoiceDecode=2`)**: 668 lines, the call 0.44 ms a line, the longest 2.05 ms; **0 left to the
  game** (45 on 2026-11-13), 112 lines without a voice file on the silent voice plugin's stand-in; the self-test
  line "taken on the stand-in, 312 frames at 44100 Hz". No buffer failures, no worker lock failures.
- **Far actors**: 2 629 538 calls beyond 6 000 units, 748 918 of them (28 %) inside the view cone at every fourth
  call (`ActorFarSeenEvery=4`). Its cost is not in this log.
- **The culler's guards**: the far LOD never left out (0). 36 074 verdicts dropped because another object stood at
  the address, **749 of them hidden within the age** - 749 new objects that would have been left out for up to two
  frames without the identity (a source of popping closed, derived). In the 64 windows of 32 passes after a cell
  change: 2 641 451 draws, 392 163 left out, 4 730 of those seen by their own pass's test (1.2 %); 88 hidden
  verdicts for another object dropped.
- **Other plugins' patches** (`[Probe] CodePatches`, 729 places; OBME.dll, Trifle.dll and Submodule.Game.dll among
  the modules on Windows): inside the functions OBNG replaces or detours they lie in two only - the animation
  update 0x00476D10 (Modern Engine Fixes, OBVR; an entry detour, the original runs) and the voice player (the
  stub and the focus bit, both honoured).

### The slow place: the crowd inside Anvil (windows 78-95, captures 2 and 3)

About 170 s at 25 to 45 frames a second right after the load into the town: 86 to 127 skeleton updates a frame
(about a hundred actors loaded), 1 000 to 1 800 skinned draws an eye pass, 2 500 to 4 000 draws a pass, the driver
8 to 13 ms a pass, the process manager 4 to 7 ms a call (mean), the heap growing from 328 to 453 MB.
From capture 3 (1 456 world frames over 26 ms, 34.2 ms each; OBVR's CPU events and render sampler):

| part of a frame | ms |
|---|---:|
| the scene pass (34 % of the samples) | about 11.6 |
| outside it | about 22.6 |
| of that: waiting in ntdll (a third under SteamVR's client, a fifth under the sound update 0x006AE860 leaving a lock) | 6.4 |
| OBNG.dll (the rebuilt skeleton update 1.8 %, the eye switch 1.6 %, both the engine's own work moved) | 3.5 |
| Havok's 0x00921A40 alone (exclusive) | 1.9 |

- **CPU first**: in every class of slow frames of every capture the CPU's work (the frame interval less the wait
  for poses) is over the 11.1 ms of 90 Hz - median 12 to 22 ms in the half-rate frames, 31 to 33 ms in the crowd.
- **The GPU is not shown to bound anything**: SteamVR's `total_render_gpu_ms` is 3.7 to 7.1 ms at the full rate and
  8 to 10 ms in the half-rate frames outside the crowd, under the CPU's work there. In the crowd it reads 25 to
  29 ms under a CPU work of 31 to 33 ms - but the field is "time between work submitted immediately after present
  until the end of compositor submitted work" (openvr.h), an interval that the CPU's own time to issue the draws
  stretches; it does not say the GPU was busy that long. Not decided for the crowd. The cut that would: the same
  place at a lower eye resolution.
- OBVR's own GPU marker is of no use here: `scene_pass` in gpu_samples.csv reads 0.008 ms in every frame (for
  OBVR to look at).
- The ring's own saves were used up after 26 minutes (five a session); the later stretches are in Nadi's saves
  and the quit's.

### The same session, additions (2026-11-14 afternoon)

- **The crowd inside Anvil was a horde of Oblivion Walkers in a fight**, not the town alone (measured: 78 Walkers
  lines and 292 dismemberment lines in OBVR.log between the load into the town and the ring's third save - walkers
  killed by refugees; OblivionWalkers.log's horde groups). The hundred skeleton updates a frame are the horde's.
- **Reported by the Oblivion Performance 2026 session, not checked here** (its reading of the same logs, OBVR
  docs/performance-spec.md "Nadi's Windows session of 2026-11-14", OBVR ce515d9): over the whole session the culler
  left out 13.1 % of the draws (126 of 967 a pass; 27 to 51 % in the Linux runs) at 0.28 ms a pass for deciding,
  the tests' end and the collect - derived at 3.1 us a draw a saving of about 0.39 ms, near break-even. In the
  horde: 2 037 draws a pass, 2.0 % left out, the culler 0.52 ms a pass (deciding up to 0.96 ms at 3 983 draws; no
  skinned draw left out) - there it costs about 0.4 ms more than it saves. Deciding costs 0.2 to 0.25 us a draw
  also for draws that are never candidates. Candidates from that: skinned draws past the decision at no cost, and
  the culler standing down while its own windows show less left out than it costs. Outside the pass in the horde
  it counts Havok 5.4 ms a scene call (0x00921A40 alone 1.5), the game's code 3.2, ntdll 4.7 (2.1 under SteamVR's
  client), the process manager 7.0 ms a call.

## 2026-11-14 afternoon: the horde at Anvil's gate on Linux - the sound's wait, the GPU's part, the culler's cost (measured)

Nadi: "go A B E" - the slow place of the Windows session rebuilt on Linux, the eye resolution halved for the GPU's
part, and the culler made to cost less than it saves. The scenario is Oblivion Walkers'
(`harness/gate-guards-21.txt`: 105 walkers placed at Tamriel -47 -7, Anvil's guards come out) at the Dream Air's
frame size in the single pass with the Windows mod list (`tools/hand-scripts/obng-profile-gate-guards.txt`, `-half`
for 2018 x 1688 an eye; OBNG.dll of 2d40a79 to 6a78ddb and the build after it, OBVR main 67680b2).

| run | what | world frames in the capture | a frame | scene pass | the game outside it |
|---|---|---:|---:|---:|---:|
| -150327 | as played | 439 in 98 s (4.5 a second) | 223 ms (mean) | 9.3 ms | - |
| -151935 | `bSoundEnabled=0` | 1 794 in 100 s (18.0) | 54.3 ms (median) | 14.3 ms | 36.1 ms |
| -half/-152317 | the same, a quarter of the pixels | 1 656 in 100 s (16.6) | 57.9 ms | 14.7 ms | 39.1 ms |

- **Under Proton the horde's frame is the sound's**: 79 % of the main thread's samples wait in Wine's DirectSound
  under the WAV reader 0x006AABD0; without sound the frame rate is four times as high. Linux only - written out in
  knowledge/voice-lines.md ("Sounds by path under Proton").
- **The GPU bounds nothing in the horde**: with a quarter of the pixels neither the frame nor the scene pass gets
  shorter (54.3 -> 57.9 ms, 14.3 -> 14.7 ms; the scene differs a little from run to run). SteamVR's
  `total_render_gpu_ms` read 52.4 and 55.3 ms - the frame's interval both times, not the GPU's work: the field is
  no measure of the GPU's load, here or in the Windows captures. What the GPU needs for a frame at the Dream Air's
  size stays unmeasured; it is under 54 ms, and no lever while the CPU's work is five times the budget.
- **This scene is heavier than Nadi's**: about 114 skeleton updates a pass (86 to 127 in the Windows windows), but
  the process manager 23 to 26 ms a call (4 to 7 ms there) - every walker is in a fight with the guards. The
  shares, not the sums, carry over. Without sound, of 55.7 ms a frame (the render sampler, exclusive): OBNG.dll
  8.0 ms - of it the rebuilt skeleton update 4.7 ms (RoutedDown 2.9, `Matches`, the order's check against the
  tree, 1.05, the skin bounds 0.8) -, D3D9 2.6, ntdll 2.45, OBVR.dll 2.4, the heap's slow path 0x00402480 2.3,
  Havok's 0x0093C690 + 0x00916C00 + 0x00921A40 3.2. Candidates from that: `Matches` at every update (a
  millisecond a frame in a horde for a check that nearly always says yes), and what the process manager does for
  24 ms (0x00603CA0 7.6 ms inclusive, 0x00471C00 9.2, 0x00519D90 5.7 - not broken down).
- **The culler**: docs/subsystems/occlusion-cull.md, "The culler's own cost". In short: the quick decision checked
  (3.0 million decisions the same) and on, a sixth of the decide saved; in the horde the culler's skips save
  0.56 ms a pass and its work costs 1.21 - `OcclusionCullStandDown` rests it there (built, default off until a
  place where it pays was flown with it).

### The same horde: what the order check costs, and what the process manager does (measured 2026-11-14 16:42, run obng-profile-gate-guards/20261114-164228, the sound off)

`obng-measure-gate-guards-timed.ini`: the routes and the culler as deployed on Windows at 16:30, the 28 [Timed]
functions of obng-measure-ride-spikes.ini, `[Probe] SceneOrderCheck=2` (plugin/src/SceneOrderCheck.cpp,
src/engine/scene/SceneOrderCheckLogic.h: the flat skeleton update's check of its order against the tree timed, then
run again at once).

- **The order check (`Matches`) is the tree's memory, not its work**: about 40 000 checks a window, 206 ms a window
  for the first (5.0 to 5.5 us a check, 40 to 44 ns an entry), 21 ms for the same check at once after it - 90 % of
  the first is fetching the nodes, which the run right after it reads as well. Leaving the check out could save the
  warm part, about 0.1 ms a frame here, and would move the rest into the run (derived). Not worth a change that
  makes the route trust a stale order; "make the check cheaper" is closed with this number.
- **The process manager, 21.0 ms a call** (with the timers; 3 488 calls, a call a frame), by the timed functions'
  exclusive time a call: the actors' high update 0x00605770 15.6 ms inclusive over 175 actors, of it
  ApplyAnimData 0x00471F20 5.3 ms (the skeleton updates, OBNG's flat run inside), the character controller
  0x00896000 4.9 ms (132 a call, 37 us each, the contact pass's rebuild on), 0x005FAAE0 (the actor's slot 0x368)
  2.2 ms, 0x00471C00 1.2 ms, 0x005F6540 1.0 ms, slot 4 0x0063A210 0.8 ms, the animation step 0.7 ms; the
  high-actors loop 0x00677EC0 itself 4.1 ms not inside any timed function; the cells' grid update 2.6 ms.
  Outside the process manager in the same frame: 0x0040D4D0 (the render) 12.5 ms, the update step's own 8.9 ms.
- Candidates, the largest first: the character controllers (4.9 ms; the proxies' integrate is one of them, the
  rest not broken down), the skeleton updates (5.3 ms, already the flat run), the loop's own 4.1 ms (the AI's
  packages and combat, untimed), 0x005FAAE0 (2.2 ms, not looked at).

## 2026-11-16: the baseline without Oblivion Walkers (measured, six Linux runs) - and a load bug that had switched seven routes off

Nadi: Walkers' DLL and plugin out for now, it distorts the game's performance; "go 1" for a baseline of normal play.
Linux, the Beyond at 75 Hz (a period of 13.33 ms, the running start 3 ms), the Dream Air's frame size (an eye of
4036x3376), the single pass, the Windows mod list (`tools/run-with-windows-mods.py`: 51 plugins added; OblivionWalkers.esp
among them as the Bashed Patch's master, without its DLL - inert by the Walkers session's read of it), OBNG.dll of
6100eb6, OBVR main f56b14e, `tools/hand-scripts/obng-measure-baseline.ini` (the Windows game's OBNG.ini of 2026-11-15
15:20, its values). OBVR's capture and render sampler; all six runs passed.

| place (run under artifacts/shadow/) | frames in time | shown again (SteamVR) | the frame's own work, ms (in time / near / slow frames) | scene pass, ms | pre-submit GPU, ms (median / p95) |
|---|---:|---:|---|---:|---|
| Market District (obng-profile-market/20261116-120815) | 41.9 % | 37.2 % | 8.0 / 10.2 / 14.6 | 7.4 | 9.6 / 15.0 |
| Anvil's docks (obng-profile-anvil-docks/20261116-121104) | 80.5 % | 16.0 % | 7.1 / 9.6 / 11.9 | 4.0 | 7.5 / 8.8 |
| Gold Road, three spots (obng-profile-gold-road-single-dreamair/20261116-121347) | 78.2 % | 15.8 % | under 5 (the frame less the wait for poses: 4.6) | 3.1 | 8.1 / 14.2 |
| the ride towards Anvil (obng-profile-ride-anvil/20261116-121744, -122123, -122701) | 91.4-94.3 % | 3.6, 2.6, 2.1 % | under 5 (4.9) | 2.1-2.4 | 5.4 / 7.9 |

"Own work" is the frame's length less the wait for poses and the running start's hold (`tools/re/capture-frames.py`,
"busy"); on the road and the ride the two waits overlap, so the frame less the wait for poses is given instead.

**Corrected the same evening (the section below, "the places flown again"): most of this table does not stand.**
- **The Gold Road's and the ride's rows are void.** Two mods of the Windows list open a box that pauses the world
  (Plunder.esp's question after every load, LoversHooker.esp's scroll 20 to 30 s after the save loads); the Gold Road's
  script closed neither and the ride's closed too early, so 97 % of those captures' frames were drawn behind a menu
  (frames.csv, `delivered_mode live_menu`). With them the two bullets "Outdoors the CPU is not the wall" and "The
  ride's long frames without Walkers" below are void as measurements; both places are measured again below.
- **The Market's and the docks' rows count menu frames as frames** (27.6 % and 21.5 % of the capture, before the
  script's first CloseAllMenus). Over the world's frames alone: the Market 31.7 % in time, the docks 78.5 %.
- **The machine was slower at noon than four hours later, by 30 to 60 % of a frame's own work, in the same
  configuration** (the Market's median 11.5 ms against 5.5 to 9.1 ms, the docks' 9.1 against 5.2; every module's
  share longer). The cause is not found. So these rows are no "before" for anything measured later.

- **Outdoors the CPU is not the wall** (void as measured here - a paused world; measured again below, where it
  holds): under 5 ms of work a frame on the Gold Road and the ride. The
  Gold Road's slow frames (14.6 % of them, 22.7 ms) have 3.3 ms of own work and wait 16.5 ms for poses, with a
  pre-submit time of 12.9 ms against 7.1 ms in the frames shown once - derived: the GPU at the Dream Air's frame
  size in the directions that cost most; not proven (the pre-submit number is wall time between two markers,
  knowledge/vr-compositor-pacing.md). The cut that would decide it: `[Probe] GpuPasses` on the Gold Road, or the
  same run at a lower eye resolution.
- **In a town the CPU is the wall** (measured): the Market District's slow frames (39.1 % of them) carry 14.6 ms of
  own work, the docks' (8.9 %) 11.9 ms - against 11.1 ms at 90 Hz. In the Market the frame is 7.4 ms of scene pass
  (Oblivion.exe 3.4, D3D9/DXVK 1.3, OBNG.dll 1.3, Oblivion Frame Fixes 0.4, OBVR 0.3; no function above 0.2 ms) and
  about 8 ms outside it (Oblivion.exe 5.8 with no function above 0.31 ms - 0x0070AC00, the heap's slow path
  0x00402480 0.28 -, ntdll 0.8, OBNG.dll 0.7, OBVR 0.6; `tools/re/pass-shares.py`). As on 2026-11-12 (P1: 41-72
  frames a second there; today 55): Walkers was not what made the town slow.
- **The ride's long frames without Walkers** (void - a paused world, the frames are the first seconds after the
  placement; the ride's real long frames: knowledge/background-loading.md, the addendum of the evening) (frames
  over 20 ms in the capture's 130 s): 28, 13 and 8 (863, 466,
  422 ms; 4, 3 and 6 of them over 40 ms), against 37, 42 and 58 (1 340 to 2 688 ms) on 2026-11-13 with Walkers'
  DLL loaded (32 plugins then, an older OBVR - no clean before and after). 6 to 52 % of their samples wait for
  poses (frames held by the compositor after a late one); the rest is 320 to 420 ms a ride, in run -122701:
  ntdll 28 %, Oblivion.exe 19 %, msvcrt 18.5 %, d3dx9_27.dll 16 % - a texture made on the main thread
  (knowledge/background-loading.md, the addendum of 2026-11-16). `tools/re/long-frame-chains.py` named the cull
  walk 0x0070AB40 < 0x0070E1A0 for half of them: void, the eip of those samples is in vrclient.dll and the stack
  words are stale.
- **Not measured**: the loader's pause by caller. `obng-measure-baseline-loads.ini` has the [Timed] lines for it
  (the pause 0x004322B0, the texture load, the two model lookups, their callers); run -122123 flew it with the
  summary off and run -122701 with it on, and neither wrote a timed line - see the bug below.

### The bug: with every counted probe off, seven routes were not installed (read, measured; fixed)

`Load` (plugin/src/PluginEntry.cpp) called the host's `installProbes` only when a counted probe or the memory probe
was on. That installer (Plugin.cpp, `InstallProbesSideEffect`) also installs everything that reads its own switch
from the INI: the routes VoiceDecode, ContactDedup, SoundCommit, the far actors with the view rule
(`InstallActorFarUpdate`), ReferenceAnimEvery, the actor shadows' rest, PassListKeep and the receiver filter, the
INI-switched probes and the [Timed] calls. With `[Probe] Memory=0` and no counter they were silently left out - the
log says only "Probes: off".

- **On Windows since 2026-11-15 15:20** (read: the game's OBNG.ini against `OBNG.ini.bak-2026-11-15-perf` - Memory,
  ProcessManager, CollisionWrites and CodePatches set from 1 to 0 that afternoon; the Windows OBNG.log of 2026-11-16
  08:38 has "Probes: off" and no line of voice decode, contact dedup or the far actors). The Linux game's own
  OBNG.ini has Memory=1 and was not hit.
- **Today's six runs flew that state** (measured: no line of those routes in their logs; the log of
  obng-profile-gate-guards/20261114-164228 has them). So the table above is the Windows game as it stands, not
  the routes as meant: the far actors' lower rate (1.2 to 4.7 ms a frame at the docks, 2026-11-11), the view rule
  (about 0.6 ms), the references' animation (0.26 ms), the actor shadows' rest and the voice lines' decode off the
  main thread were all off. The town rows are owed again with the fix.
- **Fixed**: `installProbes` is called on every load; each part decides by its own switch (all of them did
  already). PluginEntryTest's "every probe off" case asserted the missing call and now asserts the call. OBNG.dll
  of this commit (md5 ffab3813) is in both games since 2026-11-16 (Nadi: "go 1"; the builds before it kept in
  artifacts/backups: Linux 95ddf4c9, Windows db848452). **Seen in the Linux game the same afternoon** (run
  obng-profile-market/20261116-153427 and the runs after it: with `[Probe] Memory=0` the log has "Route voice
  player 0x006A9E00 ... on", the contact pass, the sound's commit, the far actors with the view rule and the
  references' animation; the ride's [Timed] lines write). Not yet seen in the Windows game.

## 2026-11-16 afternoon: the places flown again (measured, 20 Linux runs) - two mods' boxes had paused the world, the Gold Road's wall is the grass drawn four times

Nadi: "go 1 2" - the town rows with the load fix, the ride with the loader timed, the Gold Road's GPU by step. Linux,
the Beyond at 75 Hz (13.33 ms), the Dream Air's frame size (an eye of 4036x3376), the single pass, the Windows mod
list (51 plugins, no Oblivion Walkers), OBNG.dll ffab3813 (69b0c97), OBVR.dll 6da2bcd1 for the first five runs and
2ab65b6c from 16:08 on (OBVR's main, a build of f8dd562 by the OBVR session's word). All runs passed.

### What was wrong with the measuring, found on the way

- **A paused world measured as play.** Plunder.esp asks a question in a message box after every load;
  LoversHooker.esp hands the player a scroll (the Book menu) 20 to 30 s after the save loads. Both pause the world;
  OBVR draws it on behind the menu and the capture goes on (frames.csv: `delivered_mode live_menu`). The Gold Road's
  script closed nothing; the ride's closed at "placed", before the scroll. Void: every Gold Road and ride run of
  2026-11-16 up to 16:16 (97 % menu frames). The Market's and the docks' scripts close at every mark: 19 to 30 % of
  their captures are menu frames, all before the first sweep. Earlier runs checked by their frames.csv (the Gold
  Road 20261110-114256, the docks 20261111-092728, the Market 20261112-182234, the gate horde 20261114-215120, the
  ride 20261113-145740): 97 to 100 % world frames; the first ride of 2026-11-13 (142230) has 42 % menu frames.
- **Fixed**: `obng-profile-ride-anvil.txt` closes at the ride's marks and `obng-profile-gold-road-single-dreamair.txt`
  at every mark; `tools/re/capture-row.py` (new: a table row a capture) counts the world's frames only and prints
  the menu frames' share, and says "void" for a capture without world frames. `tools/re/capture-frames.py` still
  counts every frame.
- **The machine's load is not in a capture.** The Market run of 16:08 had a build of another session beside it (29
  object files written in its window). `tools/shadow-run.sh` now writes `machine-load.txt` into the run's folder
  (the load average and the six busiest processes every 10 s; the script's change is not yet run in the game). The
  runs from 16:42 on had the peers' word for no builds and a load under 2.3.
- **The GPU probe writes with a summary only**: `[Probe] GpuPasses=1` under `[Log] SummaryTimer=0` writes nothing
  (the first Gold Road probe run, 15:47). `obng-measure-baseline-gpu.ini` has the timer on.

### The Market District: the seven routes of the load fix are not seen in it; what the frame is over is what stands in the picture

`obng-measure-baseline.ini` ("on": the routes as played) against `obng-measure-baseline-seven-off.ini` ("off": the far
actors' whole update with the view rule, the references' animation rate, the actor shadows' rest, the sound's
commit, the voice lines' decode and the contact pass as the load bug left them). World frames only; own work = the
frame less the wait for poses and the running start, frames under 60 ms.

| run (obng-profile-market/20261116-) | | in time | own work, ms (median / p95) | GPU before submit, ms (median / p95) | the 40 s stand at the end: own work / scene pass / GPU |
|---|---|---:|---|---|---|
| 120815 | off, at noon | 31.7 % | 11.5 / 21.8 | 9.5 / 15.6 | 11.5 / 7.3 / 9.4 |
| 153427 | on, the first run after a reboot | 76.9 % | 7.5 / 13.4 | 7.8 / 10.9 | 7.8 / 6.2 / 8.0 |
| 160847 | off, a build beside it | 74.0 % | 8.8 / 13.2 | 8.0 / 11.1 | 9.3 / 6.8 / 8.5 |
| 161124 | on | 84.8 % | 5.3 / 10.2 | 6.3 / 8.5 | 5.3 / 4.6 / 6.3 |
| 164601 | off | 88.3 % | 5.5 / 10.1 | 6.2 / 8.0 | 5.2 / 4.5 / 6.2 |
| 164839 | on | 85.7 % | 4.9 / 9.8 | 6.0 / 8.4 | 4.4 / 4.0 / 5.9 |
| 165115 | off | 64.0 % | 9.1 / 15.0 | 8.6 / 12.8 | 10.1 / 7.7 / 9.4 |
| 165352 | on | 89.6 % | 4.2 / 8.9 | 5.5 / 7.6 | 4.0 / 3.8 / 5.5 |

- **On against off, where the picture is the same** (the sweep's first directions, towards the market: 9.3 to 10.1 ms
  of own work in all six runs from 16:08 on, the GPU 7.2 to 7.8 ms): no difference above half a millisecond.
- **The runs differ by the stand**, 40 s looking one way: 4.0 to 5.3 ms in four runs, 9.3 to 10.1 ms in two (both
  "off"), with the scene pass 3 ms longer and the GPU 3 ms longer in the same frames - more is drawn. What stands
  there is not seen (the window's screenshot is black in the single pass). The routes that were off do not draw; the
  actor shadows' rest saves 0.28 ms (S1, 2026-11-12). Derived: the crowd in view, not the routes; with three runs a
  side not excluded that the routes' absence has a part.
- **The docks**: "on" (153704) 85.2 % in time, 5.7 / 9.6 ms; "off" (161402) 87.5 %, 5.2 / 9.5 ms; at noon (121104,
  "off") 78.5 %, 9.1 / 12.6 ms.
- **Against 90 Hz** (derived: 11.1 ms less OBVR's running start of 3 ms leaves about 8 ms of own work): the light
  views fit (4 to 5.5 ms); the views with the market's crowd are 1 to 2 ms over at the median (9.3 to 10.1 ms) and
  5 to 7 ms over in the worst twentieth. The GPU fits in all of them (under 10 ms but for the heavy stands' p95).
- **Noon's row stands apart and is not explained**: the same configuration as 164601 with twice the own work, every
  module's share longer (inside the pass Oblivion.exe 3.44 against 2.58 ms, D3D9 1.33 against 1.14, OBNG.dll 1.30
  against 1.12; outside it Oblivion.exe 5.80 against 4.15), the GPU half as long again. Between them: a reboot
  (13:50), two OBVR builds, cold file caches for the mod list's 11 407 linked files in the day's first runs. Not
  separated.

### The ride towards Anvil, in a running world (runs obng-profile-ride-anvil/20261116-164227 and -165629)

93.3 and 93.8 % of the world's frames in time; own work 1.5 ms at the median, 2.9 to 3.0 at p95, 5.2 to 5.4 at p99; the
GPU before submit 5.0 ms (p95 7.6 to 7.7). 20 and 22 frames over 20 ms in the 120 s (680 and 749 ms), six over 40 ms
in each. What they are, by the timed functions: knowledge/background-loading.md, the addendum of this evening - ten
calls a ride of TES's update 0x00444FB0 at 12 to 33 ms (not read yet), two and five actors given their 3D on the
main thread at 24 to 72 ms (the loader's pause 35 and 98 ms of it), seven and eleven steps over 20 ms that hold
none of the timed functions.

### The Gold Road: the CPU is not the wall, the GPU is, and it is FoliageAA's grass passes

Runs under obng-profile-gold-road-single-dreamair/: 20261116-170021 (no probe), -170412 (`[Probe] GpuPasses`, one
frame of four), then three with the Linux game's FoliageAA.ini changed for the run and put back (`OBNG_GAME_INI=...
tools/with-game-ini.sh`; md5 b3823d51 before and after, a copy in artifacts/backups). FoliageAA (Nadi's plugin)
draws every grass draw and every leaf draw once per pass, 4 passes each as installed in both games. The sweeps and
walks at the three spots, world frames; GPU = SteamVR's time before submit.

| FoliageAA | slow frames, all spots | spot 1 (-33 -4): slow / GPU median / p90 | spot 2 (-27 -3) | spot 3 (-21 -1) | the probe: tall grass, ms a frame (spot 2 / the run's last windows, at spot 3) | tree leaves (the same two) |
|---|---:|---|---|---|---|---|
| grass 4, leaves 4 (as installed), -170021 | 15.0 % | 1.5 % / 7.0 / 8.0 | 51.1 % / 12.4 / 14.5 | 5.6 % / 10.8 / 11.7 | - | - |
| the same with the probe, -170412 | 18.8 % | 1.6 % / 6.6 / 7.9 | 42.9 % / 12.3 / 14.4 | 22.2 % / 11.1 / 12.4 | 5.7-7.1 / 8.9-9.0 | 1.8-3.3 / 0.4-0.5 |
| grass 2, leaves 4, -171314 | 1.5 % | 1.3 % / 6.9 / 7.7 | 1.8 % / 9.9 / 10.4 | 1.4 % / 8.0 / 8.4 | 2.7-3.1 / 3.2-3.3 | 1.6-3.1 / 0.4 |
| grass off, leaves 4, -170922 | 1.4 % | 1.1 % / 7.0 / 7.8 | 1.7 % / 8.1 / 8.9 | 1.5 % / 6.8 / 7.3 | 1.2-1.4 / 1.5-1.6 | 1.5-2.9 / 0.4 |
| grass off, leaves 1, -171704 | 1.3 % | 1.1 % / 6.0 / 6.7 | 1.1 % / 6.1 / 6.5 | 1.9 % / 5.7 / 6.2 | 1.4 / 1.4-1.5 | 0.4-0.8 / 0.1 |

- **The CPU**: 2.5 ms of own work at the median on the Gold Road, 5.9 at p95, 8.9 at p99 (the two runs as
  installed) - in a running world this time.
- **The grass's four passes are the slow frames**: 27 to 39 grass draws a frame cost the GPU 5.7 to 9.0 ms drawn
  four times, 2.7 to 3.3 ms drawn twice, 1.2 to 1.6 ms drawn once. With two passes or one the Gold Road's slow
  frames go from 15 to 19 % to 1.5 % at 75 Hz.
- **Against 90 Hz** (derived from the 75 Hz runs; 11.1 ms for the application and the compositor's 0.6 ms): as
  installed spot 2 does not fit (12.4 ms at the median) and spot 3 barely (10.8); with two grass passes spot 2 is
  at 9.9 ms (p90 10.4), without them 8.1, without the leaves' passes too 6.1. Not measured: Nadi's Windows game
  (its Direct3D 9 is not DXVK's) and the Dream Air's 90 Hz itself.
- **What it costs in the picture** is FoliageAA's own measure: the tall grass changed twice as much between frames
  without the passes (its README, measured in a headset 2026-11-03). Two passes were not looked at in a headset.
- The levers, none built (the plugin is its own project): `[Grass] Passes=2` in both games' FoliageAA.ini; the
  passes chosen by the GPU's time (4 where it fits, fewer where not); OBVR's dynamic resolution (off in these
  runs) takes the same milliseconds from every pixel instead.
- The earlier line "the pixels are not what the GPU time follows" (2026-11-10: twice the pixels a quarter more on
  the Gold Road) fits: the cost is the grass's and the leaves' fill, drawn several times.

### Shipped (2026-11-18): FoliageAA at two passes for the grass and the leaves

Nadi: the new beta ships FoliageAA with two passes. Read in the Windows game's FoliageAA.ini (written 2026-11-16 23:14):
`[Grass] Passes=2`, `[Leaves] Passes=2`, both `Method=supersample`. The Linux game's had 4 and 4 and is now the same
file (md5 f09fe295; the one before in artifacts/backups/FoliageAA.ini.linux-before-beta-2passes), so the harness
measures what ships. Measured above: grass 2 with leaves 4. **Not measured**: leaves at 2 (derived from the leaves'
rows: their 0.4-3.3 ms at 4 passes falls about by half), the Gold Road at 2 and 2 at the Dream Air's 72/90 Hz, and the
picture at two passes in a headset. FoliageAA's own default in its repository is still 4 (its project, not changed
from here).

## 2026-11-19: the pools' page release kept off the cell crossing (`[Route] PoolPageRelease`, class B; on in both games)

`MemoryPool::FreeUnusedPagesForAllPools()` 0x00402740 at a cell crossing skipped (the purge's other work and every
other purge stay). Measured (details and runs in knowledge/background-loading.md): the ride's worst grid move 35 -> 21-23
ms; the long flight (15 minutes, 64 crossings, `tools/hand-scripts/obng-stress-ride-long.txt`): the crossing purges 200
-> 64 ms in all, the longest 22.0 -> 3.9 ms, the grid's move over 20 ms 4 -> 2 times, the pools' committed memory
flat at 84.8 MB (84.5 MB peak without the route), the process's commit at the end 703 against 702 MB. Both PASS, no crash.
Open: Windows (deployed, not measured), and what is left at a crossing: the far cells' LOD lookups 5-10 ms
(FindFile asking the OS per new file - the listing of the loose files made once is the lever), the cells' attach, 0x004A25F0 2-4 ms.

## 2026-11-19: the loose files listed once (`[Route] LooseFileList`, class A, verified; on in both games)

FileFinder's `_access` questions answered from a listing of the game folder made at start on a thread of its own.
The far cells' LOD queue at a crossing 6.3 -> 1.4 ms mean (longest 9.9 -> 3.7 ms), the grid's move 15.7 -> 12.4 ms
mean, FindFile's OS time 911-934 -> 575-593 ms a ride. Check: 26 875 answers, 0 mismatches. Found on the way: the
Linux game's Data/Meshes had `Armor` and `armor`, which hid every linked Windows armor mesh in Linux runs until today
(fixed; the linker now refuses such twins). Next levers at the crossing: the cells' attach 0x00444340 (7-15 ms), the
render frame inside the step (3-30 ms), the archive lookup (about 1.4 ms a crossing, 37 us a call), 0x004A25F0 2-4 ms;
in the load: 6 143 FindFile calls for INIs (about 0.8 s a load).

## 2026-11-19: a cell crossing's rest, measured with the three routes on

knowledge/background-loading.md "what is left of a cell crossing". The levers left, by size a crossing (Linux):
the long render frame in a third of the crossings (12 - 29 ms, not split), 0x00665260 (3.3 - 3.8 ms every crossing,
the player's list walk), 0x004D5BD0 (1 - 4, twice 11 - 17), the far grid's update (1 - 5: the archive walk and the
map's scan 0x007B3A40), 0x004A25F0 (0.7 - 4.6), the heap's allocations (1 - 2.5). The step's other ~9 ms are OBVR's
wait for the headset (derived), not a lever.

## 2026-11-19: ArchiveLooseCheck - the archives' loose file `_stat` answered from the listing

knowledge/background-loading.md "the archive lookup's cost is the loose file check's _stat". Class A, verified (4 686
answers, 0 mismatches). The archive lookup 176 -> 18 ms a ride, the grid's move at a crossing 11.1 -> 9.6 ms mean
(longest 18.7 -> 13.8 ms). On in both games (OBNG.dll 6621bdb6). The folder-hash map is dropped (at most 6 ms a ride).
0x00665260's 3.4 ms a crossing are the quest target's door route search 0x0065D8D0 (class B or C, not cheap).

## 2026-11-19: the long render frame at a crossing - the renderer's lock

knowledge/background-loading.md "the long render frame at a crossing is the render thread waiting on the renderer's
lock". The texture prepare 0x0077AC90 takes the renderer's lock for every texture and waits while the loader's
precache 0x00763560 reads a texture file and runs D3DX under it: 326 ms of waits a ride, up to 12 ms each, 11 - 54 ms
in the long frames. Fix proposed: look at the texture's renderer data before taking the lock (class B: a lock-free
read of a pointer the creator publishes last; the pixel-data path's publish still to read). Second: the heap lock
0x00B32B80, 349 ms of short waits a ride.

## 2026-11-19: TextureLockSkip on

The long render frames at crossings are gone in the ride (render frames of 20 ms or more 3 - 4 -> 0, the longest
27 - 52 -> 16 ms); class B, check clean over 11.1 million prepares. On in both games (OBNG.dll 9b8ef08d). Waits for
Nadi's look in the headset (textures at a crossing: no flicker, nothing missing) before it is accepted. Left of a
crossing: the update step's grid move and its parts (attach, 0x00665260, 0x004D5BD0, 0x004A25F0), the heap lock's
short waits (349 ms a ride).

## 2026-11-24: the tutorial's fight - five small gains, and where the large one is

The fight (ImperialDungeon01, five people) is the place Nadi's Windows session ran at half rate in: the frame's
own work 15.6 ms against 11.1. The day's levers, each measured under Linux (details: knowledge/
background-loading.md, skinned-vertex-streams.md, render-thread-hardware-profile.md; OBVR's
docs/performance-draw-hooks.md): `[Route] PoolScan` 0.23 ms a frame, the volatile pack's compare 0.13, OBVR's draw
hooks 0.19, three draw wrappers inlined 0.19 (OBNG.dll's column), the routes' clock reads sampled and the
instancing asked only when needed 0.3 (the pass per draw). About 1 ms together (added, not measured as a sum);
4.5 ms are missing on Windows.

**Small things left, set aside** (class A unless said, none built):
- the eye switch, 0.27 ms: its instructions finish in 7 - 25 cycles and wait 130 - 200 behind the device call
  before them. Read from the recordings (run -201920): locked instructions are 1 % of D3D9.DLL's operations and
  0.9 % of the pass's operation latency (the device is created multithreaded, flags 0x54, and DXVK locks every
  call - that is not it), no single slow instruction stands out in the call's tail. Nothing to fix in the switch
  itself; the wait goes with the draw it follows.
- narrow reads for the carried registers: built, not exact outdoors (c13), no gain; taken out.
- the camera follower's walk up the parents, about 0.015 ms; the culler 0.15 ms and the instancing 0.09 ms a frame
  for a place where the instancing groups nothing.

**The large one: the frame is its draws.** No function is hot; the pass's cost is the count of draws times the
layers each goes through (engine, OBNG, OBVR, DXVK). In the fight an eye pass has about 660 distinct geometries
(the culler's draws less its repeats: 2 574 - 1 912, 2 480 - 1 816, 2 466 - 1 804) in 1 900 pass-list records, and
every record is drawn once an eye: about 4 200 device draws. A lit geometry gets a base pass (ambient and two
lights), a pass per further pair of lights, a texture pass, a specular pass per light, the pass without lights
(the fog) and the shadow receivers' pass: of about 1 790 lit records a frame 430 are base passes (0x60, 0x92, 0x65).
- **One lighting pass a geometry** (the pass builder 0x0085AE20 and ShadowLightShader's programs rebuilt as one
  program with a light array; class C): up to 1 360 records fewer. At the 2.7 us a record measured with the
  specular pass off (776 records, 2.13 ms) that is about 3.7 ms of the 6.6 - 7 ms pass under Linux, less what a
  heavier single draw costs; for Windows about 15.6 -> 9 - 10 ms of own work (derived, same share), and each
  geometry rasterised once instead of three to four times.
  **The game has it already (the same evening, knowledge/lighting-passes.md):** Lighting30Shader lights a
  geometry in one pass and is used for hair, heads and blended geometry only. `[Probe] Lighting30Kinds=1` gives
  it ShadowLightShader's geometry: the fight's scene pass 6.2 -> 2.7 ms, the own work 8.2 -> 4.5 ms, 2 291 -> 678
  draws an eye pass (Linux, two runs a side). With the actor shadow records added (`[Probe] Lighting30Shadows`,
  the same evening) 2.9 ms, 4.8 ms and 813 draws; the picture gate in a still room: 0.5 % of the pixels differ
  (two runs of the game: 0.18 %), a floor beside a torch carrier about a tenth darker (the one pass computes a
  light's direction at every pixel, the chain at every vertex); outdoors no gain and no loss. Open: Windows and
  Nadi's look, a long session, SkinShader's and ParallaxShader's geometry, an instanced program for outdoors.
  So this rebuild is medium, not huge.
  **2026-11-25, the first pictures outdoors without a menu over them** (a still camp from a fixed save,
  knowledge/lighting-passes.md "The picture gate outdoors"): the probe drew the terrain with one texture - a
  land block is the chain's alone, and since build 9d91c7bf it stays there. And surfaces in the noon sun are
  brighter with the one pass (a rock's top +37 %, its side +18 %, a tent's roof +7 %; nothing at night): the
  chain clips ambient plus light at 1 before the texture, the one-pass programs do not. **The clip is built
  (`[Probe] Lighting30Clip`, the same day, for all the shader draws as Nadi chose)**: the saturate set on one
  add of each of the forty lighting pixel programs, in the shader package's bytecode as Lighting30Shader's
  loader makes them. With it the rock's top, its side and the roof are the game's to 0.3 %, the game's own face
  and hair did not change in that scene, the still room and the fight's 3.2 ms did not either. The two
  leftovers of that measurement are read: the flag 0x400000 is a distant tree's billboard, which only the
  chain draws right (moved, a far red tree was green) and which stays the game's since build dbf2b739; the
  "rock 3 % brighter" was grass in the measured region - on clean parts it is +0.3 %. **The afternoon of
  2026-11-25:** a geometry under more lights than its program draws (seven or eight, read from each program) goes
  to the chain, which draws it as the game does (the still room with every moved geometry through the chain is
  the game's to 0.14 % of the pixels) - in the fight no list ever needed it; the specular fades with distance as
  the game's does (the still room's "far room +2.9 %" was the missing fade); with bloom the one pass differs from
  the game as without; SkinShader's and ParallaxShader's geometry moved too gains nothing in the fight (3.3
  against 3.2 ms). On in the Windows game since 12:11 for Nadi's look. A fifteen-minute
  flight with the probe on grew as the game's own (+118 MB against +120). Outdoors by day still nothing gained:
  2.9 ms against 2.7 - 2.8 in that camp, 56 records fewer of 790.
  What it leaves in the fight's pass (run -224725, 2.9 ms): Oblivion.exe 1.15 ms, D3D9 0.74, OBNG.dll 0.50,
  OBVR.dll 0.13 - every module by the same factor as the draws, so the next step there is again the draws (one
  for both eyes), not a function.
  Set aside around it, none built: an instanced vertex program for the one-pass shader, so that outdoors the
  instancing's gain comes back on top (medium: the game's pixel programs can stay if the vertex program hands
  them world-space positions and the lights are set in world space for a group with the same lights; the Gold
  Road's pass is 2.2 - 3.2 ms either way today); the shader package's ps_3_0 builds of the same programs (ten
  lights where the ps_2_a builds draw seven or eight; the fight had eight at most, on eight-light programs);
  a one-pass program of OBNG's own that makes
  the light's direction per vertex as the chain does - only if the floor's look beside a torch is wanted back
  (large: a direction per light through the interpolators).
- **One draw for both eyes** (the second eye made in the backend, not by a second draw; needs the vertex programs
  or DXVK itself changed): about a quarter of what is left (derived: DXVK's half, the eye switch, OBVR's hooks
  and the view re-apply for the second eye are about 1.9 of 7 ms).

## 2026-12-01: the one pass instanced, what keeps its groups small, and where a draw's time goes

- **Built and on in both games**: `[Route] DrawInstancing=2` instances Lighting30Shader's lighting pass (SM3000 / SM3002 /
  SM3004 / SM3006) on DXVK, the game's pixel programs kept (rows 15, 22). Mode 1 clean, picture gate clean; harbour
  0.17 - 0.22 ms, market 0.42 - 0.48 ms a frame less. knowledge/draw-instancing.md, page
  https://claude.ai/artifact/FBkeHqq88xHbmmRzhxzxYf.
- **Its groups in the harbour are near their ceiling** (row 22): the splits line counts the groups over the whole frame
  too (one frame in four since OBNG.dll 585dcda4 - counting every frame cost 0.024 ms).
- **A draw's time** (row 23): the engine 1.2 us, DXVK 0.9, OBNG 0.5 a draw, spread thin; a rebuilt draw path put back.
  The next large lever, if Windows needs one, is the submission on its own thread (row 24).
- **The harbour on Linux keeps 90 Hz now** (row 18): 7.2 ms of work a beat. Windows unmeasured since 2026-11-29.


## 2026-12-09: the flight round the Imperial City - what is built, what is left, and a way that is closed for now

knowledge/cell-change-hitches.md "The flight round the Imperial City" has the measurements; BodyTexturePreloadLogic.h
(HoldsOf) and StreamCleanupLogic.h the readings. OBNG.dll 7beca58f in both games.

- **Built and on**: the log's file kept open; `[Route] WavFill=2`; `[Route] StreamCleanupNoWait=2`;
  `[Route] BodyTexturePreload=3` (lean: the normal maps of the hands, feet and tails only - 56 textures against 216,
  the address space at the flight's start 3 340 MB against 3 591, without OBNG 2 943). Built and off:
  `[Route] SoundBufferShare` (no shorter frame, nobody listened). `[Probe] HitchWatch=<ms>` for measuring.
- **The stutters did not move** (frames of 33.3 ms or more in 90 s, VR: 5 - 8 with every change, 6 / 5 before):
  each long frame holds several causes at once.
- **Open, the body's normal maps without holding them** (the clean way; Nadi 2026-12-09: note it, for later). The
  lean preload still holds 56 textures for good - about 390 MB of the address space with high-resolution body
  textures - only so that the main thread does not load `Foot*_n.dds` / `Hand*_n.dds` itself when an NPC gets its
  3D (5 to 35 ms a load with the loader's pause inside; one file 800 ms). The clean way is to make them on the
  loader's thread for the NPC that is coming and to keep none.
  **Tried 2026-12-09 and taken out again**: after a queued head's run (BodyTexturePremake's hook, QueuedHead's
  vtable slot 1) the loader's thread asked the shader's texture cache 0x007B8200 (`__cdecl(out, path, 1, 0)`, the
  function the main thread's load goes through at 0x007B82C3) for the normal maps of the NPC's race and sex, parts
  2, 3, 4, and kept the last 24. The game ended at the save's load, twice of two runs
  (`artifacts/shadow/obng-profile-ic-flight/20261209-115401`, `-115507`): access violation reading 0x6361727D at
  Blockhead.dll+28D73 on the loader's thread, before the first frame; the registers hold text as a pointer
  (ESI = EAX = 0x6361727D, "}rac"), EBX = EDI = 0x7FFFFFFF as a string function's count.
  What is not known: what Blockhead hooks on that path and what it expects there (a guess: it hooks the normal
  map's lookup for its per-NPC overrides and reads the NPC from a place its own hook on the body's build fills -
  not filled, or stale, on the loader's thread right after a head). The preload calls the same function on the
  main thread at a loading screen and does not crash.
  Before trying again: read Blockhead's hooks around 0x007B8200 / 0x007B82C3 and the body build 0x0052D2C0 /
  0x0047AC20 (its source is public: shadeMe/Blockhead on GitHub), then either call what Blockhead expects first, or
  load the file below its hook (the texture's own creation 0x00701E00 on the loader's thread and an entry in the
  shader's cache), or run the game's own request under the lock BodyTexturePremake already shares with the main
  thread's body call. A test must load the save with Blockhead.dll in place - the crash is in the first seconds.
- **Next for the stutters**, by the measured share: the vertex buffer manager's lock (the wait site 0x00763572 in
  NiDX9Renderer::ReservePrepackedBufferSpace: 9 waits a flight, 55 - 58 ms in all, the longest 24 - 27 ms - the
  long RenderFrame at a crossing that TextureLockSkip did not take); the sounds spawned at a cell's attach
  (TESObjectREFR::AttachSound 0x004D9310 -> AudioManager::SpawnSoundReference 0x006AE4B0: 114 at the harbour,
  10 - 16 ms) spread over frames; the models loaded on the main thread at an equip (`Lights\Torch02.NIF` through
  BipedAnim::AttachBipedTorch, caller 0x0047A41A: 12 - 33 ms, most of it the loader's pause).

## 2026-12-27: the woods at -27 -3 on the Steam Deck taken apart - the processor is the limit, the trees are the largest part

Measured only, nothing built. OBNG.dll f35fddc7970373bd (the code of 2da8fa9) with the player's INI, OBVR's harness with the
stand-in headset, 1280x800 an eye, 72 Hz, `--exclusive`, no pictures; scene `tools/hand-scripts/obng-deck-woods-steps.txt`
(noon, weather 00038EEE, nobody fighting; `tg`, `tt`, `tlv` and the canopy shadow pass switched off for 4 s each, twice).
The Deck's own Oblivion.ini was not found, so the test game's settings hold (uGridsToLoad 5, bDrawShadows 0,
bDoCanopyShadowPass 1). Runs `artifacts/hand-script/wood2/20261227-140407`, `-140629`, `-140852`, `-141115`, `-141338`.

**Measured, five runs**, medians of the windows, ms a beat, the mean of the runs ("render" = the pose wait's end to the
present's end, "update" = from there to the next pose wait):

| | render | update | work | saved: mean (all windows) |
|---|---:|---:|---:|---|
| all on | 11.3 | 8.6 | 19.9 (18.1 to 21.3) | |
| trees off (`tt`) | 7.9 | 7.7 | 15.6 | 4.5 (3.9 to 5.4) |
| grass off (`tg`) | 9.9 | 7.8 | 17.8 | 2.2 (1.8 to 2.5) |
| leaves off (`tlv`) | 10.5 | 8.4 | 19.0 | 0.9 (0.5 to 1.4) |
| canopy shadows off | 11.3 | 8.4 | 19.8 | nothing (-0.4 to 0.04) |

- 72 Hz allows 13.9 ms, so the game runs at 36 beats a second here. No single switch brings it under that in the mean (trees
  off: 13.2 to 17.2 ms).
- **The graphics unit is not the limit**: 52 to 54 % busy at about 595 MHz. A quarter of the pixels (640x400 an eye, run
  `wood/20261227-135805` against `-135546`, both with the sampler, one pair) took 1.4 ms off the render part.
- The update part differs by up to 3 ms from run to run with nothing changed; the cause is not known. The render part stays
  within 0.4 ms.
- Pictures (run `wood-look2/20261227-141755`): `tt` takes the near trees away, the distant ones stay; `tlv` leaves bare trunks.

**The steps by stopwatch** (`[Timed]`, run 141338, ms a frame, all on -> trees off):

| step | all on | trees off |
|---|---:|---:|
| ProcessManager::Update 0x00678510 | 3.22 | 3.16 |
| GridCellArray::UpdateManagedNodes 0x004823D0 | 1.55 | 0.56 |
| - in it BSTreeNode::UpdateSelectedDownwardPass 0x00563F20 (533 calls, 244 of them past the frustum test) | 1.12 | 0.12 |
| - in that BSTreeModel::Update 0x00560220 (the tree's level of detail, 244 calls) | 0.46 | 0 |
| GridCellArray::RunAnimations 0x00482470 | 1.40 | 1.46 |
| PlayerCharacter::Update 0x00671620 | 0.50 | 0.51 |
| scripts 0x004CB8C0 (25 calls) | 0.36 | 0.36 |
| TESWaterSystem::UpdateWaterSystem 0x0049E880 (in the render part) | 0.73 | 0.74 |

**The draws** (the occlusion cull's lines of the same run, a pass, all on -> trees off): draws 1152 -> 645, of them left out
270 -> 33; the direct shapes drawn 483 -> 87, the direct strips drawn 349 -> 235; the eye pass 6.6 -> 3.8 ms, the culler's own
cost 1.1 -> 0.4 ms.

**Read:** the trees go through the direct entries, which draw instancing does not take (it groups the pass lists' records,
about 200 a frame here). So the roughly 400 direct shapes of the trees go out one by one (derived).

**Leads, none built:**

1. The trees' draws, the largest part. First to be counted: how many of the direct shapes share geometry, program and
   textures. Without that number no gain can be named.
2. The trees' update, at most about 1 ms, for example half of the trees a frame (class C). `[Route] GridUpdate`, the same
   work as a flat run, gave nothing on 2026-11-09.
3. UpdateWaterSystem's 0.73 ms with no water in the picture. The source calls RenderWaterGroupStencil outdoors whenever the
   water type reflects; that this is where the time goes is unverified.

**Proton's helper xalia.exe, repeated** (in turn with, without, with, without): work 21.3 / 20.5 / 18.1 / 20.1 ms, so no gain
is shown; the render part 11.5 / 11.1 / 11.3 / 11.1. It takes 15 % of a core.

**Not usable:** run `20261227-140140`, whose stopwatches also sat on DrawWorld 0x0040C830 and FinishAccumulating 0x007AE070:
OBNG did not take the eyes there (one pass off, 11 of 12 functions timed), so its totals are not the player's. That the
stopwatches caused it is unverified.

## 2026-12-27, afternoon: lowering the processor's work in the woods on the Steam Deck

The base is 351517c with the player's INI; scene, harness and settings as in the section above. A route with an `...Alternate`
key was switched every second within one run, so its two numbers come from the same minute; the tag is the run's name in the
work's notes, the folder the one under OBVR's `artifacts/hand-script/`.

### The cells' animation loop: 0.44 ms (class C, on for players)

- **Measured** where the time went (run wa-1): `[Route] ReferenceAnimEvery=4` leaves out the calls of what has nothing to
  animate, but the loop at 0x004CCC50 still visits all of about 4,000 references a frame to decide that, 1.40 ms.
- `[Route] CellAnimList=1` (`src/engine/scene/CellAnimListLogic.h`, `plugin/src/CellAnimList.cpp`) walks a cell's list in one
  frame of 4 and keeps what needs its call every frame; the other frames run that short list.
- **Measured**, medians of one-second windows in one run: 1.361 -> 0.922 ms a frame (`wood2/20261227-152029-slot1`) and
  1.475 -> 0.998 (`wood2/20261227-152353-slot1`). What is left are the animations themselves, about 78 calls of 7 us each.
- The pictures of two runs at Water's Edge (`look4`, 32 pictures) differ by moving animals, leaves and grass only.

### Hidden trees and land blocks leave the pass lists: 0.25 ms (class B, on for players)

- **Read** (tes4decomp ParallaxShader.cpp, the entries and RemoveAll 0x007AA6C0 in the instructions): four functions draw the
  land, the tree billboards, the leaves and the branches from pass lists. Each sets an item's lights, textures, constants and
  matrix up and then draws through the direct entries, and only there the occlusion culler left the hidden ones out.
- **Measured**: of 740 items a pass 259 are hidden (of the 269 billboards 160).
- `[Route] PassListCull=1` (`src/engine/render/PassListFilterLogic.h`, `plugin/src/PassListCull.cpp`) asks the culler before the
  function runs and takes the hidden ones out of the list. Taking an item out can only make the next one's set-up fuller, or
  the same as if the hidden one had never been there: the functions compare each item with the one before it.
- **Measured** (`wood2/20261227-154510-slot4`, only this route switched, 78 pairs of neighbouring one-second windows): the four functions
  0.25 ms a pass less (mean, standard error 0.03), the eye pass as a whole 0.28 (0.06).
- A first run (`wood2/20261227-153018-slot1`) had said 0.46 ms. It switched the water's reflection in the same windows, and the
  stopwatch also counted the lists run outside the eye pass, so part of the water's gain was in it. The stopwatch now counts
  the eye pass's lists only.

### The water's reflection while no water is seen: 0.53 ms (class C, on for players)

- **Read** (tes4decomp TESWaterSystem.cpp, WaterShader.cpp, the entry and the test at 0x0049E9A7 in the instructions):
  UpdateWaterSystem 0x0049E880 renders the mirrored scene into a 256 x 256 texture (0x0049BEF0, RenderWaterGroupStencil) in
  every frame outdoors whenever the water type reflects. The suspicion of this morning's lead 3 holds. The texture has one
  reader, the water shader's pipeline step 0x007DCBD0.
- **Measured** (run ta-1): that render is 0.62 of the 0.73 ms. The woods draw four water shapes a frame, all of them behind the
  ground, so counting draws did not do (run wa-1: nothing saved); an occlusion query around each draw does.
- `[Route] WaterReflectionEvery=8` (`src/engine/render/WaterReflectionRestLogic.h`, `plugin/src/WaterReflectionRest.cpp`):
  while no water pixel was seen for 90 frames the render runs one frame in 8, and at once when the camera has turned by
  2 degrees or moved by 100 units since the last one. With water in the picture it is the game's.
- **Measured**, one-second windows switched within one run: 0.595 -> 0.064, 0.592 -> 0.065, 0.607 -> 0.066 ms a frame. The
  harness's head stands still; a head that turns by more than 2 degrees in 8 frames gets more of the renders back.
- Not seen in a run: the device's Reset, which gives the queries back (the vtable's slot 16).
- **Pictures** (`look6/20261227-161027-slot2`: this, the trees' turns, the hidden trees, the cells' lists and the stereo twin on, against
  two runs of 351517c): at the waterfront, 16 views an eye, below the horizon at most 0.5 % of the pixels differ by 24 or more; the two
  base runs differ by 0.44 % from each other. The sky differs in both eyes alike: the weather before the script fixes it is rolled, so
  the clouds stand elsewhere. In the woods 9 to 15 %, the base runs 6 to 14 %, since the grass is strewn anew in every run; seen by eye,
  every tree is there and the two eyes agree.

### The trees' update by turns: 0.43 ms (class C, on for players)

- **Read** (tes4decomp BSTreeNode.cpp, the entry 0x00563F20 in the instructions): every tree of the loaded cells is updated in
  every frame - its level of detail from the camera's distance, then the node pass over its children - though a tree stands
  still. In the woods 532 trees a frame, 157 of them in the frustum (**measured**).
- `[Route] TreeUpdateEvery=4` (`src/engine/scene/TreeUpdateTurnsLogic.h`, `plugin/src/TreeUpdateTurns.cpp`) updates a tree in
  the frustum in one frame of 4, at once when the camera has moved by 128 units since its last update, when its leaf test is
  due, when it is new and when its last update is 4 frames old. What it changes: a tree's level of detail follows the
  camera up to 3 frames late.
- **Measured** (`wood2/20261227-154942-slot2`, 111 pairs of neighbouring one-second windows): 1.06 -> 0.57 ms a frame by the
  medians, 0.43 ms (standard error 0.01) by the pairs.

### The cells' script loop: 0.24 ms (class C, on for players)

- **Read** (tes4decomp TESObjectCELL.cpp, 0x004CB8C0 in the instructions): TESObjectCELL::RunScripts walks all references of the
  25 loaded cells in every frame to find the ones with a script, about 4,000 a frame.
- `[Route] CellScriptList=4` (`plugin/src/CellScriptList.cpp`, the lists of CellAnimListLogic.h) walks a cell's references in one
  frame of 4 and keeps those that have a script or are containers, people or creatures; the other frames run that list, in the
  same order. A script runs in every frame as before. What it changes: a reference that is given its script while its cell is
  loaded runs it up to 3 frames later the first time.
- **Measured** (the same run, 123 pairs): 0.42 -> 0.17 ms a frame by the medians, 0.24 ms (standard error 0.01) by the pairs.
- **Checked** in a ride with fights (`obng-deck-ride-fights/20261227-161424-slot1`, `CellScriptListCheck=1`): 436,227 references with
  something to run looked up in the short lists between their walks, 0 missed.

### Hidden trees left out as a whole: 0.27 to 0.37 ms (class C, on for players)

- **Read** (tes4decomp BSTreeNode.cpp, the instructions): BSTreeNode's OnVisible 0x00563E80 (slot +0x7C) asks whether trees are
  shown and calls NiNode's 0x0070AB40. The occlusion culler's cull walk asked only about nodes with NiNode's or
  BSFadeNode's own entry, so a hidden tree was walked with all its levels of detail, its geometries were registered, and each
  was left out one by one at its draw.
- `[Route] OcclusionCullTreeNodes=1` (`plugin/src/TreeNodeCull.cpp`) lets the walk ask about trees too, from the first hidden draw
  below one on (two for the other nodes: a distant tree is a single billboard).
- **Measured** (`wood2/20261227-155326-slot4`, 98 pairs of neighbouring one-second windows): nodes left out a pass 10 -> 149, objects visited
  4,058 -> 3,674, hidden draws met later 233 -> 64; walk and finish together 0.37 ms a pass less by the median, 0.27 (standard error
  0.08) by the mean. The render part of the beats, 26 pairs: 0.59 ms less (0.09).
- What it changes is the culler's own: what comes out from behind something may show one frame late.

### The second eye without a second set-up: 0.1 ms net, built, off (class C)

- **Read** (this repository, StereoEyeSwitchLogic.h; docs/decomp-audit-2026-12-03.md, block 5): between the two eyes of a draw the
  route reads 48 constant registers, moves the view and sets the changed constants again, about 860 times a frame in the
  woods. The stereo twin of the branch `stereo-twin-1c` draws the second eye with a copy of the vertex program that adds one
  constant. Its first two builds gained nothing: they switched the draw instancing off. The branch's last commit repairs
  that and had never been run; it is taken over here.
- **Measured** (two runs switched by one-second windows, `wood2/20261227-155813-slot2` and `20261227-162624-slot1`): the eye pass 0.30 and 0.25 ms less
  (standard errors 0.04 and 0.03), the render part of the beats 0.28 (0.09) and 0.17 (0.06) less, but their update part 0.14
  (0.06) and 0.16 (0.04) more. 396 groups of the instancing with it and without. The pictures are clean (see the water above).
- **Where the rest goes.** **Measured** (sampler run `20261227-162137-slot1`, twin off): the main thread waits 0.9 ms a frame in
  NtWaitForAlertByThreadId outside the eye pass, 0.30 of it with D3D9.DLL on the stack, 0.29 with OBVR.dll, 0.11 under Controls::Poll.
  **Derived**: the part in D3D9.DLL is the wait for DXVK's command thread when the picture is handed over; a main thread that draws
  faster waits longer there. **Unverified**: no run timed that wait with the twin on.
- Decision: `[Route] StereoTwin` stays off for players; about 0.1 ms is not worth a second set of vertex programs. It is worth another
  look when the hand-over no longer waits. `StereoTwinAlternate=1` switches it by window.

### The cells' walks without waiting for memory: 0.31 ms (class A, on for players)

- **Read** (0x004E3F30 in the instructions) and **measured** (the sampler run sa-1, single instructions): of the 0.37 ms a frame that
  TESObjectREFR::UpdateAnimation spends itself, 757 of 821 samples stand behind three loads, each of an address the one before
  returns: the 3D's child count, the first child, that child's controller. About 950 references a frame are visited so.
- `[Route] CellListAhead=1` (`src/engine/scene/CellListAheadLogic.h`, `plugin/src/CellListAhead.cpp`): before the walks of
  CellAnimList and CellScriptList visit a block of 16 references, they ask for all of the block's data stage by stage, so the
  waits overlap. The visits themselves stay as they are.
- **Measured** (`wood2/20261227-161914-slot1`, switched within one run): the animation loops 1.19 -> 0.88 ms a frame by the medians, 0.278 (standard error
  0.008) by the pairs; the script loops 0.19 -> 0.16, 0.031 (0.001) by the pairs. The update part of the beats: 0.39 ms less (0.03).
- An earlier note (knowledge/render-thread-outside-the-pass.md: a prefetch of the next objects' lines changed nothing) is about the
  actors' node arrays, whose lines lie side by side. Here the chain of three is what costs.

### The cull walk's next children asked for ahead: 0.13 to 0.16 ms (class A, on for players)

- **Measured** (sampler run sa-1): the hottest single instruction of the frame, 0.43 ms, is the first one of NiAVObject::Cull
  0x007073D0, which reads the flags of the child that NiNode::OnVisible 0x0070AB40 visits next (**read**: the loop at 0x0070AB60).
- `[Route] CullPrefetch=4` (`plugin/src/CullPrefetch.cpp`) takes the call at 0x0070AB6E: at a node's first child the next three are asked
  for, at every child the one four places on.
- **Measured** (`wood2/20261227-162401-slot1`, 93 pairs of neighbouring one-second windows): walk and finish 0.16 ms a pass less (standard error 0.05); the
  render part of the beats, 30 pairs, 0.13 less (0.04). A first form without the first child's step (`wood2/20261227-161914-slot1`) gave 0.07 (0.03) by
  the stopwatch and 0.26 (0.05) by the beats. Below the 0.2 ms this list asks for before an item is begun; kept because it was
  built, holds in both runs and changes nothing that is computed.

### Far cells' lists walked in one frame of 16: 0.1 to 0.2 ms (class C, on for players)

- The walks of CellAnimList and CellScriptList only look for references that have started to need something; what is known to need it
  is served from the lists in every frame. In a cell that does not touch the player's - more than 4,096 units away, 16 of the 25 cells -
  that may be noticed later.
- `[Route] CellListFarEvery=16` (`src/engine/scene/CellListFarLogic.h`, `plugin/src/CellListFar.cpp`); `CellListFarAlternate=1` switches it
  by window. **Read**: the cell's coordinates at +0x3C, GetDataX 0x004C9A80 and GetDataY 0x004C9AA0.
- **Measured** (`wood2/20261227-163334-slot1`, switched within one run): 888 -> 433 references walked a frame; the animation loops 0.082 ms less
  (standard error 0.007), the script loops 0.023 (0.001). The update part of the beats: 0.22 ms less (0.02), twice the stopwatch's number;
  **unverified**: the rest may be the references' lines that no longer push others out of the cache.
- **Measured** (`obng-deck-ride-fights/20261227-163627-slot1`, with `CellScriptListCheck=1`): every expect line found, 511,894 script entries checked, 0 missed.

### The whole of 2026-12-27 against commit 351517c: 3.2 ms less in the woods

- **Measured**, five runs a side in turn (w f f w w f f w w f), `--exclusive`, 1280x800 an eye, the stand-in headset at 72 Hz; before: 351517c
  with its player preset, after: this branch with its own. Milliseconds of work a beat, mean of the runs' medians with standard error:

  | woods, all on | before | after | less |
  |---|---:|---:|---:|
  | work, median | 19.51 | 16.29 | 3.21 (0.54) |
  | render, mean | 11.76 | 9.95 | 1.81 (0.24) |
  | update, mean | 8.08 | 6.38 | 1.70 (0.47) |
  | work, 95th percentile | 22.87 | 19.48 | 3.39 (0.76) |
  | work, 99th percentile | 25.74 | 22.37 | 3.37 (0.92) |

  The five runs after: 15.7, 17.2, 15.3, 15.6, 17.7; before: 19.3, 19.5, 20.4, 19.1, 19.3. The update part varies by 2 ms between runs of
  one side, as it did before. Beats over 13.9 ms: 100 % before, 91 % after (79 to 100).
- The ride with fights (`obng-deck-ride-fights`), medians of the runs: the ride 10.83 -> 10.23, the first fight 20.47 -> 18.89, the second
  22.88 -> 21.50. No stretch is slower. The third fight lies outside the capture.
- Runs: woods before 165654-slot1, 170403-slot1, 170625-slot1, 171342-slot1, 171605-slot1, after 165917-slot1, 170140-slot1, 170848-slot1, 171118-slot1, 171828-slot1;
  fights before 172051-slot1, 173025-slot1, 173347-slot1, 174352-slot1, 174714-slot1, after 172413-slot1, 172735-slot1, 173709-slot1, 174031-slot1, 175036-slot1.
- **One of the runs after crashed** (**measured**, `obng-deck-ride-fights/20261227-172735-slot1`, third spawn, slot 1): an access violation at
  OBVR.dll+170A02, **read** in OBVR's map and code: game::ActorBoneNode, asked by ReadFightersHealth for actor 340ECA50. OBVR keeps an
  actor's bones by the actor's and its 3D root's address (BladeBodies.cpp KeptFor, BodyKeepLogic.h ChooseKeepSlot); the bone it had
  kept held other data by then (its name pointer read BF5F5C6A, -0.87 as a float). **Derived**: the 3D was made anew and its root lay at
  the old address, so the kept bones counted as current; IsBone reads through them without a guard. None of today's routes frees or
  writes a node. **Unverified**: not reproduced, and whether the routes make it likelier by their timing. Fourteen more fights a side
  (no profiler, two games at once) ended without a crash: 1 in 22 runs with the routes of today or a part of them, 0 in 19 without.
  For OBVR to pick up.

### The final state looked at for crashes and artifacts (2026-12-27, 20:04 to 21:06)

- Until then the final set of switches had **no** picture comparison: `CellListAhead`, `CullPrefetch` and `CellListFarEvery` had none at all,
  the other six had one with StereoTwin=2 on, which players have off. All runs were outdoors at two places and on one ride.
- **Measured**, before (351517c) against after (this branch), each with its player preset, parallel runs, 1280x800 an eye; 12 runs after and 11 before, all PASS, no crash:
  - Woods and waterfront (`look6`, after 200449-slot1, before 200509-slot3): the lower 55 % of the 32 waterfront pictures differ by at most 0.12 % of
    the pixels (24 or more of 255); two runs of before by 0.19 %. In the woods 9 to 18 %, as between two runs of before (leaves, grass).
  - Fourteen frames in a row from a sudden turn on, nine turns, three of them at the waterfront, where water was in the picture before and after (`turns`, after 202013-slot1, 202745-slot2,
    before 202842-slot1, 202419-slot2): from the second frame on a frame differs from the next by at most 1.2 % (after) and 1.0 % (before)
    in the woods, 0.2 % on both sides at the waterfront. No step that only one side has.
  - Water that comes into the picture after five seconds of sky, four times (`waterin`, after 210305-slot2, before 210103-slot1): at most 0.1 % from a
    frame to the next on both sides; both brighten over 4 to 7 frames alike (the game's HDR). The water there is dark, its reflection faint.
  - Eight sudden side steps of 250 to 600 units among the trees, 24 frames in a row (`steps`, after 205327-slot1, 205651-slot1, before 205341-slot2,
    205705-slot2): after the step at most 1.2 % from a frame to the next (after) and 1.0 % (before), no tree that comes late.
  - Houses, taverns, guild, four dungeons and caves, night, dusk (`sweep`, `sweep2`): the still pictures are equal within 0 to 3 %; Memorial Cave
    8 %, the player's own body in the picture. Benirus Manor and `coc Bruma` are black on both sides: not looked at.
  - Ten outdoor places with the weather fixed at each (`sweep3`, after 203809-slot2, 204845-slot1, before 203754-slot1, 204230-slot1, 204900-slot2): market, plaza, Anvil,
    coast, harbour, snow, hills, lake, rain. What differs differs between two runs of before too: people, walkers, grass, clouds.
  - The places with the actors' AI on (`sweep-ai`, 201529-slot1) and the long fast ride (`stress-np`, 204243-slot2): PASS.
- **Not covered**: a headset with SteamVR, a session of hours, a device Reset, loading a save in between, Oblivion planes.
  Turns and steps are sudden ones; a slow, steady movement was not looked at frame by frame.

### Looked at and not built

- **The trees' draws grouped (lead 1): the largest item left.** **Measured** with `[Probe] DirectDrawCensus=1`, all routes of today
  on (`wood2/20261227-175357-slot1`): 236 tree draws a pass are 122 groups of one mesh, program, texture and alpha reference (273 and
  106 before the routes), so at most 114 draws would go: 41 of 75 on ShadowLightShader, 46 of 67 branches, 27 of 94 leaves.
  **Derived**: about 0.37 ms at what a direct draw costs in the submit, less the groups' own cost. It takes three vertex programs
  rebuilt with an instance stream and a list that is collected before it is drawn (knowledge/draw-instancing.md, last section).
  The draws on ShadowLightShader differ in the matrix c0-3 alone and are the place to begin. Not started: there was no time left to
  prove it.
- **The animation loop's search for running sequences.** Built, checked (6,321 sequences compared in the ride with fights, 0 different) and
  taken out again: TESObjectREFR::UpdateAnimation 0x004E3F30 spends 0.37 ms a frame itself in the woods, but not in that search. Its
  call at 0x004E3FB6 was reached 0 times in the woods and 3,144 times in the whole ride (**measured**). The time is three waits for
  memory before it: the 3D's child count, the first child, that child's controller.
- **The pass lists' data asked for ahead.** Built like the cells' walks (item, geometry, data, buffer record, chips, shader property and
  textures, 16 items at a time), measured and taken out: 0.025 ms (standard error 0.008) in the four list functions, nothing in walk
  and finish together (`wood2/20261227-162847-slot1`). The culler's question before each list has the first lines loaded already.
- **The main thread's waits: 0.9 ms a frame** (sampler run `20261227-162137-slot1`, NtWaitForAlertByThreadId, all outside the eye pass; **measured**). 0.30
  with D3D9.DLL on the stack, **derived**: DXVK's command thread at the hand-over of the picture. 0.29 with OBVR.dll, whose map
  puts the address in GetHandScriptHeadPose, the harness's own part. 0.11 under Controls::Poll 0x004046A0: IDirectInputDevice8::Acquire
  of the joystick in every frame. Nothing here for OBNG above 0.2 ms.
- **Sight tests.** Actor::LineOfSight 0x005F2820 0.23 ms a frame inclusive (the same run), 0.17 of it for the actors' avoidance
  (CollectAvoidanceData 0x00681D90). Asking less often changes how people walk; at best half of it, under 0.2 ms.
- **The update walk's next children** (NiNode::UpdateSelectedDownwardPass 0x0070A190, the load at 0x0070A1ED): 0.13 ms of waits, the same
  remedy as in the cull walk would take part of it. Under 0.2 ms.
- **The far LOD on foot** (open since 2026-11-14). **Measured** (`wood2/20261227-163950-slot1`, `OcclusionCullLod=2`, counts only: the machine was
  building meanwhile): 117 far pieces asked a pass, 45 of them against a hidden verdict. **Derived**: at about 5 us a draw 0.2 ms, less
  about 0.07 ms for 48 tests more a pass. Not worth a mountain that comes back a frame late; `OcclusionCullLod=0` stays.
- **The distant objects' list** (BSBatchRenderer::RenderDistantLODPassList 0x007F9410): 0.45 ms a frame by the stopwatch. **Read**: it is
  instanced already (up to 228 copies a draw, UpdateInstanceData 0x008115C0 copies them for every group). No part of it above 0.06 ms.
- **DXVK's device lock.** **Measured** (`20261227-162137-slot1`): 0.28 ms a frame in D3D9.DLL+1AD9F0, **read**: a recursive spin lock taken at every call into
  the device, never contended here. Only fewer calls make it cheaper; the device has to stay multithreaded, the loader makes textures.
- **The culler's decisions**: 0.60 ms a pass, 355 of 689 draws with their rectangles; about 140 of those (at a port's edge, near the camera)
  are never tested and could keep that for some frames. **Derived**: about 0.14 ms.
- **The actors' package** (HighProcess::Update 0x0063A210): 0.7 ms a frame for 50 to 60 actors (`20261227-163110-slot1`), spread over many small calls. The
  sampler's 0.2 ms under GetDistanceFromReference 0x004D7E90 are a return address left on the stack, not time spent there.
- **Reference counts and copies in the system libraries.** **Measured** (`20261227-162137-slot1`): kernel32.dll 0.53 ms a frame, 0.37 of it behind the
  locked instruction of InterlockedIncrement and InterlockedDecrement, from many callers (NiGeometry::GetPropertyState 0x00405760 hands
  out a counted pointer); msvcrt.dll 0.46 ms, nearly all of it DXVK copying shader constants. The first is the locked access itself, the
  second goes down only with fewer constants set.
- **ThinLTO for the clang-cl build** (`-flto=thin`, measured and not kept). Two runs a side: the eye pass 0.04 ms less, decide 0.02; two
  sampler runs (`20261227-165152-slot1` without, `20261227-165415-slot1` with): OBNG.dll 11.1 % of the samples without, 11.3 % with. Nothing. The guarded
  functions are the same in both builds. MSVC, which builds the releases, has /GL for it: not measured.
- **Found on the way: nine of the 19 `__try` blocks are missing in a clang-cl build.** **Read** in this branch's OBNG.dll: only ten
  functions of the plugin set up a handler. clang-cl drops the handler where the block holds plain memory reads and no call:
  OcclusionCullReadName (its code at 0x10146D30 has no frame for one), GuardedWord and GuardedText (EditorIdKeys.cpp), ReadBytes
  (CodePatchProbe.cpp, VoiceDecode.cpp), ReadName, CopyName, ShaderOf and ClassName. A bad pointer there ends the game instead of being
  caught. **Unverified**: whether it ever happened, and that MSVC's release builds keep them. Not changed here.
- **The grass.** **Measured**, all on against grass off in the same run: 0.8 to 2.0 ms of work a beat less without it (four runs),
  though its own pass list costs 0.23 ms and its blocks are built 6 or 7 times in a whole run. With grass on nearly every
  other step takes 5 to 15 % longer, those of the update too, while the graphics unit is busy 50 to 53 % instead of 27 to 38 %.
  That fits one power budget shared by the processor and the graphics unit (**unverified**: no run held the clock fixed). It
  is a graphics item, not a processor one: fewer or cheaper grass pixels would help both.

## 2026-12-28: large fights and full cities with Better Cities and Unique Landscapes on the Steam Deck

A copy of the Deck's game with both mods, flat screen, 1280x800, `--exclusive`, no pictures during a measurement. "Without" is the
game with xOBSE and no OBNG, "with" is main 27376cd with the player's INI. Frame times from MangoHud between the script's marks.

| place (runs a side) | without, ms | with, ms | |
|---|---:|---:|---:|
| Chorrol, 25 against 25, early (3) | 28.30 | 22.84 | -19 % |
| the same, late | 25.40 | 19.70 | -22 % |
| Tamriel -27 -3, 25 against 25, early (2) | 22.46 | 19.59 | -13 % |
| the same, late | 19.67 | 16.67 | -15 % |
| Chorrol, the city (2) | 16.99 | 12.41 | -27 % |
| Skingrad, the city (2) | 11.39 | 9.49 | -17 % |
| outskirts (2) | 13.67 | 11.67 | -15 % |
| waterfront (2) | 12.67 | 11.65 | -8 % |

No crash in any run (**measured**). Two runs of one side differ by up to 1 ms in a fight.

### Where a fight's frame goes (**measured**, stopwatches, Chorrol, 21.5 ms)

DrawWorld 8.8; the process lists 6.9, of it the high actors 6.45 (character controllers 1.12, detection 1.23 with the sight checks 0.71);
the physics' world step 1.30 on average and up to 2.75 (1.7 steps a frame: the game runs one per 16.7 ms begun, `fMaxTime`); the support
check of standing actors 0.58; the characters' integrate 0.37; the rays of the sight checks 0.27; their body caches 0.53.

### Built: the sight checks' body cache (`[Route] SweepCache`, class B, on for players)

A sight check collects the bodies between two actors and sorts them, 30 times a frame, 18 - 21 us each. The rebuild reads the order from the
world's own sorted lists: 7 us. **Measured**, two fights a side with one DLL: sight checks 0.760 / 0.718 -> 0.365 / 0.364 ms a frame. The
check, and why its first form would have condemned the rebuild wrongly: knowledge/broad-phase-cache.md.

### Answered: "OBNG is slower in the woods looking north"

At Tamriel -27 -3, everybody calm, OBNG was slower than the game alone in one direction. **Measured**, ms a frame (two runs each):

| looking | without | with | with, `LodLists=0` |
|---|---:|---:|---:|
| north | 7.69 | 8.35 | 6.10 |
| east | 7.99 | 6.86 | 6.27 |
| south | 7.89 | 6.81 | 6.44 |
| west | 8.72 | 7.78 | 6.91 |

- **It is the distance, and it is more picture, not a loss.** The game alone takes its distant trees and buildings from the lists it was
  shipped with, which know no mod. `LodLists=1` works them out from the active plugins. With `LodLists=0` the distant trees in the
  picture are the game's again (seen side by side), and OBNG is faster in all four directions, north by 21 %.
- **The price of that distance** is 2.2 ms looking north and 0.4 to 0.9 ms elsewhere, with `LodMerge=1` on (1 620 copies merged into 366 shapes).
  The profile shows it as draws: DrawPass, the texture stages, the property lookups and D3D9.DLL.
- **Not worth a lever for the fights and cities**: there the same distance costs nothing that shows (**measured**, one run a side right after
  each other, with / `LodLists=0`): Chorrol 10.40 / 10.88, Skingrad 8.57 / 8.73, the fight early 21.05 / 21.33, late 17.53 / 17.30 ms. Open for
  the woods alone: merging the far copies over several cells instead of one cell at a time (**derived**: fewer draws; not tried).
- Not it: `Lighting30Kinds=0` changes nothing there (8.29 ms).
- Every eighth frame is 1.5 to 2 ms longer looking north: the water reflection's turn (`WaterReflectionEvery=8`), 0.2 ms on average.

### Looked at, not built

- **The rays' walk over the bodies** (castRay): at most 0.27 ms, and only a part of it could go.
- **The support check of standing actors**: 0.58 ms. Asking less often is class C, it changes when an actor notices the ground is gone.
- **Fewer physics steps** (`fMaxTime` in Oblivion.ini): would halve the world step above 16.7 ms a frame, but changes how bodies fall. The
  player's setting, not touched.

## 2026-12-28, evening: the drawing in large fights on the Steam Deck

Chorrol with Better Cities and Unique Landscapes, 25 against 25, flat screen, 1280x800, alone in the harness. The main thread is busy all
the time and the graphics unit a third of it: the processor's side of the drawing is the limit.

### What the drawing consists of (**measured**, stopwatches, fightC/20261228-161127)

DrawWorld takes 10.0 of 21.5 ms in the fight and 7.1 of 11.8 ms in the calm city. More than 80 % of it is the drawing itself, spread over many
functions, none above 2 ms: PrepareGeometryForRendering 2.0 (1.1 of it PackGeometryBuffer), the faces' update 0.95 (morphs 0.33), the bones'
matrices 0.34, the shader's constants 0.39 and 0.33, the object lights 0.28 and 0.25. The scene's update before it: about 1.0, the poses 2.4.

### Built: the parts of a face are packed only when they moved (`[Route] GeometryPackSkip`, class A, on for players)

The engine packs eyes, mouth, teeth, tongue and ears at every draw, about 110 packs a frame in this fight, nine in ten times with the same
bytes. **Measured**, three runs a side: PrepareGeometryForRendering 1.71 -> 1.10 ms a frame early in the fight, 1.89 -> 1.31 late. The whole
frame does not show it (21.00 / 20.70 early, 17.52 / 17.72 late): the fights differ by more from run to run. Nothing to gain without people
in view. 0 differences in the check, faces looked at side by side: knowledge/skinned-vertex-streams.md. Since 2026-12-31 a part keeps buffers of
its own only while they pay (Reloaded E3 had it packed into them about 20,000 times a run).

### Looked at, not built or left off

- **A stream copy of OBNG's own** (OBVR has one, `FastStreamCopy`; the Deck's game runs without OBVR): worth nothing here. **Measured**, OBVR's copy
  off (two runs) / on (three): fight early 20.23 / 20.40, late 16.93 / 17.00, calm 12.38 / 12.45 ms. Runs fightCp/20261228-165101, -170217
  (off), fightC/20261228-165316, -162946, -163834 (on).
- **`HeadTurnBounds`, `NodeByName` and `DetectionCache` together**: within the noise. **Measured**, two runs a side with the sampler on, off / on:
  calm 14.05 / 13.84, early 22.79 / 22.97, late 19.97 / 18.97 ms (off: fightCp/20261228-171116, -171332; on: -170902, -171602). They stay off.
- **The occlusion culler on the flat screen** with these mods: slower in the fight by 0.6 to 1.0 ms (docs/subsystems/occlusion-cull.md).
- **Open, each small** (**measured** shares of a fight's frame, nothing tried): the reference counts' interlocked instructions 0.7 to 0.8 ms,
  the shader constants that are not the target's 0.36 to 0.39, the property lookups 0.29, the faces' morphs 0.4, the decision whether a draw
  can be instanced (OBNG's own) 0.47.
