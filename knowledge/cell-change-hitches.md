# Hitches on leaving a house and at exterior cell borders

Status: knowledge, written 2026-10-25 from OBVR (`../OBVR`,
docs/performance-spec.md section 6, harness runs
`artifacts/hand-script/perf-cell-border/20261025-140506` and
`perf-cell-walk/20261025-141402`). Nothing of this is built in OBNG.

Marks: **read** = read in a binary, **measured** = measured in the game,
**derived** = follows from the two, **unverified** = not checked.

## Setup of the measurement

- Linux, Proton, DXVK, RTX 4090, 75 Hz, OBVR's dual pass (the scene
  rendered once per eye), headless harness.
- Load order: the DLCs, Knights, OblivionWalkers, Ragdolls,
  My Voice Extender, Enhanced Grabbing, Ascension and Maskar's Oblivion
  Overhaul, plus about 20 OBSE plugins. OblivionWalkers' spawn
  replacement was off, but its frame tick and its ESP were in.
- Oblivion.ini: `bBackgroundCellLoads=1`, `uGridsToLoad=5`,
  `iPreloadSizeLimit=26214400` (read).
- OBVR's profiler recorded frame and event times; its render sampler took
  the main thread's eip and 8 stack words about every millisecond.

## What was measured

- **Leaving a house** (`player.moveto` from an interior to an exterior
  reference, which is a load like a door's):
  - The loading screen: 3.4 s of 100 to 300 ms frames.
  - Then the **first world frame takes 158.7 ms**.
  - 13 uneven frames follow (23 and 16 ms alternating, half of their time
    in SteamVR's vrclient.dll re-syncing). From 0.3 s on: 75 Hz clean.
- **Walking across an exterior cell border** (36 units a second):
  - Right at the first crossing: frames of 24 to 32 ms.
    - A third of their samples sit in ntdll under 0x00893B90, 0x008DFFB0
      and 0x008E4590, the Havok range, waiting on a lock (read from the
      stacks).
    - That this is the physics attach of the new cells is derived.
  - On the second leg into not-yet-visited cells: **one frame of
    107.8 ms**, about a second after the crossing (with background cell
    loads on).
  - Crossing the same border back and forth afterwards, with the cells
    still in memory: nothing over 32 ms.
- **The grass build** (0x004EBDA0): the first build after a load costs
  20.7 ms (`cow`) and 33.0 ms (the house exit). Each rebuild while walking
  costs 0.5 to 1.05 ms.

## Whose the long frames are

- **77 % of the 158.7 ms frame and 62 % of the 107.8 ms frame** are one
  loop in xOBSE (measured). The loop is `obse_1_2_416.dll` RVA 0x91480 to
  0x91495 (image base 0x10000000).
  - Read in the disassembly: it walks a linked list (node +0x0 data,
    +0x4 next) comparing `*data` with a 16-bit index the code just read
    from the script's byte stream.
  - deepwiki (llde/xOBSE) places this in `ScriptToken::ReadFrom`,
    obse/obse/ScriptTokens.cpp. A token that names another script's
    variable reads the variable index and looks it up with
    `ScriptEventList::GetVariable`, which walks the list.
- 50 of the capture's 58 samples in that loop fall in the single 107.8 ms
  frame. It is a burst, not a steady cost (measured).
- The engine function under it in 67 % of that frame is 0x005169A0, the
  executor of one script line (one command) (read). Corrected 2026-10-25:
  this file first said that xOBSE's `ScriptRunner::Run` hook address
  0x0051737F lies inside 0x005169A0. It does not. It lies in the next
  function, 0x00517330, the run of a whole script, which calls 0x005169A0
  at 0x0051754D (read in the disassembly; the function table has both
  starts).
- So a mod script that the engine runs when new cells or references come
  in evaluates OBSE expressions over another script's variables very many
  times (derived). Which script is **unknown**. Maskar's Oblivion
  Overhaul is the first suspect (unverified).
- OBVR's own spans in the 158.7 ms frame add up to about 18 ms. 12.5 ms of
  it is the scene pass for both eyes on a first draw, against 2.9 ms a
  pass in the steady state (measured).

## Whose script: the script clock (measured 2026-10-25 17:36)

OBVR's `[Debug] ScriptTimeTrace` times every script run through 0x00517330
(see below) and names the scripts by form ID. Harness run
`artifacts/hand-script/script-clock/20261025-173633`, same install:

- **The house exit.**
  - The first world frame took 160.4 ms in the profiler. 137.0 ms of it
    was scripts (measured); the clock's tick lies inside that frame.
  - 127.4 ms was one run of Maskar's Oblivion Overhaul's
    `MOOUpdateWorldSpacesAddNewFunctionScript`.
    - That it is MOO's: the form ID's first byte is MOO's place in the load
      order, derived from the plugins' file times. Its low 24 bits match
      MOO's SCPT record of that editor ID (read).
  - The script's source (read) builds an event map for a worldspace MOO
    has not seen yet: width x height x density / 100 iterations over
    arrays in MOO's quest script. That is where xOBSE's variable lookup
    runs.
  - The harness save predates MOO, so every run builds the map anew.
  - A second exit in the same session (run `20261025-181252`) had no MOO
    time (measured). Its 120.8 ms frame was the load itself: 105 ms in
    the harness's moveto, with the cells still in memory.
  - Whether a saved game keeps the map across a save and a load is
    unverified.
- **The border walk.** One frame had 148.4 ms of scripts in 5135 runs,
  all MOO's dynamic-dungeon ("outpost") generator functions (measured,
  names read).
- **Between the hitches**, all scripts together cost 0.10 to 0.16 ms a
  frame (measured).
- **Derived for an engine:** a mod that generates content when a place is
  first seen needs a budget across frames or a worker. The engine's
  script VM gives it neither, so one first visit costs one long frame.

## The variable lookup made an index (measured 2026-10-25 19:09-19:18)

Oblivion Frame Fixes' `FastVariableLookup` replaces xOBSE 22.13's inlined
list walk (obse_1_2_416.dll RVA 0x91479) with an index by id for long
lists. It forgets a list when the engine frees its variables (0x004FA080,
the only free found).

- **MOO's map build on the house exit:** 127.6 ms without, 30.4 ms with
  (measured, same scenario, same save).
- **The exit's longest frame:** 164.0 ms without, 75.7 ms with. Those
  75.7 ms are the first draw, not scripts (measured).
- **Correctness:** 800,001 lookups compared with the walk, 0 mismatches
  (measured).
- **So the lookup was about three quarters of MOO's cost** (derived).
  The rest is MOO's own work plus RTTI casts, about 11 % of the remaining
  frame's samples (measured). They are **not** the casts of xOBSE's
  `EventListFromForm`: a cache for exactly those (2026-10-26, 400,001 casts
  checked, 0 mismatches) changed MOO's frames by about a millisecond, inside
  the spread (measured). Who casts instead is unverified - xOBSE's command
  handlers cast their arguments at 523 sites.
- **The engine's own variable walk** (0x004FA110, a one-entry cache that
  xOBSE switches off, then a list walk): 14 of 57 samples of a 65 ms MOO
  outpost frame (measured once, 2026-10-25); the engine's command path
  calls it, xOBSE's index does not cover it.
- **Derived for an engine:** resolve a cross-script variable to a slot once
  when the script loads, and never cast or search per token. Then the 30 ms
  would shrink further, to the arithmetic MOO actually asks for.

## How the engine runs a script (read in Oblivion.exe 1.2.0.416, 2026-10-25)

- **The run of a script: 0x00517330.**
  - A thiscall on a ScriptRunner (0xA4 bytes) with eight arguments and
    `ret 20h`. In order:
    - the Script,
    - the reference it runs on,
    - the event list,
    - the containing reference,
    - a byte, two more bytes and a float, which only an effect script uses.
  - Its only callers, 0x005178FA and 0x0051793C, are in 0x00517810.
    0x00517810 takes the cached runner at 0x00B36208. While that runner is
    busy, it allocates a new one, so scripts nest: a script that makes
    another script run holds the inner run inside its own.
  - Script::Execute (0x004FBE00) and three calls at 0x004F9F20..0x004F9F82
    all reach 0x00517330 this way (read; the callers found by a call-target
    scan of the whole .text).
- **The Script record** (xOBSE Script.h, matching the disassembly):
  - +0x0C: the form ID.
  - +0x20: the data length.
  - +0x28: the type (0 object, 1 quest, 0x100 magic effect).
  - +0x30: the compiled data.
  - +0x34: a float, see the next item.
  - +0x38: the quest delay counter, which Script::Execute decrements by the
    frame's seconds.
- **A built-in script timer.**
  - When 0x005792E0 returns true, the run reads QueryPerformanceCounter
    before and after and adds the seconds to Script+0x34. 0x005792E0
    returns a byte at +0x50 of an object it gets from 0x00582160; that
    object is unidentified.
  - So the engine had per-script timing; it gives only a sum per script
    (read; what switches the byte on is unverified).
- **The line executor: 0x005169A0.** The run calls it once per command.
  xOBSE patches its prologue at 0x005169AE to keep the running Script for
  its error messages (xOBSE Hooks_Script.cpp, `kReturnCmdHook`).

## What a modern engine does instead (derived; not sourced from an engine)

- **Resolve script variables once.** A compiled script should turn a
  reference to another script's variable into a slot or pointer when it
  is compiled or loaded, not look it up by index through a linked list
  every time the token is read. At the least, the engine needs an indexed
  variable table (an array or a hash) per event list.
- **Budget script work on streaming events.** A cell-attach hook that runs
  heavy scripts should spread the work across frames, or run it off the
  main thread with the results applied later, and never inside the frame
  that first shows the new cells.
- **Measure per script.** A script profiler that shows the time per script
  and per block is what is missing here. OBVR's spec proposes one as an
  opt-in detour on the script runner.

## The flight round the Imperial City: what the long frames are (2026-12-09, measured)

The scenario is `tools/hand-scripts/obng-profile-ic-flight.txt` (OblivionPerfFix's benchmark route, 2 220 units a
second, written by `tools/release/make-flight-script.py`), as played, VR single pass at 90 Hz on Linux; a stutter is
a frame of 33.3 ms or more between the marks `flight` and `leg-5` (`artifacts/release/flight-profile/count.py`).
Without OBNG 106 / 110 stutters and one frame of 870 ms, with OBNG.dll e026e7f6 6 / 5 and 56 ms.

Tools new or first used together here:
- `[Probe] HitchWatch=<ms>` (HangWatch.cpp): a thread reads the main thread's place every millisecond once a step
  is longer than that; only the long steps are touched. `tools/release/hitches.py` (there since 2026-12-15) and
  `artifacts/release/flight-profile/hitch-raw.py` name the addresses (the stack's words are a scan: the instruction pointer and the nearest words
  are the evidence).
- `[Timed]` with `SpikeName=frame:UpdateStep` and the list in `artifacts/release/flight-profile/timed-args.sh`
  (`spikes.py` reads it), `[Probe] SlowCalls`, `[Probe] LockCalls`.

What the frames of 26 ms or more held (runs `obng-profile-ic-flight/20261209-090111` ... `-095909`; the times are
seconds after `flight`, the same places in every run):

| at | what | ms |
|---|---|---|
| 22.1 s | the grid's move at the harbour: 114 sounds spawned (59 WAV buffers made), nine cells attached, then a long draw | the move 26 - 45, of it the sounds 13 - 31; the draw 14 - 27 |
| 21.4 - 21.6 s | OBNG's own log: every line opened, wrote and closed the file; a summary's lines on the main thread | frames of 22 - 33 |
| 19.1 s, 5.8 s | `Lights\Torch02.NIF` loaded on the main thread by BipedAnim::AttachBipedTorch (caller 0x0047A41A), most of it the loader's pause | 12 - 33 |
| 20.7 s, 46 - 48 s | a model's copy (NiObject::CreateDeepCopy) waiting for NiStream's cleanup lock 0x00B3FC00, which the loader holds in NiSourceTexture::PostLinkObject around a texture's read and making | 19 - 38 |
| 52.5 s | a message box opens: three `Menus\GenericBackground` textures made on the main thread (TileImage, caller 0x00591481) | 14 - 17 |
| 1.8 s | a folder's listing through the archives (FileFinder, BSFile reads under Archive::GetFileString) | about 25 |
| 70 - 82 s | one cell's models attached: AttachModels 15 - 21 ms in 5 calls | 15 - 21 |
| 88.7 s | TESObjectCELL::UnLoadAllTempData | 20 |
| many | RenderFrame alone 20 - 37 ms (new geometry packed, the device's calls; NiDX9Renderer::ReservePrepackedBufferSpace waits up to 27 ms for its lock) | 20 - 37 |

Locks, the whole run, all threads ([Probe] LockCalls, run `-093639`): the heap 0x00B32B80 943 204 waits, 260 ms in
all, the longest 1.6 ms; the renderer's precache lock 1 444 waits, 258 ms, the longest 5.7; NiStream's cleanup lock
124 waits, 106 ms, the longest 30.7; ReservePrepackedBufferSpace's 9 waits, 54 ms, the longest 23.8; the archives'
(ArchiveFile::ReadFromArchive against a read on the other thread) 5 waits, 56 ms, the longest 15.9;
TESSaveLoadGame::UnloadForm against LoadForm 4 waits, 24 ms, the longest 18.2.

Built and on for players (OBNG.dll 2fb486df):
- The log's file stays open (Plugin.cpp): one write a line.
- `[Route] WavFill=2`: the reader's copy window by window - 1 880 buffers, 304 MiB, 16.5 ms in all (the longest
  0.12 ms); the reader's 29.1 ms for 59 sounds became 12.6 ms (what is left is DirectSound making each buffer).
- `[Route] StreamCleanupNoWait=2`: 4 485 of 6 119 RemoveAllObjects had nothing to remove, 3 825 of 5 902 textures
  linked had their renderer data; on the main thread 15 - 20 streams a flight found the lock held and let go of
  their objects a frame later. With it the lock's longest wait on the main thread is the link of a texture that is
  not made yet (kept for a later frame when the lock is held).
- `[Route] SoundBufferShare=2` (built, off for players): 1 894 of 2 040 WAV sounds as duplicates of a kept buffer,
  300 MiB not copied; the harbour's frame did not get shorter (SpawnSoundReference 10.5 - 16 ms for 114 sounds is
  not the reader), and nobody has listened to it.

**The count did not move**: two flights with all of it on, 8 and 6 stutters (44 and 56 ms the longest), against 6
and 5 before - the frames that are left hold several of the rows above at once, and a run differs from the next by
two or three. What would move it (not built): the grid's move spread over frames (the attach of five to nine cells
is 10 - 17 ms by itself, the sounds on top), the first draw of new cells (20 - 37 ms in RenderFrame), a main-thread
model load that does not pause the loader.

**The address space is at its end in this flight** (measured, `Probe.Memory=1` and /proc/<pid>/smaps, run
`-091552`): 1 630 MB at the flight's start, 3 665 MB after 60 s (89 - 90 %); at 72 s 3 993 MB were mapped - the
NVIDIA driver's mappings 1 326 MB, anonymous memory 1 713 MB, modules 598 MB. One flight of thirteen with OBNG ended
in an access violation inside DXVK's d3d9 with 3.64 GiB used (`-090757`, a staging buffer); a silent end the day
before is probably the same. Not compared with the game without OBNG.

**Whose the address space is (2026-12-09, measured at the mark `flight` of a short run,
`artifacts/release/flight-profile/mem-bisect.sh` and `mem-read.py`; MB mapped, of them the NVIDIA driver's
mappings):** all of OBNG 3 592 (1 019); without `[Route] BodyTexturePreload` and `BodyTexturePremake` 2 957 (383);
without DrawInstancing 3 595, without OcclusionCull 3 594, OBNG with two passes instead of the single pass 3 596 -
none of the three is it; without OBNG 2 943 (375); flat with OBNG 3 588 (993), flat without 2 899 (325). So the 640 MB
are the body textures the preload holds (216 textures; on Linux the NVIDIA driver maps device memory into the 32-bit
process - whether Windows counts them the same way is not measured). `BodyTexturePreload=3` holds 56 of them
(BodyTexturePreloadLogic.h, HoldsOf): 3 338 - 3 353 MB at the start, 3 813 - 3 880 after 72 s of the flight against
4 017, and 3 440 without OBNG. Without any preload the flight has 17 / 19 stutters and the main thread loads
`Foot*_n.dds` 5 to 35 ms a time - `Characters\Khajiit\Female\FootFemale_n.dds` 790 - 810 ms every time, which is the
870 ms frame of the game without OBNG.

## The flight round the Imperial City, the afternoon of 2026-12-09: the single causes taken one by one (measured)

Runs `artifacts/shadow/obng-profile-ic-flight/20261209-12*` ... `-14*`, as the morning's (VR stand-in at 90 Hz, the
Windows mod list of 100 plugins without Oblivion Walkers, 90 s between the marks `flight` and `leg-5`, a stutter = a
frame of 33.3 ms or more). `artifacts/release/flight-profile/` has the scripts (`count.py`, `spikes.py`,
`hitches.py`, `render-spikes.py`).

**What a stutter is made of** ([Probe] HitchWatch with HitchWatchFrom=1, run `-141304`): the step runs the update,
then waits for the headset's next beat (the stand-in's wait, up to 11 ms), then draws. So a frame from beat to beat
is the draw of one step and the update of the next, rounded up to whole beats of 11.1 ms: 33.3 ms as soon as the
two are over 22.2 ms together. The draw is 7 - 9 ms in the flight, so an update over about 14 ms is a stutter.
`frame:RenderFrame` in the [Timed] lines holds the wait - "RenderFrame 13 - 21 ms" in the morning's table was
mostly the wait, not a long draw.

**How to see a long step's first milliseconds**: `[Probe] HitchWatch=26` with `HitchWatchFrom=1` reads the main
thread every millisecond of every step and writes the steps of 26 ms or more. Without `HitchWatchFrom` only the end
of a long step is seen (the samples begin at the threshold), which had hidden the causes below.

**Other work on the machine counts**: a flight beside another session's build, encode or renderer has several times
the stutters (22 with ffmpeg and a compiler, 15 with a compiler, 51 with Godot, against 1 - 3 quiet).
`tools/foreign-load.py <run>` names such processes from the run's machine-load.txt; a disturbed flight is not
counted. The harness's own picture at every mark (gamescope's screenshot and ImageMagick) falls into the flight at
the four leg marks; a stutter at 18.5 s (half a second after the first) in four flights is probably it (derived).

| at | cause (measured) | what was built | after it |
|---|---|---|---|
| 19.1 s, 5.8 s and others | a torch's, weapon's or shield's model loaded on the main thread at an equip (ModelLoader::LoadFile 0x00439EB0 from BipedAnim: `Lights\Torch02.NIF` 12 - 56 ms, shields and swords 2 - 18 ms) | `[Route] EquipModelKeep=2`: the model kept after its first load in play, the list of them (OBNG-models.txt) loaded at the next start | 11 models learned in five flights, loaded at the start in 35 ms; none loaded in flight after |
| 52.5 s | the session's first message box: three `Menus\GenericBackground\*.dds` made on the main thread, 14.5 ms in one frame | `[Route] MenuTextureKeep=2`: the same for a tile's texture (OBNG-menu-textures.txt) | made at the start in 15 ms; the frame gone |
| 20.6 s, 3.5 s, 48 s | a model's copy at its load's end: NiStream::LoadStream enters the cleanup lock 0x00B3FC00 itself at 0x0071461D (FreeLoadData written out) and waits for the loader's texture read, 18 - 34 ms | `[Route] StreamCleanupNoWait`: that enter passed too (the objects let go of a frame later) | 575 load ends a flight, 79 found the lock held and did not wait |
| 22.1 s | the grid's move at the harbour starts over a hundred loop sounds in its frame | `[Route] SoundAttachSpread=2`: a frame's TESObjectREFR::AttachSound calls beyond a millisecond run on the next frames (and the sound reference's spawn in TES::AttachModel) | 8 000 - 10 000 calls a flight kept, at most 2 565 waiting; the move 26 - 45 -> 15 ms |
| 19.0 s, 27.7 s | the grid's move pauses the IO manager and waits for the loader's running task: the move 20 - 35 ms with an attach of 3 - 9 | `[Route] GridMovePauseAhead=2`: a helper thread makes the pause while the game runs on with the position from before the crossing; only when the loader is in a task | 2 of 55 moves a flight held, one frame each, none waited; the stutter at 27.7 s in 5 of 5 flights without, 0 of 3 with |
| 50 s, 70 s, 1.8 s | a folder's listing: Archive::GetFileString reads each file's name from the archive's file a byte a read, 12 ms in a frame (an actor's `*.kf` at its 3D, a sound folder's variants) | `[Route] ArchiveNamesKeep=2`: the game's own setting iRetainFilenameStringTable made 2 for the cleanup after the start, so the 39 archives keep their names (7 MB) | two flights without the frames |
| every move | the distant trees' cell removal 0x007B3A40 walks every tree kind's key list for each leaving cell, 115 or 204 calls, 1.6 - 3.6 ms | `[Route] TreeLodKeyIndex` (see the next lines) | |
| 26.8 s, every 3.7 s smaller | Maskar's Oblivion Overhaul: MOOScript -> MOOUpdateCellsFunctionScript -> MOOUpdateCellsExteriorFunctionScript -> MOOInitContainersDynamicExteriorFunctionScript, 10.8 - 13.9 ms in one frame at 26.8 s (the new cells' containers), 2 - 8 ms every 3.7 s ([Probe] ScriptRuns=2) - OBSE's interpreter | nothing: the mod's own work | |

Quiet flights with EquipModelKeep, MenuTextureKeep, SoundAttachSpread, GridMovePauseAhead and the lock's fourth
site: 3, 3, 2, 2, 1, 2 stutters, the longest frame 33.3 ms (the morning's build 5 - 8 and 44 ms, the game alone 106
- 110 and 870 ms). The frame at 22.1 s (the harbour's grid move) is in every flight: its update is about 17 ms
(grass 1.3, the far grid's shift with the tree removal 2.6, the cells' attach with Havok's batch add, the HUD) against
the 14 it may take.

Tried and not kept: every grid move held a frame (GridMovePauseAhead's first form): 9 / 5 / 4 stutters, but two of
those flights were disturbed - not a finding either way.

One flight of about 45 ended in an access violation in TESObjectLAND::GetNormal (0x004C1ED7, a garbage normals
pointer right after a cell change; run `-122047`, the flight that learned the first models) - not seen again, not
attributed.

### Later the same afternoon (2026-12-09, measured)

- **The update part of a step** is `frame:UpdateStep` less `frame:RenderFrame` in the [Timed] spike lines (the wait
  is in RenderFrame); `artifacts/release/flight-profile/update-spikes.py` lists the steps by it. [Timed] counts what
  runs between two steps (a step hook's work) into the next step's line.
- **The harbour's move at 22.1 s**: update 15.3 - 16.1 ms - TES::GridArrayLoad 11.6 - 12.2 (the cells' AttachToWorld
  6.6 - 7.6 for nine cells, AttachModels 2.4 - 2.7, UpdateRefs3D 1.7 - 1.9), UpdateDistant3DForWorld 1.5, and 10 - 11
  sound spawns of 2.6 - 3.8 ms that were SoundAttachSpread's own kept attaches of the move before, run at the step's
  start. Since then the kept ones stand still while a move is near (GridMovePauseLogic.h, Near; at most 45 frames):
  the frame at 22.1 s is a stutter in 3 of 6 flights instead of 6 of 6, and one quiet flight had none at all (run
  `-155828`, the longest frame 22.2 ms). TES::AttachModel's three loop sound spawns (activator, door, light) are
  kept as an AttachSound too. The longest time from the first kept attach to an empty row: 127 - 182 ms.
- **`[Route] TreeLodKeyIndex`**: check mode 20 027 removals, 0 mismatches, 17 585 of them (88 %) of a cell without
  distant trees; 11 582 keys added. On: the walk left out for those.
- **`[Route] ArchiveNamesKeep`**: 39 of 39 archives keep their names; the 12 ms listings at 50 s and 70 s gone.
- **The scripts** ([Timed] ScriptRunner::Run 0x00517330, [Probe] ScriptRuns): TES::RunScripts 11.4 - 12.1 ms at
  26.8 s in every flight, 18.6 - 20.8 ms at 19.0 s, 42.1 s or 62.2 s in some - Maskar's Oblivion Overhaul's MOOScript
  and what it calls. 197 samples inside scripts: xOBSE 40 %, the game's interpreter 27 %, the C runtime 18 % (one
  place, obse_1_2_416.dll+6487B, calls a string function at ucrtbase.dll+4C9B0 that goes on into kernel32), the
  heap the rest. xOBSE's VirtualProtect calls are not it (Oblivion Frame Fixes answers them; 1.5 us each when asked).
- **A plugin was never left out of a run**: `tools/run-with-windows-mods.py` took an `OBNG_WITHOUT_PLUGINS` name out
  of the order only; a plugin the Linux game's own Plugins.txt has too (Basic Primary Needs, Maskar's Oblivion
  Overhaul) stayed in the list and was loaded. Fixed in two steps the same day (be7cc31 and the commit after). Every
  flight before 15:25 had Basic Primary Needs loaded at the order's end. The runs "as played" load the Windows
  list's 101 plugins and the 8 that only the Linux list has - 109, not 101.
- **A crash, twice at the same place** (runs `-150443`, `-153004`; both after the mark leg-5): access violation in
  TESObjectCELL::RunScripts 0x004CB8C0 at the call of Get3D (return address 0x004CB90C) on a reference of the cell
  00006051 (Wilderness, Oblivion.esm) whose memory was freed - its first word a heap address near itself. The
  function reads the next list node before it runs the current reference's script (0x004CB8F7), so a script that
  takes the next reference out of the cell's list leaves the walk on a freed node (read; that this is what
  happened is not shown). Twelve further flights, six of them with SoundAttachSpread off, had no crash. A fix
  belongs in the Engine Crash Fixes plugin (Nadi, 2026-12-09), with a probe first as that project does it.

### The evening of 2026-12-09: the flight without Maskar's Oblivion Overhaul, the save game lock, the scripts' list (measured)

Build `artifacts/release/flight-profile/OBNG-near.dll` and later `-holder` / `-flush`, `Route.ArchiveNamesKeep=2
Route.TreeLodKeyIndex=2`, the save `OBVRHarnessMOO`, VR 90 Hz; "without MOO" is
`OBNG_WITHOUT_PLUGINS="Maskar's Oblivion Overhaul.esp"` after the tool's fix (no MOO script runs in those flights:
`[Probe] ScriptRuns=8` writes none between the marks).

- **With and without MOO** (runs `-164137` `-164528` `-164919` with, `-165310` `-165659` `-170049` without, all
  quiet): 2, 3 and 4 stutters with (22.1 s in 3 of 3, 26.8 s in 3 of 3 - MOOScript 64000ED4 and what it calls, 13 -
  14 ms in one frame -, 46.2 s a MOO script on a dynamic reference, 16.6 ms); 1, 2 and 1 without (18.5 s twice,
  46.5 s, 88.9 s). No frame of 50 ms or more in the six.
- **18.5 s is the harness's**: the frame half a second after the mark leg-1 has a render part of 20 - 22 ms
  (the update 1.3 - 2.4) - the mark's eye picture. The script without the leg marks
  (`tools/hand-scripts/obng-profile-ic-flight-quiet.txt`, runs `obng-profile-ic-flight-quiet/20261209-170927`
  `-171707` `-172448`) has no stutter there in 3 of 3; two of them have none at all (the longest frame 22.2 ms; Steam's
  fossilize_replay ran beside those two for four samples at the run's start).
- **The harbour at 22.1 s is two frames**: the move's own (update 11.5 - 12.3 ms, then the first draw of the nine
  cells, render 12.2 - 13.7 ms instead of 6) and the one after it (update 7.2 - 11.6 ms). It is a stutter when the
  second frame's update is long too (run `-172057`: 12.2 + 11.6); without MOO in 4 of 17 flights.
- **88.9 s is a wait for the save game lock** (runs `-172957` `-173348`, `[Probe] HitchWatch=24 HitchWatchFrom=1`; then
  `-174214` `-174605` `-174957` with the holder's place written, HangWatch.cpp): the main thread unloads a cell
  (TESDataHandler::UnloadCell 0x00447BA0 from the buffer's eviction; TESObjectCELL::ChangeProcessLevel 0x004CB010
  and TESObjectCELL::UnLoadAllTempData 0x004D1570) and stands 15 - 20 ms in RtlpWaitForCriticalSection, entered from
  TESSaveLoadGame::UnloadForm 0x00463A90 at 0x00463B66 - `TESSaveLoadGame::SaveGameCriticalSection` 0x00B33B80
  (read: `mov ecx,0xB33B80; call 0x401020`, BSCriticalSection::Enter, which is EnterCriticalSection on the object
  itself; tes4decomp names the lock). In 12 of 12 samples of that wait the lock's holder, another thread, stood in
  NtFlushBuffersFile under kernelbase's FlushFileBuffers called from `Modern Engine Fixes.dll`+0x121D: that plugin
  (version 29) writes "leaving ... save count unclamped because no tracked range exists" lines to its log from the
  game's save paths and has the file written through each time. Measured with `[Route] PluginFlushSkip=1` (runs
  `-180130` `-180910`): 17 flushes a flight, 90.8 and 93.5 ms in all, the longest 6.4 and 6.7 ms - several in a row
  under one hold of the lock. OBVR's own log flushes on the main thread too (two samples, OBVR.dll+0x20987A; for
  OBVR to pick up - not changed from here).
- **`[Route] PluginFlushSkip=2`** (src/engine/io/ImportSlotLogic.h, plugin/src/PluginFlushSkip.cpp): at the first
  update step the import of kernel32's FlushFileBuffers of every module in `...\obse\plugins\` is pointed at a
  function that returns success - 21 of the 31 plugins here import it. Runs `-175740` `-180520` `-181300`: 17
  flushes answered a flight, one of them on the main thread; no stutter at 88.9 s in 3 of 3 (without the route in
  6 of 14 flights without MOO). Two of the three flights and one of the two measuring ones have no stutter at all
  with the leg marks' script.
- **Other frames of the cell buffer's eviction** (runs `-173348` at 23.0 s, `-173739` at 81.5 s): actors' Set3D(null)
  from CellEvictSplit's step and the game's unload - animations and controller sequences freed block by block
  (NiControllerSequence's interp array, NiTransformInterpolator), the shadow lights' geometry lists.
- **Frames of 56 and 78 ms** (an update of 46 - 70 ms, the render 3 - 5) in 9 of 37 flights since 15:33, none in the
  17 between 14:08 and 15:30 (run `-140412` has a burst of long renders at 12 s, another kind): at 88.9, 45.2, 46.2, 62.1, 62.1, 8.7, 88.9, 62.2 and 67.4 s. The one caught by the hitch watch (run
  `-174214`, 62.2 s, with MOO): 33 ms of MOO's script, then PlaceAtMe 0x005152AE -> TESDataHandler::
  CreateReferenceAtLocation -> TESObjectCELL::AddReference 0x004D3685 -> ObjectThreadLock::LockEnter 0x00496EA0
  asleep in SleepManager::RequestSleep for 9 ms and more - the cell's object lock held by another thread. The one
  without MOO (run `-175740`, 67.4 s, update 64.7 ms) is not caught yet.
- **The crash in the cell's script walk**: fixed in Engine Crash Fixes (`[Fixes] CellScriptWalk`, that repository's
  src/fixes/CellScriptWalkLogic.h). OBNG's own walk (`[Route] CellScripts`, off) reads the next node before the
  visit as the game does and has the same hazard - to be given the same check before it is turned on. In three
  flights with MOO the fix saw 4 - 10 changes of a cell's list under the walk a flight, all of the harmless kind (a
  reference put in at the head while the walk stands on it; once in the cell 00006051 of the two crashes), and in
  one flight without MOO a reference whose script took it out of its own cell (cell 00006511, FF000F46). No crash
  in 13 flights with the fix. That a script's removal caused the two crashes stays derived.
- **The flight with the build as deployed** (OBNG.dll da33b644, Engine Crash Fixes ace040ec, the quiet script,
  without Basic Primary Needs - the tool really leaves it out now; runs `obng-profile-ic-flight-quiet/20261209-183846`
  `-184625` `-185403` with MOO, `-184236` `-185015` without, the release block's `-190349` with): 0, 2, 0 and 3
  stutters with MOO, 0 and 0 without. Without OBNG (run `obng-profile-ic-flight-quiet-alone/20261209-185952`): 124,
  the longest frame 867 ms. MOO's script at 26.8 s still takes 14 - 16 ms of update; with a draw of 6 ms the frame
  stays under 22.2 ms unless a probe is on ([Probe] ScriptRuns and HitchWatchFrom=1 make it a stutter in 6 of 6).
- **The frames of 56 - 78 ms are MOO's scripts** (run `-194028`, 62.1 s, [Probe] HitchWatchAll=34 - every thread's
  place when a step is that old, HangWatch.cpp): MOOScript 63000ED4's chain ran 55.8 ms in the one frame (6350B1E0
  54.4 ms, 6350A417 31.6 ms); the other threads idle. Basic Primary Needs is not it (run `-184625` has one without
  that plugin). Where script time goes inside the flight's window (87 samples in six flights): xOBSE's own code
  32 %, ntdll 25 % (the heap, SRW locks, waits), the game's script code 13 %, ucrtbase 10 %, the game's
  dynamic_cast 6 % - no single place to take out.
- **18.5 s is not the harness's picture only**: the quiet script has it too (runs `-190349`, `-193636`; render 20 ms,
  update 2.4). The sample of run `obng-profile-ic-flight/20261209-172957`: the main thread 8.5 ms inside one call
  of winevulkan.dll from DXVK's D3D9 while the first skinned geometry is packed and drawn
  (NiDX9Renderer::PackSkinnedGeometryBuffer on the stack), then asleep in DXVK on an address. The graphics layer's;
  not looked into further.
- **For Oblivion Frame Fixes** (not changed from here): its FastCodeProtect answered 196 of xOBSE's VirtualProtect
  calls in a flight's session (its log), while the hitch watch's samples of the save's load stand in
  NtProtectVirtualMemory under OblivionFrameFixes.dll+0x26D6 135 times in six loads (the bytes at 0x00585C90 -
  0x00585C92, MenuConsole::PrintLine). Derived, not checked: its cache holds 32 pages (ProtectLogic.h kPages) and
  xOBSE's patches at the start fill it, so the page 0x00585000 is never held.
- **Where the late beats come from** (2026-12-09 night; runs `obng-profile-ic-flight-quiet/20261209-195545` with
  [Timed], `obng-profile-ic-flight/20261209-172957` `-173348` `-173739` with the hitch watch,
  `artifacts/release/flight-profile/late-profile.py`): a flight has 56 - 106 frames of 22.2 ms (one beat missed),
  and only about 10 of its 53 grid moves make a step of 19 ms or more (TES::GridArrayLoad 5.5 ms at the median of
  those, 7.8 at the harbour: GridCellArray::AttachToWorld 3.5, AttachModels 2.1, UpdateDistant3DForWorld 1.5). Of
  the late frames a third to a half have an update under 8 ms and a draw under 8 ms - a normal frame is about 3 +
  6 ms of 11.1, so 2 ms more of anything misses the beat. The update samples of the steps of 24 - 32 ms (383 in
  three flights without MOO): the grid's load 21 %, the grass 14 % (TallGrassShaderProperty::ContainsChunk
  0x007C2EC0, a walk of a grass kind's chunk list, 9 % alone), UpdateCurrentGridCell's rest 10 %, scene graph
  updates about 15 %, the rest in pieces of 3 % and less. Under the grid's load (104 samples in nine flights):
  RemoveCachedTerrainChunk 0x007B3A40 34 (the cells that do have distant trees - TreeLodKeyIndex leaves out the
  others), AttachModels' world bound merges 51, the land root's property updates 2.
- **Spreading the grid's attach over frames was read and dropped** (tes4decomp TES.cpp:3348 - :3420, GridDistant.cpp:383,
  TESTerrainLODManager.cpp:381): the game has no path that attaches a grid cell later - unfinished background
  tasks are cancelled and the cell read on the main thread; the state 5 ("attaching") lives only between
  GridArrayLoad's two loops. UpdateDistant3DForWorld unloads the distant objects of every slot inside the loaded
  square before any cell is attached, and the LOD land is clipped by one rectangle for the whole grid, so cells
  attached late would stand in a hole. Havok's adds are spread already (iEntityBatchAddRate 100 a frame). For a
  quarter of the late steps' update time it is not worth that.
- **`[Route] LightAttachSpread=2`** (src/engine/world/LightAttachSpreadLogic.h, class B): TESObjectCELL::AttachToWorld's
  call of AttachLights kept and run from the second frame after it on. Runs `-200520` `-201259` on against
  `-200910` `-201648` off, [Timed]: the heaviest move TES::GridArrayLoad 7.0 and 6.5 ms against 8.1 and 8.0,
  GridCellArray::AttachToWorld 2.3 and 2.2 against 3.7 and 3.4; the second heaviest 6.7 against 7.3 - 7.5; the other
  moves the same. 364 cells kept a flight, none detached or gone before its turn, the longest cell's lights 0.17
  ms. No stutter in the four flights either way; one flight with MOO without a crash (its stutter MOO's script at
  62.1 s, 56 ms).

### 2026-12-10: what Maskar's Oblivion Overhaul's long scripts are, and where their time goes

MOO's SCPT sources read from the plugin (1899 scripts; the script clock's form IDs are `63` + the local ID with this
load order).

- **The chain at 26.9 s, 12 - 16 ms, in every flight** (read): MOOScript 000ED4 -> MOOUpdateCellsFunctionScript
  1699C5 -> MOOUpdateCellsExteriorFunctionScript 7566D6 -> MOOInitContainersDynamicExteriorFunctionScript 6B62D3. It
  walks every container of the loaded cells (GetFirstRef 23 1), skips one that holds `MOOTokenContainerLoot`, and
  for each other adds the token and its loot through about eight nested user functions. Once for each container; the
  flight meets it every time because it starts from the same save (derived). `MOO.ini_loot_dynamic` chooses this
  loop.
- **The frames of 30 - 78 ms** (read): MOOOutpostCreateFunctionScript 50B1E0 and under it
  MOOOutpostExecuteTunnelDiggersFunctionScript 50A417 - the mod builds a whole dungeon ("outpost") in one script
  run: the cell, its layout tile by tile, doors, contents. Called from
  MOOPlaceWorldSpaceReplaceRockWithDungeonFunctionScript 4DE04A (a rock near the player is disabled and replaced),
  from MOOEventDungeonRockFunctionScript. Once for each dungeon, at random: 3 of about 10 flights on 2026-12-09, 0
  of 12 on 2026-12-10.
- **Where the time goes** (measured: the hitch watch's samples inside MOOScript's slow runs, flights of 2026-12-09;
  `obse+XXXX` a call target in obse_1_2_416.dll):
  - All chains, 105 samples: Oblivion.exe 33 %, xOBSE 30 %, ntdll 24 %, ucrtbase 10 %. The leaves are spread:
    ScriptRunner::EvaluateLine 6 %, CExpression::GetNextToken 4 %, ScriptLocals::GetVariable 4 %, nothing else
    above 4 %. 11 of the 25 ntdll samples come through xOBSE's `operator new` / `delete` (obse+A21B1, +A21BF).
  - The outpost chains alone (chains of 25 ms and more, 25 samples, and the hitch of run `-174214`, 27 samples):
    ScriptLocals::GetVariable 0x004FA110 on top in 13 of 52 - the engine's walk of the quest script's variable
    list, called from Script::GetValue 0x004FAE1F. The same share as on 2026-10-25 (14 of 57).
  - In run `-174214` six samples in a row (10 ms) sit in ObjectThreadLock::LockEnter under
    TESObjectCELL::AddReference from PlaceAtMe: the cell's lock held by another thread. Seen in that one hitch only.
- **The engine's walk timed** (Oblivion Frame Fixes' `[Diagnostics] EngineVariableTrace`, run
  `obng-profile-ic-flight-quiet/20261210-071023`): in MOO's small periodic runs 0.3 ms of 1.2 - 1.9 ms (187 - 270
  lookups of MOO's list, the walk 2573 entries long), in the larger bursts 2 - 8 % (0.5 of 31 ms, 2.8 of 152 ms).
  1.65 million lookups in the session.
- **Oblivion Frame Fixes 07ebcc5, `[Main] FastEngineVariableLookup`**: 0x004FA110 answered from the index that
  already answers xOBSE's walk. Class A. Check flight `-071416`: 5.2 million lookups, 3.86 million of them the
  engine's own, 0 mismatches. Flights off / on / off / on (`-071810` `-072202` `-072555` `-072947`): the chain at
  26.9 s 12.0, 11.8, 11.9, 12.2 ms - no change; MOOScript's runs of 2 ms and more 78.3, 74.6, 84.8, 77.5 ms in all;
  1, 1, 1, 0 stutters. No outpost in these flights: the gain there is not measured (derived: about a quarter).
- **Not found**: a way to make MOO build an outpost on demand. `call
  MOOPlaceWorldSpaceReplaceRockWithDungeonFunctionScript playerref` typed into the console (run
  `ff-moo-outpost/20261210-073503`) ran no script of 2 ms or more; whether the console takes `call` is unverified.
- **For the probe** (measured, runs `obng-profile-ic-flight-quiet/20261210-0625..0644`): `[Probe] HitchWatch` below
  the frame's length (9 against 11.1 ms) writes its 400 steps before the flight begins; with
  `HitchWatchFrom=1` and `ScriptRuns=2` the chain at 26.9 s becomes a stutter of 33 ms in five flights of six.
- **Nadi's Windows session of 2026-12-09 night** (read, EngineCrashFixes.log of the Windows game): `CellScriptWalk`
  caught two cases of a reference's script taking it out of its cell's list (FF000F68 in cell 000008FE, FF000F80
  in 0000F32C); the session ended without a crash.


### 2026-12-10, later: a frame of 56 - 69 ms at 11.8 s is a texture made on the main thread behind the loader

- **Caught** (run `obng-profile-ic-flight-quiet/20261210-100207`, [Probe] HitchWatch=25 with HitchWatchFrom=1; the
  flight ran beside Steam's shader processing, the place does not depend on it): a step of 68.7 ms. From +2.7 to
  +38.9 ms the main thread waits in BSTaskManager::Pause 0x0043231A, called by IOManager::Pause 0x00432865 from
  TES::CreateTextureImage 0x00442972, called from MagicShaderHitEffect::Init 0x006A1A07 - a texture missing in the
  palette is made on the calling thread, and the loader is paused for it. The loader's thread held OBNG's FaceGen
  load, its head synthesis and its body texture work the whole time: the pause waits for the running task's end.
  The same frame, 55.6 ms at 11.8 s, in a flight without a probe (`-091354`). 2 of about 10 countable flights that
  day. Likely the frame of 78 ms without MOO that was not caught on 2026-12-09 (derived).
- **`[Route] MenuTextureKeepPlay`** (with MenuTextureKeep=2; on unless set 0): an entry detour on
  TES::CreateTextureImage; a texture the main thread makes in play in 2 ms or more gets a reference and a line in
  `OBNG-textures.txt`, and the list is made at the session's first step. Class B. Flights `-102553` `-102946`
  `-103339`: `Textures\Magic\frostVapors.dds` (4.3 ms) and `Data\Textures\Trees\CanopyShadow.dds` (2.0 ms) learned
  in the first, both made at the start of the next two in 1.3 ms; no crash. The frame at 11.8 s did not come in
  these three, so that it is gone is derived, not seen.
- **The wait itself is OBNG's side too**: the head work OBNG puts on the loader's thread takes 15 - 40 ms a task,
  and every pause of the loader (a model or texture miss, an animation's set up, the grid's move) waits for the
  running one. The grid's move has its helper (GridMovePauseAhead); the others do not.
- **Steam's shader processing** (`fossilize_replay`, four threads at 95 %) ran from 09:20 to about 10:17 beside
  every run: the flights `-092138` to `-100954` and the release block's film-flight and film-harbour steps of that
  time are not to be counted (tools/foreign-load.py names it).
- **The script spread** (docs/subsystems/script-spread.md): two crashes in fourteen flights, no stutter fewer in
  three clean pairs; not possible from outside xOBSE.

### 2026-12-10: the grass's chunk search kept (`[Route] GrassChunkIndex`, class A, on for players)

TallGrassShaderProperty::ContainsChunk 0x007C2EC0 answered from a memo of the game's own answers, forgotten for a
seed when AddGrass 0x007C4F50 or RemoveFromTerrainChunk 0x007C3980 runs with it and altogether when RemoveFromCell
0x007C3AB0, RemoveAllGrass 0x007C4CE0 or a kind's destructor 0x007C3850 runs (src/engine/render/
GrassChunkIndexLogic.h). Verify flight `obng-profile-ic-flight-quiet/20261210-111200`: 3,163,408 asked, 56.4 % kept
answers, each compared with the game's, 0 mismatches; a chunk forgotten 18,738 times, everything 8 times. Frames of
20 ms or more in 90 s, off / on / off / on (`-111555` `-111948` `-112341` `-112734`, all quiet): 109 / 83 / 164 /
101; the day's other flights without it 114 and 115. Fewer missed beats, the size inside the flights' spread.

## 2026-12-10, afternoon: the bound merges are not a lever; the grass memo is off again

- **AttachBoundBatch (measured, branch `attach-bound-batch`, not on main).** The route left out NiNode::UpdateUpwardPass
  0x00709EC0 during TESObjectCELL::UpdateReferences3DandProcess 0x004CB790 and ran each kept node's pass once at the
  end. Four flights round the Imperial City (VR, 90 Hz, runs 20261210-124927, -125321, -125647, -130043): the cell
  update takes 64.6 and 66.2 ms per flight in all timed only (339 updates, 0.19 ms each, the longest 1.7 ms), 40.9
  and 42.5 ms with the route (about 29,000 passes left out, 1,900 run at the ends). 24 ms saved over a whole flight
  and at most 0.6 ms in one frame: no frame's beat depends on it. The sample share of 2026-12-09 ("half of the
  samples under the grid load") was a share of a small time. Not for players.
- **GrassChunkIndex off again (measured count, cause unverified).** Of the 14 flights flown with the route on, two
  ended in a crash on the fast leg back after the measured stretch (playtime 2:41 and 2:44; 0x00560944 on a thread
  that is not the main one with a distant tree's billboard on its stack, and 0x007F6B95 BSBatchRenderer's alpha
  test pass). None of the 31 flights of 2026-12-09 and 2026-12-10 without it crashed there. The verify flight had
  compared 3.16 million asks without a mismatch, so the cause is not known. `GrassChunkIndex=0` in the player INI
  and in both games until `artifacts/release/grass-crash-test.sh` (ten flights each way) has counted.

## 2026-12-10, evening: the crash on the flight's leg back - counted, AttachBoundBatch stays off

Three flights of the day ended in a crash, all at the same place: the fast leg back after the measured stretch
(playtime 2:40 to 2:44), each with another stack (0x00560944 off the main thread; 0x007F6B95 in the alpha test
pass; 0x006FF9F0 NiObjectNET::GetExtraData("BSX") on a pointer of 9 while a queued creature of MOO's is finished).
Counted over the flights since 10:30 (the same texture list):

| | flights | crashes |
|---|---|---|
| AttachBoundBatch on (mode 2) | 5 | 2 (runs -125321 with the grass memo, -164235 without) |
| no AttachBoundBatch, GrassChunkIndex on | 22 | 1 (run -121634) |
| no AttachBoundBatch, GrassChunkIndex off | 22 | 0 |

- **AttachBoundBatch (on main since 6bcbf7f, off):** two of five is no accident beside one of 44. Why a late
  world bound breaks something there is not read. Its gain is 24 ms a flight, so it stays off and is not for players.
- **GrassChunkIndex:** one of 22 against none of 22 says nothing; `artifacts/release/grass-crash-test.sh` flew ten
  each way without a crash. Off in both games until more flights have counted.
- One crash happened with neither suspect at fault for certain, so a rare crash on that leg may be older than both.

## 2026-12-10, 18:30: the grass memo is not in 0.1.0; the distant trees' walk timed

- **GrassChunkIndex.** A second crash test (ten flights each way) had one crash with the route, none without
  (run 20261210-182141, playtime 2:26, NiExtraData::GetName 0x00452A60 while a queued creature of MOO's is
  finished - the same family as run -164235's with AttachBoundBatch). Without AttachBoundBatch the day stands at
  2 of 32 flights with the route and 0 of 32 without. That is not proof, but 0.1.0 is a published release: the
  route is out of the player INI and the release texts, the code stays with its switch (`[Route] GrassChunkIndex`,
  default 0). Open: what a queued creature's finish has to do with either route - both crashes with a creature
  point at a model that is gone or not yet there when the main thread finishes the task.
- **The distant trees' walked removals (0x007B3A40 behind TreeLodKeyIndex), timed in run 20261210-170456:** 2381
  walks, 40.0 ms a flight in all, the longest call 0.12 ms, the most in one grid move 1.51 ms. About the size of
  AttachBoundBatch's gain: up to 1.5 ms in the frames of a grid move.

## 2026-12-11: the release measurement, and the crash on the leg back is tied to a place

OBNG.dll 40845074 (main 8cd0a0a), the whole Windows load order, `artifacts/release/block-20261209.sh`.

- **measured** The flight's stretch (`flight` to `leg-5`), frames of 20 / 33.3 / 50 ms or more: without OBNG 608 / 99 /
  21 and 677 / 140 / 32 (longest 822 and 867 ms); with OBNG 123 / 1 / 0 and 127 / 3 / 0 (longest 33.3 ms). Runs
  `obng-profile-ic-flight-quiet-alone/20261211-083521` and `20261211-122555`,
  `obng-profile-ic-flight-quiet/20261211-083915` and `20261211-122949`. The other places a stretch:
  `tools/release/stutters.py`.
- **measured** Three of the day's seven VR flights crashed after `leg-5`: `obng-profile-ic-flight-quiet/20261211-102044`
  and `obng-release-film-flight/20261211-113436` (both with OBNG, both an access violation writing in
  MemoryPool::Allocate 0x004025D2 on the main thread, both at playtime 2:44.41) and
  `obng-release-film-flight-alone/20261211-123340` (without OBNG: a jump to 0x3030333A, ASCII, at playtime 2:33.8).
- **read** The last grass build before the crash of 10:20 is at 61745 8298 heading 156.8, the one of
  `20261210-121634` (0x00560944) at 61701 8380 heading 156.7: the same place on the route.
- **derived** The crash is tied to the place, not to OBNG alone (one case without OBNG): something loaded or freed
  near 61700 / 8300 damages the heap, and the fault shows in whoever allocates next. Over 2026-12-10 and -11: 8
  crashes in 99 flights with OBNG, 1 in 5 without (too few to compare the rates).
- **unverified** What is loaded there (two of 2026-12-10's crashes were in a QueuedCreature finish of MOO), and why
  3 of 7 on this day against 0 of 32 the evening before - the day's differences: the game's sound on a null sink, a
  desktop session beside the runs. The fix goes into Engine Crash Fixes (Nadi, 2026-12-11).
- A start that hangs: with the default sink in error (PipeWire "Start error: Broken pipe") the game process stalls
  113 s instead of 17 s before Direct3D, OBVR's 30 s wait for the device passes and the script never starts ("no
  world?"). `PULSE_SINK=<a working sink>` for the run avoids it (the day's block ran with a null sink).

## 2026-12-11, evening: the release measurement without Maskar's Oblivion Overhaul

Measured (OBNG.dll 40845074, `artifacts/release/block-nomoo-20261211.sh`, two rounds a side, VR 90 Hz at the Dream
Air's size; `artifacts/release/numbers.json`, `tools/release/stutters.py`):

| Place | Without OBNG | With OBNG |
| --- | --- | --- |
| Anvil harbour (from the harness's save, 22:00, clear) | 44.7 - 48.9 fps | 89.2 - 90.0 fps |
| Market District | 60.5 - 80.5 fps | 89.0 - 90.0 fps |
| Ride | 89.1 fps, longest 122 ms | 89.7 fps, longest 33 ms |
| Flight, 90 s | 80.2 fps, 114 and 108 frames of 33.3 ms or more, longest 856 ms | 88.8 fps, 1 and 0, longest 33 ms |
| Flat harbour | 126 - 150 fps | 182 - 214 fps |
| Flat market | 175 - 203 fps | 249 - 296 fps |
| Flat flight | 311 fps, 43 and 35 stutters | 380 fps, 0 and 0 |

- Measured: the flight with OBNG keeps 94 and 102 frames of 20 ms or more (single missed beats); with the mod it
  was about 125.
- Measured: no crash on the flight's leg back in the 56 runs of that evening, and Engine Crash Fixes' probe
  FreedListedActor (mode 2, the Linux game only) logged no case. The explanation - a destroyed actor left in a
  process list - is still neither confirmed nor refuted.
- Measured: the harbour's save OBNGAnvilHarbourNadi does not load without the mod (0x007D22D5, with and without
  OBNG).
- The crash at 0x0078C56C (without OBNG, the flat harbour film, run
  `obng-release-film-harbour-nomoo-alone-flat/20261211-185705`). Read: `CSpeedTreeRT::NotifyAllTreesOfEvent`
  0x0078C4D0 walks SpeedTree's static vector of all tree models (0x00B42984) with no lock, every frame on the main
  thread (BSTreeManager::Update 0x0055FA50 -> SetTime 0x0078D3F0, SetCamera 0x0078D140); the constructor's push_back
  (the call at 0x0078D8DD) and `~CSpeedTreeRT` 0x0078C9B0 change it, also with none. Measured with Engine Crash
  Fixes' `TreeListLock` (runs `obng-profile-anvil-harbour-nomoo/20261211-213514`, `-214741`,
  `obng-profile-ic-flight-quiet/20261211-213833`, `-214302`): the loading thread adds trees to the list at both
  places, and in both flights it came to walk the list once while the main thread destroyed a tree. Derived: the
  crash was a walk over storage a growing push_back had just freed (the first slot null, thirteen to go). Fixed in
  Engine Crash Fixes (one lock round the three places; the flight 88.9 fps and the harbour 89.9 as without it), in
  both games since 2026-12-11 (EngineCrashFixes.dll e90a415b, with `FreedListedActor=1`, whose case was not seen).
- Measured: in 6 of 33 market runs of 12-10 and 12-11 a watchman (0001C322, 0001C352, 0001C32D) opened a dialogue
  with the player, which pauses the world and cuts the stretch short; `tools/release/charts.py` says "the capture
  ends inside". Unverified: why. `player.setcrimegold 0` from the console was answered 0 by the interface, so a
  bounty is not shown to be the cause.


## 2026-12-20: a fast travel that never ended - GridMovePauseAhead held a travel's own grid move (GitHub issue 1)

A player's report for 0.1.3 with OBVR (Quest 3, Proton, unmodded game): every fast travel from the map ended in a
Loading menu that never closed, seven of seven; with `[Route] GridMovePauseAhead=0` and nothing else changed the
travel worked. Their OBVR.log: the travel's load ends, the world at the destination for about five frames, then a
second load whose Loading menu (0x3EF) stays.

**The cause.**
- read: TES::UpdateCurrentGridCell 0x00444FB0 has six call sites (every E8 to it in the bytes of Oblivion.exe;
  names from tes4decomp): 0x0040DD98 the game's loop, once a frame outside menus, with the player's position
  (Main.cpp:2543); 0x0040DD31 the loop, the player in a cell that is not loaded; 0x00445641 TES::LoadInterior
  0x004455E0; 0x00445BA2 TES::LeaveInterior 0x00445A10; 0x00446238 TES::TestAllCells 0x00445DF0; 0x00462F89 the save
  load 0x00462B20.
- read (tes4decomp, PlayerCharacter.cpp:7719, :10417, TES.cpp:1304): PlayerCharacter::FastTravel 0x0066F420 opens the
  Loading menu, runs the journey's hours and calls PositionPlayer 0x0066EAF0 -> LeaveInterior, which calls
  UpdateCurrentGridCell with the marker's position, loads the queued models (LoadQueuedPriority) and creates the
  fade to black; the fade's first frame closes the Loading menu (Main.cpp:3183).
- read: a grid move of more than a cell calls TES::InitModelsToLoad 0x004430F0, which opens the Loading menu when a
  cell has references to load (TES.cpp:2887). In a travel the menu is already up; from the frame's update nothing
  closes it afterwards.
- derived: the route's detour held any crossing call when the loader was in a task and gave it the position from
  before the crossing. For LeaveInterior's call that means no grid move; the travel went on and closed its menu; the
  frame's update moved the grid some frames later, many cells at once, and InitModelsToLoad's Loading menu stayed.
- measured, Windows, the stand-in runtime (Dream Air, 72 Hz), 0.1.3's own OBNG.dll (sha256 76a27d6b...), Nadi's
  Windows mod list, `tools/hand-scripts/obng-fast-travel-busy.txt` (OBVR's `fast-travel <marker>` line with 24
  people placed in the same frame, so that the loader is in a task), run
  `artifacts/shadow/win/obng-fast-travel-busy/20261220-075659`: "1 pauses asked for ahead of a move", the first
  travel's; after it "the engine's eye stood up to 86441.2 units from it", a second "Refs: a load runs", the Loading
  menu opened and its "Load: the game loads" without a "load is done" for the 30 s to the next travel. The second
  travel, not held, ended as it should.
- measured: OBVR's `fast-travel.txt` with the same DLL (`.../win/fast-travel/20261220-075236`): four travels, none
  held (the loader between tasks each time), PASS. That scenario asks only for "has returned" and would pass with
  the menu up too. For OBVR: a travel's check should also ask that every "Load: the game loads" has its "the load is
  done".
- unverified: why the player's loader was in a task at every travel from the map. The map menu itself was not driven.

**The fix (class B, as the route).** Only the frame's own update is held: the call whose return address is
0x0040DD9D (`GridMovePauseLogic.h` IsFrameUpdate; read: mov ecx,[0x00B333A0]; push 1; add eax,0x2C; push eax; call
0x00444FB0 at 0x0040DD98, after the menu-mode test and the player's byte +0x7F8). Every other caller gets the real
position at once, as in the game; if a pause was asked for ahead, that call's own pause takes it over. A caller
reached through another plugin's detour of the entry has another return address, so the route then holds nothing.
The kept position is dropped when the grid moves. The summary line counts the moves of other callers, in how many
the old rule would have held, and how often the frame's update was seen.
- measured, the same scenario, the fixed build (OBNG.dll md5 b1354be2...), `.../20261220-080852`: both travels one
  load each, "the engine's eye stood up to 0.5 units from it", four loads begun and four done; "2 moves of a travel,
  a door or a load (never held; in 1 of them the old rule would have held)"; on the flight after them "1 pauses asked
  for ahead of a move: 1 taken over on the main thread (1.0 frames held and 23.3 ms ahead a move)", none waited; "the
  frame's own update seen 8346 times". No crash. Two runs before it with the fix (`-080252`, `-080542`) the same for
  the travels.
- not run: Linux, a headset, the map menu, a door (LoadInterior, LeaveInterior from an interior), the unit tests that
  do not build on Windows (ten of `tests/`, seven of `plugin/tests/`, as on 2026-12-07).

## 2026-12-28 Grass placement across exterior loads

- **Read** in Steam 1.2.0416 (MD5 cdd2f0c5eff198d4f26b7b5b54ce4930,
  x86 disassembly, names cross-checked against the TESTerrainLODManager
  and TallGrassShaderProperty reconstructions). UpdateGrass 0x004EBDA0
  calls UpdateGrassForCell 0x004EB3F0 at 0x004EBF87. The live chunk
  lookup 0x007C2EC0 at 0x004EB8A6 precedes the CreateGrass 0x004EA8A0
  call at 0x004EB986. The caller drops 76 bytes at 0x004EB98B.
  Grass kind at +4 and the density array at +0x20 are read at 0x004EB8A1
  and 0x004EB940. The loaded LAND test at 0x004EA95E calls 0x004BF150.
- **Read** at 0x004EB40C and 0x004EA96B the evaluation size is at
  0x00B35BF0. At 0x004EA9B8 the divisor is iMinGrassSize at 0x00B09B20
  (also OBVR GrassSettings.h). A spacing cap can rescale nine caller
  floats in place at 0x004EA9DF. The density and coordinate rolls at
  0x004EABD4, 0x004EABEA and 0x004EAC02 precede the XY lookup
  0x004C3030 at 0x004EAC9E. 0x004EAC88 through 0x004EAC8F zero Z
  before the lookup. Height comes from 0x00440590 at 0x004EACB5,
  normals at 0x004EAE22 or 0x004EAE34 and colours at 0x004EAFCC or
  0x004EAFE3. Slope and lighting flags are read at 0x004EAE3C and
  0x004EAE47.
- **Read** at 0x004EB07F only a positive low word reaches AddGrass
  0x007C4F50 at 0x004EB0A6 (also GrassChunkIndex.cpp). The caller
  drops 32 bytes at 0x004EB0AB. AddGrass 0x007C4F50 itself seeds and
  draws random values at 0x007C4FE4, 0x007C5000 and 0x007C5074.
- **Derived** from those calls, the first positive submission can be
  stored as values and replayed against the current node and parameters.
  Drop the camera Z, retain XY, LAND identity, seed, grass kind, settings
  and all nine incoming weights. Restore the outgoing weights before
  submission. Preserve the chunk test, live pools, unloads and the game's
  empty-roll retries. Reusing an earlier random result can change later
  random draws. This is class C. The reference is the first captured
  positive submission, with zero permitted difference in count, position,
  shade or outgoing density. A fresh random roll is not that reference.
- **Unverified** for other writers of the two calls, dynamically edited
  terrain, mod changes with identical metadata and real SteamVR.

### Deck trial, code at 74d2407

**Measured** on Steam Deck, SteamOS and Proton 11, stock Deck test profile,
`tools/hand-scripts/obng-grass-cache.txt`, OBVR DLL 16f19d0903a2b857.
All runs were isolated, headless and exclusive, stand-in Dream Air at
1536x1536 per eye and 72 Hz without SteamVR. All used grass end 8000,
fade start 7000 and minimum size 64 (the template uses 3000 and 80 for end
and minimum). OBNG GrassAllAround=1, OBVR GrassAllAround=0, GrassChunkIndex=0,
five-second OBNG summary timer. Three PASS runs on 2026-12-28.

| Run | Route | DLL SHA256 prefix |
|---|---|---|
| 141917-slot1 | 0 original | 6755770927da1b5a |
| 142224-slot1 | 1 record original calls | a2bb16a1199e63c2 |
| 142809-slot1 | 2 reuse 142224 snapshot after restart | 6755770927da1b5a |

The paired DLL predates the separate preparation output folder and the
summary helper extraction in 74d2407. The placement and replay logic is
the same. One run each. No live player deployment.

**Measured** in ms from OBVR.log. Pairs are mean / worst. The first
meadow sample is the two builds after ready. Walking is builds 11 to 14
after the return. The whole scenario uses the stop mark counters including
two initial zero-cost builds. FrameClockTrace reports ten-second windows.
Use the first line after again for the transition to walking and the second
after fast for a complete window at speed. The first window includes the
return and mark overhead. The fast segment uses collision off and player
speed 200, no mounted horse.

| Sample | Original | Record | Warm |
|---|---:|---:|---:|
| Grass at the meadow | 25.40 / 45.01 | 23.20 / 40.47 | 16.08 / 28.07 |
| Grass when setting off | 14.69 / 41.04 | 16.65 / 45.05 | 10.76 / 27.30 |
| All grass builds through stop | 5.51 / 45.01 | 5.74 / 45.05 | 5.04 / 28.07 |
| Frame at walking transition | 22.107 / 69.062 | 21.601 / 70.224 | 21.789 / 54.908 |
| Frame during fast movement | 18.398 / 41.221 | 18.459 / 43.164 | 18.643 / 53.174 |

**Measured** total grass work 711.1 ms in 129 builds, 739.9 in 129,
645.4 in 128 respectively. The short walk ended about 227 units from
its start. The fast section travelled about 8,000 units, ending with
zero grass patches under the node on all three runs. Grass was visible
on the return in the warm capture (06-again). Live node counts on
arrival were 169, 167 and 167, at walk 446, 445 and 445. This does
not establish a frame rate improvement or a consistent hitch reduction.

**Measured** in 142224-slot1, 62,351 eligible calls, 381 would reuse,
6,073 stored. The final snapshot was 2,291,232 bytes for 5,413 entries
across 30 cells. The 32-bit GrassPlacementCacheTest and 64-bit ASan/UBSan
build both restored and replayed all 91,777 positions with zero changed
bits, including shades and 510 modified grids, then regenerated identical
file bytes. Pass the snapshot path as the test's optional argument.
2,555 positive submissions had nine zero input weights. The cause is
**unverified**. Do not infer empty output just from the incoming grid.

**Measured** in 142809-slot1, all 5,413 preloaded, 4,210 hits in 60,561
eligible calls, 2,163 stores, 54,184 empty and 5 skipped by the last
summary. The two snapshots shared 5,384 keys. Of those, 5,244 had
identical values and 140 had changed, all in buckets full in both files.
**Derived** this is consistent with eviction and a new roll. The
zero-difference contract applies to a retained hit. A snapshot comparison
across separate sessions includes replacements. Leave the route opt-in.

**Measured** on the same route, 144327-slot3 PASS on the final DLL
a2bb16a1199e63c2. The original size-80 recording request timed out
waiting for an exclusive turn. This retry loaded the 5,413 size-64
entries from 142224 in a different slot with iMinGrassSize=80. No
hits in the first 7,500 requests across both destinations. Reuse
started on returning to the first area. At the final summary 134 hits
in 201,989 eligible requests, 198,570 empty. The resulting file
contained 3,267 size-64 and 3,208 size-80 records. This tests separation
by spacing, with no speed comparison across different densities.

**Measured** obng-grass-prepare/20261228-143844-slot1 PASS, same
a2bb16a1199e63c2 DLL. One stop in Tamriel at (-13, 21), minimum 64,
end 8000, fade 7000. The private output contained 1,654 placements in
nine cells, 29,774 blades and 148 changed grids in 727,816 bytes.
GrassPlacementCacheTest restored and resubmitted all four files (record,
warm, spacing change and preparation) with zero differences on 32-bit
clang and 64-bit GCC with AddressSanitizer and UndefinedBehaviorSanitizer.
This tests submission values before the game's pool and renderer.

## Empty grass grids

**Read** in Steam 1.2.0416, MD5 cdd2f0c5eff198d4f26b7b5b54ce4930.
The CreateGrass 0x004EA8A0 disassembly and the TESTerrainLODManager
reconstruction agree on the grid dimensions. The x87 instructions settle
the rounding question. At 0x004EA9A0..0x004EA9B4 the extent divided by
the model's spacing is truncated and the prior control word restored.
The integer division at 0x004EA9B8 caps that count per axis at
floor(extent / iMinGrassSize). The cap can divide the nine caller
weights by a positive scale at 0x004EA9DF..0x004EA9EE.

**Read** the numerator at 0x00A30E48 loaded at 0x004EAA07 is 3.0.
The step is divided by the sample count and stored as a float at
0x004EAA15..0x004EAA17. FISTP at 0x004EAAA7 and 0x004EAAAF uses the
restored x87 rounding mode. The base index at 0x004EAAC3..0x004EAAD9
is x + 3*y. The neighbour reads at 0x004EAAF7..0x004EAB5C clamp
increments at index 2. At 0x004EABB1 the multiplier at 0x00A47A50
is 32768.0. A zero chance branches from 0x004EABC9 to 0x004EB051,
before the first random draw at 0x004EABD4.

**Derived** with nearest-even rounding the largest input to FISTP
for six samples is exactly 5 * 0.5 = 2.5, which rounds to 2. For fewer
samples the maximum is at most 2.4 before rounding. For seven samples
18/7 rounds to 3, so nine zeros alone cannot prove the result. This
explains why the previous size-64 observations must stay eligible for
the original builder. Which values were read in those cases remains
**unverified**. No sampling beyond the nine weights is added here.

**Derived** GrassEmpty in e232250 requires a loaded LAND, the normal
masked x87 nearest mode, nine bitwise positive zeros and a bound of
six samples per axis. The larger of spacing and minimum size must
reach floor(extent / 7) + 1. Both divisors must be in [1, extent].
Under these conditions scaling preserves zero, all interpolation
terms are zero and no draw or submission occurs. There is no entry
kept for an unsuccessful random roll. The comparison mode observes
AddGrass 0x007C4F50 at 0x004EB0A6 and the final bytes of all nine
weights for each prediction. Active mode on its own hooks only
0x004EB986. With GrassCache recording it always compares.

**Measured** GrassEmptyTest on 32-bit clang and 64-bit GCC with
AddressSanitizer and UndefinedBehaviorSanitizer. All 5,570,560
integer minimum and spacing pairs over extents 256, 512, 1024 and
2048 were checked against the sample indices. GrassPlacementCacheTest
found no eligible skip among the positive records in the four captures
from the preceding trial. Invalid settings, changed rounding and the
six-to-seven boundary have separate checks.

### Deck runs for GrassEmpty, e232250

**Measured** on Steam Deck, SteamOS and Proton 11 on 2026-12-28,
`tools/hand-scripts/obng-grass-cache.txt`. Same stock profile, headless
exclusive slots, stand-in Dream Air 1536x1536 per eye at 72 Hz without
SteamVR, full grass settings and five-second summary timer as the preceding
trial. No --light because this measures rendering. End 8000, fade 7000,
GrassChunkIndex=0, GrassAllAround in OBNG only. All times in ms. The
first baseline uses the preceding DLL a2bb16a1199e63c2 with no placement
hooks. DLL hashes below are SHA256 prefixes. The final DLL is
8e50029a65f1d18d. The initial comparison DLL 78f85ef9b85c60a1 checked
LAND before returning a prediction but after reading the grid. The
final version checks LAND first and reports skips separately.

**Measured** comparison at minimum 80, 150813-slot3 PASS on the initial
comparison DLL, 200,297 predictions and zero mismatches. At minimum
64, 150958-slot2 PASS on the final DLL with GrassCache=1. The requested
GrassEmpty=2 selected comparison only, 52,055 predictions and zero
mismatches. The file held 5,412 positive entries, including 2,547 with
zero weights, all with model spacing at most 70. None qualified for a
skip. 32-bit and sanitized 64-bit tests replayed all 92,144 blades with
zero differences. These are comparison runs, excluded from speed claims.

**Measured** 151628-slot2 PASS at minimum 64 with GrassEmpty=2 and
GrassCache=2. The final DLL reloaded the 5,412 entries from 150958,
skipped 52,055 empty grids and served 4,214 hits for the remaining
9,014 cache requests. This checks coexistence. The random placement
cache and the empty-grid shortcut are separately switchable.

**Measured** minimum 80, no placement cache. Four PASS runs of
obng-grass-cache on 2026-12-28. Grass totals and build mean / worst
are through the stop mark. Fast grass is the difference of the fast and
stop counters, shown as total time / builds. Frame columns are mean /
worst using the same ten-second windows as the preceding trial. Walk
includes the return transition. Fast is the second FrameClockTrace
line after the fast mark, contained within the fast segment. Times in ms.

| Run | GrassEmpty | Builds | Grass total | Grass mean / worst | Fast grass / builds | Walk frame | Fast frame | Skips |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| 150710-slot2 | off, preceding DLL | 130 | 639.0 | 4.915 / 31.55 | 512.1 / 116 | 21.061 / 56.390 | 17.657 / 30.645 | 0 |
| 151105-slot3 | 2 | 130 | 484.3 | 3.725 / 31.11 | 365.6 / 116 | 20.564 / 40.897 | 17.266 / 42.620 | 199954 |
| 151454-slot3 | 0, final DLL | 129 | 679.9 | 5.271 / 33.23 | 545.1 / 115 | 21.368 / 56.169 | 18.203 / 43.634 | 0 |
| 152137-slot2 | 2 | 130 | 470.1 | 3.616 / 38.02 | 343.1 / 116 | 21.979 / 42.640 | 16.728 / 30.320 | 202088 |

**Measured** in the return screenshots (06-again), the first pair has
different weather despite the same console command. Both returns in the
second pair show sun and grass. Individual plants differ between runs.
The second pair uses the same final DLL with only GrassEmpty changed.

**Derived** on this scenario total grass work fell 24.2% and 30.9%
in the two pairs. The second pair's worst grass build rose from 33.23
to 38.02 ms. The worst fast frame went in opposite directions between
pairs. These results do not establish a general reduction in stutters.
**Unverified** on a real headset, a mounted horse and third-party grass
builders. The supplied INI turns on only the class A empty shortcut of
the three grass routes. Existing INIs without the key keep it off.

## 2026-12-28 — mounted ride east from Weynon Priory

**Measured** on Deck, OBNG code e232250 (branch at 926c83e, DLL 8e50029a65f1d18d), OBVR
16f19d0903a2b857. Each run of `tools/hand-scripts/obng-priory-gallop.txt` used an exclusive
slot, Proton, headless, no SteamVR, Dream Air stand-in at 72 Hz, 1536 x 1536 per eye. Stock ESM and ten
official plugins. Deck test OBVR.ini 93178bc12b9f1cde, OBNG.ini 64a827a98bae8ad6 before overrides.
GrassEmpty=2, GrassChunkIndex=0, GrassCache=0, GrassAllAround in OBNG only, iMinGrassSize=80.
GridMovePauseAhead=2, HitchWatch=0, ten-second summary timer, update check off. No deploy. Durations are in ms unless
otherwise marked.

**Measured** The pilot 155754-slot2 passed a single distance check but stalled at a fallen trunk on the
way to Chorrol. Excluded. The east route checks a stationary start and at least 4,500 units in each
half. Horse 0002008C, riding camera, collision on, running forward for 30 s. 162434-slot1 covered 6,376
and 6,109 units.

**Derived** from consecutive pose wait ends in the 10 MHz CPU trace. An interval over 1.5 periods (20.83
ms) counts once even if it missed more than one refresh. Work is render through present plus update to
the next pose wait, excluding the wait. Omit menus and intervals touching the first three seconds after
each mark to avoid screenshot costs. Use
`python3 tools/re/ride-frame-split.py RUN --hz 72 --skip-after 3 --from gallop --to finish --lines 0`
or `--from idle --to gallop` for the seated control.

**Measured** in the clean captures on 2026-12-28. End / fade are the grass distances. Work and interval
show mean / worst.

| Run | End / fade | Phase | Late / total | Work | Work p99 | Interval |
|---|---|---|---:|---:|---:|---:|
| 162434-slot1 | 8000 / 7000 | idle | 26 / 333 (7.81%) | 11.62 / 18.81 | 15.22 | 14.97 / 27.85 |
| 162434-slot1 | 8000 / 7000 | ride | 315 / 1405 (22.42%) | 12.71 / 44.37 | 19.66 | 17.04 / 55.56 |
| 162718-slot2 | 4000 / 3000 | idle | 16 / 343 (4.66%) | 11.16 / 17.14 | 15.22 | 14.54 / 27.78 |
| 162718-slot2 | 4000 / 3000 | ride | 302 / 1424 (21.21%) | 12.42 / 28.27 | 19.71 | 16.84 / 41.67 |

**Measured** 162718-slot2 covered 6,404 and 6,148 units. Grass counters from gallop to finish, including
the picture windows, were 478.5 ms in 182 builds at long range and 287.4 ms in 185 at short range. At
long range the worst interval at 28.53 s had 9.74 ms render and 34.64 ms update. The median render alone
was 9.23 ms of the 13.89 ms budget. The update at 23.46 s took 21.03 ms. At short range the longest
interval was at 23.49 s with 19.40 ms update.

**Derived** The grass total fell 39.9%. With a 1.21 percentage point difference in late intervals and
virtually identical p99 work in one pair, there is no reliable improvement in overall smoothness here.

**Measured** 164352-slot3, same long range with F1-F13 in `obng-priory-gallop-timed.ini`, 6,417 and
6,138 units. Exclude from the speed comparison. 330 of 1,391 intervals ran late. Three exceeded 10 ms in
UpdateGrassForCell 0x004EB3F0 and three included grid moves. The largest timed contributions are below.
Their totals may include nested functions. Excluded 164132-slot3, a runner import failure before setup.

| Seconds after gallop | Interval | Update | Observed inside the update |
|---:|---:|---:|---|
| 9.35 | 27.78 | 17.19 | 14.23 in nine grass calls |
| 9.78 | 41.67 | 23.08 | 20.54 in sound creation 0x006AC610, ambient birds |
| 18.72 | 41.67 | 19.62 | 12.43 in nine grass calls, 4.27 in IOManager 0x00433590 |
| 23.42 | 41.67 | 20.77 | grid move, 3.07 in 25 cell attaches 0x004441A0 and 2.68 in distant update 0x00483D60 |
| 29.06 | 41.67 | 28.63 | 19.72 in nine grass calls, 3.50 in IOManager |

**Derived** Match each Timed spike by subtracting 10,000 times its duration in ms from its end tick.
UpdateStep 0x0040D800 includes RenderFrame 0x0040D4D0 and the wait (see re/functions/0x0040D800.md). The
five starts above fall within 0.10 ms of the preceding present end. The bird call on scene thread 372
ended at 223163662757, inside the update from 223163454754 to 223163685553. Its duration places its
start inside that update too. The other grid moves at 4.38 and 13.95 s had 13.64 and 12.42 ms updates.
The listed cell timers only explain part of the 23.42 s spike.

**Measured** No main thread loader pause of 4 ms or more during the gallop. The nine loader probe
entries during the gallop are texture calls on loader thread 528. GridMovePauseAhead owns the pause
hook, so PauseWaits supplied the pause lines. EquipModelKeep owns model file loading, so SlowCalls did
not cover those calls.

**Measured** 165111-slot3 at long range, F1-F22 (F3 was labelled Camera in both logs, corrected to
TreeManager in the overlay). 6,426 and 6,094 units. At 23.37 s the interval was 41.67 ms and update
20.92 ms. GridArrayLoad 0x00444340 took 13.57 ms. Inside it, five AttachModels calls at 0x004D5BD0
took 6.89 ms, 25 LoadGridCell calls at 0x004441A0 took 2.84 ms and the distant update took 2.27 ms.
Grass took 12.97, 15.35 and 14.11 ms at 9.43, 18.68 and 29.16 s. Another bird call took 20.23 ms
at 6.79 s (thread 372, end tick 227665124390 in update 227664917958 to 227665144656). Again no
loader pause of 4 ms or more during the gallop.

**Read** Steam 1.2.0416, GridArrayLoad 0x00444340 calls the three functions above at 0x0044463F,
0x004443EC and 0x00444396 respectively. UpdateGrass 0x004EBDA0 has nine call sites for
UpdateGrassForCell 0x004EB3F0 between 0x004EBF87 and 0x004EC4E3. Names checked against tes4decomp.

**Derived** The grid spike repeats around 23.4 s at both distances. The three grass spikes recur
separately in both timed passes. Time model preparation within AttachModels next, keeping attachment
synchronous (see the risk of grid holes and the AttachBoundBatch crashes above). Test preparing deterministic
grass inputs ahead of the next cell, preserving random draws and submission order. Measure WAV
selection, reading and buffer creation separately before changing sound caching.

**Unverified** The source of the clean run's worst frame, any gain from those changes, the player's
full mod list and real headset pacing. The probes do not locate the wait inside sound creation.

**Measured** Follow-ups on [terrain queries](../docs/subsystems/grass-fade.md#mounted-test-on-2026-12-28) in daa59d5,
[immediate bounds](../docs/subsystems/scene-update.md#deck-verification-on-2026-12-28) in 3322ee2,
[grass membership](../docs/subsystems/grass-fade.md#one-index-per-camera-update) in a901ecf and [cell transforms](../docs/subsystems/cell-attachment-2026-12-30.md) in 9f5e908.
