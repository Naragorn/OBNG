# OblivionPerfFix (Oblivion Remastered) as prior art for 1.2.416

Status: knowledge, written 2026-12-07 from reading the mod's source and docs and the 1.2.416 decompiles. Nothing here
was measured in 1.2.416. Marks: **read** (file or address), **read, rechecked** (read again by the session that wrote
this file), **derived**, **guessed**, **ORPF measured** (the mod's own number, in the Remastered game).

## The source

- OblivionPerfFix 2.0.0 by LTSharpe, MIT licence, https://github.com/LTSharpe/OblivionRemasteredPerformanceFix, read at
  commit 61b6dbd (2026-12-06). Built with Claude Code, like OBNG. One DLL with about 110 fixes for the Remastered
  Steam build 19115871; each finds its code by byte pattern, checks it and patches it in memory.
- The mod's catalogue: `docs/fix-index.md` (one row per ini key), evidence in `docs/research.md`, plain words in
  `docs/how-it-works.md`, one source file per fix under `src/OblivionPerfFix/src/<area>/` with the game's behaviour in
  its top comment.
- Oblivion Remastered runs the 2006 engine (recompiled x64, plus the "Altar" bridge) for the world and Unreal Engine
  5.3 for drawing. **Its large gains are all on the UE5 side** (read, `docs/research.md` "The bottleneck chain in
  Cheydinhal"): bone matrix upload stores, the atmosphere rebuilt every frame, RDG command translation on one RHI
  thread, Lumen scans, water captures, D3D12 pool and upload memory churn, Chaos physics tree rebuilds and body
  creation. None of that exists in 1.2.416. The mod left the old engine's own thread ("OblivionThread") mostly alone
  for frame time ("the rest is real game work").
- Of its folders, these touch only UE5, Altar or D3D12 and carry nothing to OBNG: `render/`, `framegen/`, `memory/`
  (but for the idea of keeping pools, which OBNG's PoolPageRelease already covers), `physics/` (all Chaos, none
  Havok), most of `streaming/`, `npcs/` and `menus/`, and `saves/` but for `SaveRefIdIndex`.

## Measured in the game (2026-12-07 evening, Windows)

Five runs of `tools/hand-scripts/obng-orpf-observe-win.txt` (a save load, two console doors, a two-minute flight
without collision from below Kvatch towards Anvil, a console save and its load) through OBVR's Windows runner with
the stand-in runtime (`-NoSteamVR`, the Dream Air at 72 Hz), OBNG.dll of main 0ebbfbb built on Windows (clang-cl,
md5 b7b81104...), Nadi's Windows mod list, settings through OBNG-test.ini. Every run PASS, no crash. The OBNG.logs
are kept under `artifacts/orpf-runs/` (not in Git). Runs 1 and 1b wrote no summaries: the live INI has
`[Log] SummaryEverySeconds=300` and nothing that calls the summary (no shadow, no probe, `SummaryTimer=0`); 1c, 2 and
3 ran with `SummaryEverySeconds=10`, `SummaryTimer=1`.

| Key | 1c: check (3) | 2: observe (1), the game's own | 3: on (2) |
|---|---|---|---|
| TopicSort | 41 sorts of 8324 topics, other orders 0 | 1511.9 ms in all, the longest 1510.2 ms (the start-up's) | 3.32 ms in all, the longest 3.06 ms |
| FormCastCache | 103 112 compared, other slots 0; 52 vtables | 103 146 calls, 183.9 ms | 99.9 % from the cache, 3.64 ms |
| OwnerScanHint | 1706 compared, other answers 0 | 2215 calls, 29.2 ms | 77.0 % by the hint, 14.0 ms |
| LoadingBarWait (1 in all runs) | 1 wait, 1358.0 ms, 87 steps, the bar at 0 % | 1 wait, 1357.5 ms | 1 wait, 1356.2 ms (still observing) |
| CreatureAnimPreload | 12 of 77 creature queues returning | 12 of 68 returning | 21 of 84 forced; no crash |
| PowerAttackAnimKeep | 103 power-attack deletes, 14 files loaded again after the game deleted them | 125 deletes, 13 loaded again | 49 names kept; none found again in this run |
| RiderBlend | 150 blend arrays freed, 23 with items pointing in (982 items) | 115 freed, 23 (982) | 982 items unbound; no crash |
| TaskMapGuard | 2 removals, none with a reader | 6 removals, none with a reader | fixed: none waited; no crash |
| TrapListener / HorseFade / InventoryScriptWalk | 0 cases (10 252 references destroyed, 104 000 item scripts) | 0 cases | 0 cases; no crash |
| CancelWaits | no wait | no wait | no wait |
| CellEvictSplit | the flight's evictions small (one cell 1.98 ms, 2 actors); none would split | - | - |
| EditorIdKeys | 15 332 keys: 883 stale (the key is not the form's current editor ID), 0 unreadable | - | - |

- **2026-12-08, Linux (main, OBNG.dll md5 32876dba, in both games):** MenuFileCache, SaveRefIdIndex and the new
  `[Route] HeadCancelNoWait` on for players (2, 2, 1).
  - The two refused entries are taken behind the other plugin's detour (`InstallEntryDetourBehind`, ShadowTimeInfo.h):
    read in the DLLs, AveSithisEngineFixes 1.3.0's `sub_585220Hook` only turns '/' into '\\' in the name and calls on
    (Detours, six bytes displaced), OblivionESL's `SaveFormID_Hook` turns an ESL form id and calls on (its trampoline
    returns to 0x0045E0D5). OBNG's patch sits at 0x00585226 / 0x0045E0D5, a thunk takes the entry's pushes back and
    enters the replacement as the function was; with the game's own bytes at the entry it is the plain entry detour.
  - Check run (`artifacts/shadow/obng-orpf-observe-win/20261208-105723/`, both at 3): menu files 32 compared, 0
    different; the save's index 136 113 calls compared, 0 different (the walk would have read 211 million entries;
    57.4 ms in the calls with both run). On (`.../20261208-110633/`): 30 menu reads served from the cache, the save's
    calls 12.0 ms.
  - CancelWaits measured in the same check run, where the Windows runs had none: 19 cancels waited 667 ms on the main
    thread in two windows, 12 of them QueuedHead with 650 ms (the longest 99.1 ms). HeadCancelNoWait (the call at
    0x0043930A in QueuedFile::Cancel; HeadCancelNoWaitLogic.h has the gates, after OblivionPerfFix's) in the on run: 2
    head builds cancelled while busy, both not waited for and finished later, the probe's waits 2.1 ms in all (one
    QueuedModel), PASS, no crash. One run each; where in the scenario the waits fall (a loading screen or play) was
    not split.
  - CellEvictSplit observed in the check run (the flight from Kvatch to Anvil): the longest eviction 14.63 ms (cell
    -36,-7: 8 actors with 3D, 10.64 ms of it), 5.88 and 5.28 ms next; 12 of about 100 evictions would split, the
    planned steps at most 4.56 ms; no lookup of a would-be split cell's place inside its frames (B1). B2 stays open.
- **CellEvictSplit=2 built and on for players 2026-12-08** (CellEvictSplit.cpp, the logic and its gates in
  CellEvictSplitLogic.h; class B): an evicted exterior cell with two or more actors with 3D gets the unload's head,
  then its actors' Set3D(null) within 3 ms a frame over at most 12 frames, then the game's whole unload; a main-thread
  lookup of its place (0x004EFE80) or any unload that is not an eviction (the entry of 0x00447BA0) finishes every held
  cell first. Three Linux runs, all PASS, no crash: the flight twice (`artifacts/shadow/obng-orpf-observe-win/
  20261208-115606/` and `.../20261208-120129/`: 89 evictions each, 2 held over frames and 12 / 10 let go of at once,
  the longest step 4.11 / 3.94 ms, the longest final unload 5.05 / 3.74 ms, against a longest whole unload of 14.63 ms
  observed without it; every held cell ended with no actor left, none by a lookup or another unload) and the prison
  fight (no eviction). Not checked: what the AI did with a held cell's actors between the steps (B2) beyond "no
  crash, none left with 3D", and the look in the headset. A save while a cell is held crashed until 2026-12-30
  (`background-loading.md`, "a save while a cell is held").
- **All fifteen on against all off at three places, 2026-12-08** (Linux, 90 Hz, OBNG.dll e026e7f6, `artifacts/orpf/
  places.sh`, runs in `artifacts/orpf/runs.txt`; every run PASS, no crash; fps / late beats / the work's 99th
  percentile between the marks placed and done):
  - the ride to Anvil: 87.9 fps, 1.4 %, 22.4 ms off -> 89.8 fps, 0.2 %, 6.5 ms on (one run a side);
  - Anvil's harbour: 88.0 fps, 2.2 %, 12.0 ms -> 88.6 fps, 1.5 %, 11.6 ms (one run a side);
  - the Imperial City's market, three runs a side: off 88.9 / 83.1 / 72.7 fps (late 1.1 / 7.9 / 23.2 %), on 82.9 /
    88.1 / 85.7 fps (late 7.9 / 2.0 / 4.8 %) - the market's runs differ more from one another than the sides do;
    no difference shown there.
- **Not installed on Nadi's Windows list (until 2026-12-08, see above):** MenuFileCache (`Menu::GetXML` 0x00585220 starts with a jump of
  AveSithisEngineFixes.dll) and SaveRefIdIndex (`AddNumericIDToArray` 0x0045E0D0 starts with a jump of
  OblivionESL.dll, its `ESLHooks::SaveFormID_Hook` by the PDB's names). Both refused as built. SaveRefIdIndex would
  have to sit behind ESL's remap to work with it (not built); what AveSithis does at GetXML was not read.
- **On since 2026-12-07 in the Windows game and `OBNG-player.ini`:** TopicSort, FormCastCache and OwnerScanHint (class
  A, the check run's 0 mismatches is their gate; about 1.7 s less at a start-up and some at each save load). The Linux
  game has the same OBNG.dll (md5 b7b81104) since 2026-12-08: Linux unit tests of main c32b5fc green (78 engine, 72
  plugin), one prison-fight run with it and the Windows INI's routes PASS (`artifacts/shadow/obng-profile-prison-fight-hold/20261208-091953/`:
  topic sort 1 sort of 6665 topics in 2.78 ms, form cast cache 99.9 % of 99 622 calls in 8.21 ms).
- **On since 2026-12-08 in the Windows game and `OBNG-player.ini`** (AGENTS.md since that day: one clean run, then on
  behind the INI switch): CreatureAnimPreload, PowerAttackAnimKeep, RiderBlend, TaskMapGuard, TrapListener, HorseFade and
  InventoryScriptWalk, all at 2. One run each on Windows 2026-12-07 without a crash, and one Linux prison-fight run with
  all seven on (`artifacts/shadow/obng-profile-prison-fight-hold/20261208-102542/`, PASS; 283 755 item scripts, 6005
  references destroyed). The cases of TrapListener, HorseFade and InventoryScriptWalk were not seen in any run; in the
  Linux run nothing exercised CreatureAnimPreload, PowerAttackAnimKeep, RiderBlend or TaskMapGuard either (0 calls).
- **LoadingBarWait=2, on since 2026-12-07 on Nadi's word** ("ja mach LoadingBarWait=2 an"), run 4 (`1207-run4-bar`,
  PASS, no crash). The summary lines count per 10 s window, so the table's "1 wait" rows are the last window only;
  over the whole run (measured, summed over the windows): run 1c 34 waits, 5331.9 ms, 364 frames drawn while
  waiting; run 2 (observe) 34 waits, 5343.2 ms, 311 frames; run 4 (on) 36 waits, 6.1 ms, 0 frames. About 157 ms a
  wait with the game's chase, 0.2 ms with the bar set to full at once. In the Windows game and `OBNG-player.ini`.

## Built in OBNG (2026-12-07, Windows, merge orpf-merge-1207)

Every key was built off (0) in `plugin/OBNG.ini` and absent from `OBNG-player.ini`; the game runs are in the section
above. Unit tests on Windows clang: 17 new test executables green; the suite 65 / 72, the 7 red being
the Windows baseline (5 that do not compile there, 2 Occlusion tests that segfault there) unchanged from main 6562090.
Every patched address carries the original's bytes in the code and was read in two sources (tes4decomp or the rea-all
decompile, and the bytes of Oblivion.exe.Backup, md5 cdd2f0c5...). Modes: 0 off, 1 observe (the game's own code,
counted / timed), 2 on, 3 check where a class A result can be compared.

| # | Key | State | The gate that would accept it |
|---|---|---|---|
| 1 | `[Fix] TaskMapGuard` | built 0/1/2: a task stays with its node while another thread's hazard cell holds the node; the game's DeleteNode otherwise; a full wait list keeps the task (a leak, never a release under a reader) | `=1` on the long ride and a crossing scenario: do removals happen under a reader at all; then `=2`, no crash, frame times equal |
| 2 | `[Route] CreatureAnimPreload` | built 0/1/2: the call at 0x0043DDC0 forces the KF queue for a living creature whose skeleton is cached | the Anvil ride with SlowCalls: the second horse's foreground KF waits (64 - 67 -> 12 - 19 ms with AnimationPauseBatch) to about 0 |
| 3 | `[Route] MenuFileCache` | built 0/1/2/3: stripped menu XML kept per path (loose files re-checked by size and time), the include scan by memchr | `=1` at a dialogue, a container and the alchemy make; drop it under ~0.3 ms an open, else `=3` then `=2` |
| 4 | `[Route] SaveRefIdIndex` | built 0/1/2/3: a hash index beside the numeric id array, rebuilt at CleanupMaps / LoadNumericIDArrays and by a guard | `=1` on a long game's autosave; drop it under ~1 ms a save, else `=3` over several saves and loads |
| 5 | `[Route] LoadingBarWait` | built 0/1/2: 2 sets the shown percentage to the real one before WaitForBar's loop (the bar jumps: Nadi's decision) | `=1` at a door and a fast travel: ms and steps a wait |
| 6 | `[Probe] CancelWaits` | probe only: the main thread's Sleep(1) polls in CancelTask 0x00432130 by task type. The no-wait route is not built | a QueuedHead row of tens of ms in the arrivals scenario justifies the route; first read whether the main thread's own head build takes FaceGen's lock 0x00B39C80 |
| 7 | `[Route] PowerAttackAnimKeep` | built 0/1/2: ReleaseKF 0x00438540 keeps groups 0x16 - 0x1A at count 0 | `=1`: are power-attack KFs freed and loaded again in play at all |
| 8 | `[Route] CellEvictSplit` | observe only (mode 2 logs that the split is not built): the unload timed by part and per actor, the split planned from it, lookups of a would-be-split cell counted by caller | `=1` on the Anvil ride with TaskEndBudget=1 answers B1 (who looks the cell up by place in state 1); B2 (actors in the process lists while their cell is in state 1, across frames) needs the split itself |
| 9 | `[Fix] TrapListener` | built 0/1/2: every live listener tracked (ctor 0x00536E10 / dtor 0x00537480); after ~TESObjectREFR 0x004E2920 a listed reference is taken out with the game's own removals | a summoned or placed creature on a trap, destroyed while touching it |
| 10 | `[Fix] InventoryScriptWalk` | built 0/1/2: after Script::Run at 0x0048E89B the walk's own checks on the current lists; a lost pointer takes the walk's own restart | a test plugin's item script doing RemoveItem of itself plus AddItem in one frame |
| 11 | `[Fix] HorseFade` | built 0/1/2: pHorseAlpha 0x00B3BB00 cleared when its reference is destroyed | dismount, first person, delete the horse, third person |
| 12 | `[Fix] RiderBlend` | built 0/1/2: items 0x006C6910 rebinds into a rider controller's blend array set to null before 0x006CF940 / 0x006CFF00 free it | a mounted load, a death in the saddle, the inventory while mounted |
| 12b | `[Probe] EditorIdKeys` | probe only: the editor-id map's keys against each form's current id | its line at the main menu and after a load |
| 13 | `[Route] TopicSort`, `OwnerScanHint`, `FormCastCache` | built 0/1/2/3 each | `=3` shows 0 mismatches over a start-up, a save load and an AddTopic; whether the plugin is patched before the first data load (derived yes) shows in the first summary |

**Corrections to the sections below, read by the build agents (2026-12-07):**
- 0x0067A8C0 is `ProcessLists::RemoveTempEffectsForCell` (the cell's decals and hit shaders), not the removal of the
  cell's actors from the process lists. `TESDataHandler::UnloadCell` 0x00447BA0 runs it, sets the cell's state to 1,
  lets go of every reference's 3D (0x004CB4D0, the actors still in their process lists), and only then
  `ChangeProcessLevel` 0x004CB010 (read, rechecked: tes4decomp `TESDataHandler.cpp`:2779 and the calls at 0x00447BC1 /
  0x00447BCC / 0x00447BE4). Section 8's "run 0x0067A8C0 (actors out of the process lists) first" is wrong; see
  `background-loading.md`, CellEvictSplit.
- The task maps: no 64-bit-key caller uses SetAt 0x004331F0's replace path (AddTask passes false); the replace that
  runs is the 32-bit map's, `ExteriorCellLoader::QueueCellLoad` 0x004BE090 -> 0x0043E430 -> SetAt 0x00643000. The
  32-bit readers also include GetNext 0x00642BF0 and FindValue 0x0043C220, which copies the task before it checks
  that the node is still linked. The hazard store and its check (0x00432A97, 0x00432AAE) have no fence between them -
  a gap of the stock game for node memory, not closed by TaskMapGuard (`threading.md`).
- Power attacks: the purge 0x0043BEB0 keeps groups 0x16 - 0x1A at count 0 for good, so with PowerAttackAnimKeep
  nothing frees a kept entry until the game ends (one entry per power-attack file; the game holds them after any
  loading screen already).

## What carries over, ranked

| # | ORPF key | 1.2.416 place | Kind | In play? | Cost |
|---|---|---|---|---|---|
| 1 | `TaskMapReadGuard` | LockFreeMap readers 0x00433180, 0x00431E10, 0x00432ED0, 0x00435D50, 0x0043C5D0; replace in 0x004331F0 | crash (race) | yes, rare | small (the mod's way) / medium (root fix) |
| 2 | `CreatureAnimPreload` | `QueuedCreature::QueueModels` 0x0043DD80 -> `ModelLoader::QueueAnimations` 0x0043D000 | stutter | yes, a creature or horse coming back | cheap |
| 3 | `MenuFileCache` | `Tile::ReadFile` 0x00590420, `Tile::ParseFile` 0x0058DBD0, `Menu::GetXML` 0x00585220, `CompressAndStoreXML` 0x00584F10, `AddIncludeDirectives` 0x00589110 | menu open time | yes, every non-Tab menu open | small (bytes) / medium (parsed) |
| 4 | `SaveRefIdIndex` | `TESSaveLoadGame::AddNumericIDToArray` 0x0045E0D0 | save freeze | yes, every save, grows with the game | small |
| 5 | `StartupBarFinish` | `LoadingMenu::WaitForBar` 0x005ADB40 | loading screen length | yes, every load | small, but visible |
| 6 | `HeadCancelNoWait` | `CancelTask` 0x00432130 polling `Sleep(1)` | stutter | unknown how often | probe cheap, route medium |
| 7 | `PowerAttackAnimKeep` | `ReleaseKF` 0x00438540 | stutter | unknown how often | small |
| 8 | `CellEvictSplit` (design) | the eviction 0x00447BA0, 0x004CB4D0 | stutter | yes | medium |
| 9 | `TrapCrashGuard` | `TESTrapListener::Update` 0x00537630, `~MobileObject` 0x00659F90 | crash | rare | small |
| 10 | `InventoryScriptWalkFix` | `InventoryChanges::RunScripts` 0x0048E740 | crash / wrong script | rare | small |
| 11 | `HorseFadeCrashGuard` | `pHorseAlpha` 0x00B3BB00 in `UpdateChaseCamera` 0x0065F080 | crash | narrow | cheap |
| 12 | `RiderBindGuard` | `NiControllerSequence::StoreTargets` 0x006C9590 -> 0x006C6910 | heap corruption | rare | medium |
| 13 | `TopicSort`, `OwnerScanHint`, `FormCastCache` | 0x0052F6D0, 0x0052F690, 0x00466E80 | start-up time | mostly no | small each |

## 1. The task maps read the task before the removal mark

- **ORPF** (`guards/task_map_guard.cpp`): a crash on the old engine's BSTaskManagerThread, seen once. The engine's
  lock-free maps (Michael's list with hazard pointers) release a removed node's task at once and reuse the task's
  field as the retired-list link; readers copy the task field before they test the node's "being removed" bit.
- **1.2.416, read, rechecked**: `GetAt` 0x00433180 calls the NiPointer assignment 0x004348B0 on node+8 and tests the
  mark at node+0xC only after it. `DeleteNode` 0x00432A00 releases node+8, then writes the retired-list head into
  node+8. **Read** (not rechecked): `RemoveAt` 0x00433380 sets the mark by CAS, releases the task, then unlinks and
  calls `DeleteNode`; `GetFirst` 0x00431E10 and the interface's `GetNext` 0x00432ED0 copy before the mark test;
  `SetAt` 0x004331F0 replaces a found node's task without a mark test, and `ExteriorCellLoader::QueueCellLoad`
  0x004BE090 uses that replace path (tes4decomp `ExteriorCellLoader.cpp`:553). The 32-bit-key maps (QueuedReference,
  exterior cells, distant LOD, helmets, lips) do the same at +4 / +8: `DeleteNode` 0x0043AB20, `GetFirst` 0x00435D50,
  `GetAt` 0x0043C5D0.
- **Derived**: the IO thread walks and finishes tasks while the main thread cancels (0x00432130), requeues (0x00432220)
  and re-prioritises (0x00433A40 at every loading wait). A reader that copies a node being removed AddRefs the
  retired-list link as if it were a task; releasing it later calls the next node's key as a vtable.
- **The fix**: the mod reads the task, then the mark, and skips the copy when marked (about 8 sites here). That narrows
  the window but does not close it (derived: a remover can mark and release between the mark read and the AddRef).
  The root fix is to defer the task's release from `RemoveAt` / `DeleteNode` to the hazard scan (`ScanForDeletedNodes`
  0x004328B0 / 0x0043A3F0) and keep the retired link out of the task field; the 64-bit-key node is 0x10 bytes with no
  spare field (derived from the allocation in `SetAt`), so the link needs another place.
- **Why now**: more IO workers (`knowledge/background-loading.md`, the IO thread count) make this race more likely; fix
  it before that experiment. No crash at these addresses is known from OBVR's run logs (searched
  `D:\Modding\OBVR-run-logs`). A two-thread stress test on the real functions, mapped from the EXE as
  `CellScriptsOracleTest` does, would show it red and green.

## 2. A returning creature's animations are not queued

- **ORPF** (`npcs/creature_anim_preload.cpp`, `docs/how-it-works.md`): each return of a horse cost 23 - 87 ms, a frame
  up to 64 ms, from foreground KF loads (ORPF measured). The fix is one byte: the creature path passes "load the
  folder's KFs anyway", as summoned creatures already do.
- **1.2.416, read, rechecked**: 0x0043DD80 calls 0x0043D000 with abCreature = 1, abForceAnimationLoad = 0
  (`re/export/rea-all/functions/0x43dd80.c`). `QueueAnimations` queues the KF list only when the skeleton is not in
  the model map yet, or when forced (tes4decomp `ModelLoader.cpp`:3605ff). So a creature whose skeleton is cached
  (any second horse, any creature of a kind already seen) gets its KFs loaded on the main thread at its animation
  set-up.
- OBNG's horse at 119.9 s of the Anvil ride is this case: `[Route] AnimationPauseBatch` cut its four KF waits
  (64 - 67 ms) to one of 12 - 19 ms (`docs/performance-backlog.md` row 7). Forcing the queue should take the last
  wait away, since the IO thread reads the files before the creature's 3D completes (derived).
- Side cost (derived): every queued creature builds its KF name list (0x00435830, 149 - 214 us, `npc-arrival.md`);
  point AnimationNameArena at that call too. Not read: the byte offset of the `push 0` in 0x0043DD80.
- Gate: SlowCalls on 0x00439FF0 before and after, the Anvil ride.

## 3. Menu files read and parsed at every open; the Xbox cache was compiled out

- **ORPF** (`menus/menu_file_cache.cpp`): reading and stripping a menu's XML was about a third of a dialogue open's
  menu-file time (about 0.9 of 6 ms) and about 40 % across menus (ORPF measured).
- **1.2.416, read**: `ParseFile` 0x0058DBD0 calls `GetXML(name, false)`; on this path the `XMLHash` lookup runs but is
  never filled, so `CompressAndStoreXML` 0x00584F10 opens, reads and strips the file at every open.
  `AddIncludeDirectives` 0x00589110 compares `"<INCLUDE"` with `__stricmp` at every byte of the text.
- **The Xbox 360 build cached parsed templates** (read, rechecked: tes4decomp `Oblivion/Interface/Tile.cpp`:1968, the
  `Menu::XMLParsedHash` lookup; Menu.cpp:512-535 fills it in `LoadMasterXML` for 15 menus: container, dialog, pause,
  lockpick, message, quest_added, loading and others). The PC `ReadFile` (Tile.cpp:2007, 0x00590420) parses
  unconditionally and deletes the result.
- OBNG knows the four Tab menus are built once a session (`menu-open.md`), and that Alchemy.xml is read at every make
  (`alchemy-menu.md`: 59 ms the first time, 3.9 - 5.2 ms warm). The menu XML lever is named in `alchemy-menu.md`:61,
  not built.
- Two builds: a bytes cache at `GetXML` with a fast include scan (small, class A), or the Xbox's parsed-template cache
  (medium; the risk is who owns the templates). First step: time 0x0058DBD0 and 0x00584F10 at a dialogue and a
  container open.

## 4. A save looks up every form id linearly

- **ORPF** (`saves/save_refid.cpp`, `docs/research.md` "SaveRefIdIndex"): 22 - 28 million entries read a save in a fresh
  game; the save 30 - 36 -> 19 - 31 ms (ORPF measured). Grows quadratically with the number of forms in the save.
- **1.2.416, read, rechecked**: `AddNumericIDToArray` 0x0045E0D0 (tes4decomp `TESShared/TESSaveLoadGame.cpp`:3646)
  walks the whole `m_pNumericIDArray` for every form id written, then appends. A real function with two callers
  (0x0045F7A0, 0x00460710), so one entry hook covers it, simpler than in the Remastered build where it is inlined.
- OBNG measured save frames of 486 - 651 ms with 60 - 75 % in an ntdll wait; the CPU part is not split
  (`background-loading.md`). The door autosave runs at fade frame 10 in 0x0040D4D0 (read), after the loading menu.
- Fix: a hash index beside the array, same indices (class A). First step: time 0x0045E0D0 in one autosave of a long
  game.

## 5. Every loading screen spins until the bar shows 100

- **ORPF** (`loading/startup_bar_finish.cpp`): every loading screen about 1.5 s shorter with key 2 (a user decision
  there: it changes what is seen).
- **1.2.416, read, rechecked**: `LoadingMenu::WaitForBar` 0x005ADB40 (tes4decomp `LoadingMenu.cpp`:585) sets the real
  percentage to 100 and loops `ChaseBarUpdate` 0x005AD980 until the shown one reaches 100. **Read**: each step waits
  more than `iMoveBarWaitingMilliseconds` (10 ms) on `GetTickCount`, and every percent below 100 does the IO manager's
  pause, `PostIdleStuff`, `SwapBuffers` and resume; callers `~LoadingMenu` 0x005ADBC0, `TES::LoadInterior` 0x004455E0,
  `FaderManager::UpdateFaders` 0x00572F60.
- **Derived**: during a load the bar moves 1 % per 100 ms (`iMoveBarChaseMilliseconds`), so a 2 s load leaves about 80
  steps, roughly 1.25 s spent after the load is done. That fits OBNG's 67 735 LoadingMenu updates in 10 s
  (`frame-clock.md`) and the 1.7 s of a 2.8 s house exit put to "progress draw and SteamVR resync"
  (`background-loading.md`). Unmeasured. Skipping it makes the bar jump to 100: Nadi's call. First step: time 0x005ADB40
  at one door.

## 6 - 8. Animation and arrival stutters

- **HeadCancelNoWait** (ORPF `streaming/head_cancel_nowait.cpp`: a 64 - 68 ms frame, the game thread waiting 57 - 60 ms
  in a cancel for a 62 ms head build, ORPF measured). **1.2.416, read**: `Set3D` 0x004E0F80 -> `CancelReference`
  0x00439DC0 -> `CancelTask` 0x00432130 -> `QueuedReference::Cancel` 0x00439B90 -> `QueuedFile::Cancel` 0x004392E0 ->
  `CancelTask(child)`, which does `Sleep(1)` while the child is in state 3 or 4 (rea-all 0x432130.c:35-45). At the
  default timer resolution `Sleep(1)` is about 15.6 ms (derived). How often it fires here: unknown; a `[Probe]` of the
  main thread's time in 0x00432130 with the state at 3 or 4 settles it.
- **PowerAttackAnimKeep** (ORPF: one 86 ms frame, 72 ms of loader waits). **1.2.416, read**: `ReleaseKF` 0x00438540
  deletes at count 0; `~AnimSequenceSingle` 0x00471760 calls it with delete; `FreePowerAttacks` 0x00471990 only
  decrements; the loading purge `ClearUnusedModels` 0x0043BEB0 already keeps groups 0x16 - 0x1A at count 0
  (tes4decomp `ModelLoader.cpp`:697-703). The fix keeps those entries at count 0 in `ReleaseKF` too (at most about 6
  MB of KF, ORPF counted). Whether it fires in 1.2.416 play: unknown; SlowCalls on 0x00439FF0 filtered to
  power-attack names.
- **CellEvictSplit** (ORPF `npcs/cell_evict_split.cpp`: one 20.7 ms step -> 5 - 6 steps of 3.1 - 5.0 ms, ORPF
  measured). Its gates: the cell already chosen for teardown; actors cleared 2 a frame under the game's lock; a step
  stops after 3 ms; at most ceil(N0/N)+1 steps; none while an arrow exists; MagicHitEffect targets skipped; under 2
  eligible actors the stock unload. OBNG's `[Route] CellEvictionSpread` failed because it stripped ahead, while the
  cell was a live buffer entry, and the actors got their 3D back (`background-loading.md`). A port would run
  0x0067A8C0 (actors out of the process lists) first, then clear actors N a frame, then the rest of 0x00447BA0 - a
  changed internal order whose safety is unverified (corrected 2026-12-07: 0x0067A8C0 removes the cell's temporary effects, not its actors - see "Corrections" above). The remaining eviction hitch with `TaskEndBudget=1` is exactly
  "cells whose unload alone is over the slack (many actors)".
- **AnimTeardownParallel** (ORPF: 9.4 - 10.0 -> 4.9 ms at the worst crossing): the same teardown exists
  (`NiControllerSequence` dtor 0x006CA7C0, `~Animation` 0x00475B60), but every free takes the heap lock 0x00B32B80
  (backlog row 4), so helper threads would queue on it (derived). Only after a per-thread allocator.

## 9 - 12. Crashes 1.2.416 shares (read)

- **Trap listener**: `TESTrapListener::Update` 0x00537630 calls DoTrap (vtable +0x110) through raw actor pointers.
  `~MobileObject` 0x00659F90 calls `CleanUpTraps` only for non-temporary references and not while clearing data
  (read, rechecked: tes4decomp `MobileObject.cpp`:126), and `CleanUpTraps` 0x004E1F80 finds listeners only through the
  parent cell. A PlaceAtMe or summoned actor destroyed while listed leaves a dangling pointer (derived). Root fix:
  remove the actor from every live listener at destruction, without those gates.
- **Inventory script walk**: `InventoryChanges::RunScripts` 0x0048E740 recounts the lists after `Script::Run`
  0x004FBE00 but then follows kept node pointers; a script that removes one stack and adds another keeps the counts
  while the head removal (`BSSimpleList::Remove` 0x0065C620) frees a node the walk follows. On the game's pool heap more
  likely a reused node than a fault (guessed). EngineBugFixes.dll has a string "Dangling pointer (%08X) for inventory
  stack." - what it guards is not verified.
- **Horse fade pointer**: `pHorseAlpha` 0x00B3BB00 is set in `UpdateChaseCamera` 0x0065F080 and used on foot each
  frame through `Actor::UpdateAlpha` 0x005EE1B0; it is cleared only there and in 0x0066B710, not when the horse is
  freed. OBVR reaches 0x0065F080 in third person. Fix: clear it in the reference destructor.
- **Rider blend pointers**: `StoreTargets` 0x006C9590's "Bip01"/"Bip02" step calls 0x006C6910, which stores a raw
  pointer into the rider controller's blend-interpolator array without a reference. Same class as OBVR's orb crash at
  0x006C6E0E; EngineCrashFixes' StaleBlendInterpolator probe (branch `probe-blendinterp-1203`) would name such a case.
- **Name table** (ORPF `NameLookupCrashGuard`): `TESForm::allFormsByEditorID` 0x00B06164 is built without copying keys
  (tes4decomp `TESForm.cpp`:1842); whether a key can dangle in 1.2.416 is unverified (a probe comparing each key
  pointer with the form's current editor ID would settle it).
- Not shared: the Havok-pick warning box (0x00494650 sets the message box hook to a stub returning 0, so no box in
  1.2.416); OBVR's sound-loop crash at 0x006AE93E (a NiTMap, not a LockFreeMap) has no counterpart in the mod.
- Natural home for 9 - 12: Nadi's EngineCrashFixes plugin, or OBNG; Nadi's call.

## 13. Start-up only

- `TopicSort`: `TESTopic::SortTopics` 0x0052F6D0 is a bubble sort without early exit, comparing with `__mbsicmp`
  (heavier than the Remastered build's `_stricmp`). ORPF measured 0.4 s for 4 182 topics at start-up. It also runs in
  play from `AddTopics` 0x0066C6A0 on the player's known topics (dialogue, the `AddTopic` command); a long game's list
  length is unknown. ORPF's proof that a stable merge sort gives the same order carries over.
- `OwnerScanHint`: `TESTopic::GetOwnerTopic` 0x0052F690 walks every topic and every info for each overridden INFO
  (`ConstructObject` 0x0044DCF0 runs `ClearData` then `InitializeData` on every override). Grows with mods'
  INFO overrides.
- `FormCastCache`: `InitFormComponentArray` 0x00466E80 does a memset and 25 `__RTDynamicCast` calls per form, twice for
  each overridden non-reference form - so it is old engine code, not Altar's.
- `PluginPrefetch`: OS file-cache warming; nothing engine-specific.

## Methods both projects share

- ORPF's lab "2 = compare" mode (run both, keep the game's answer, count mismatches) is OBNG's shadow mode / class A
  verification; its split into identical, equivalent and timing-only is close to OBNG's classes A, B, C.
- Its byte-pattern search and offline self-test exist because Remastered updates move code; OBNG's single 1.2.416
  build does not need them.
- Its benchmark kit runs the same flight stock vs fix on the player's own PC; OBNG's `tools/release/measure.sh` does
  the same on Nadi's machines only.

## Unofficial Performance Patch 1.2 (another Remastered mod), looked at 2026-12-11

Nexus oblivionremastered mod 5738, `UnofficialPerformancePatch.dll` and `.ini` only (no source). Read: the INI and the
DLL's log texts (`strings`); the DLL was not disassembled. Most of it is Unreal's (Nanite, Lumen, virtual textures,
D3D12 pools, water rays, distant stand-ins). What sits on the old engine's side, against OBNG:

| Its section | What it does (read) | OBNG |
|---|---|---|
| FarPawns | the Unreal pawn of a far or unseen actor moves every 100 - 500 ms, its perception at 5 Hz | ActorFarWhole, ActorViewRule, ActorFarSeenEvery throttle the engine's own actor |
| NpcPace, SpawnBudget | one NPC spawn an Oblivion frame: the clock of the queued-reference loop swapped | TaskEndBudget=1, the same loop's budget |
| CellPace | evicted buffer cells unloaded over the next grid updates | TaskEndBudget=1 and CellEvictSplit |
| BlockKeep | big memory blocks kept | PoolPageRelease, PoolScan |
| SafeExit, iMaxStdio | the process ends at once on quit; more open files | not OBNG's (Display Tweaks' bFastExit, mod_limit_fix) |

Two of its ideas checked against 1.2.416 (runs `obng-profile-ic-flight-quiet/20261211-220338` and
`obng-profile-market/20261211-220726`, VR 90 Hz, OBNG.dll 40845074, without Maskar's Oblivion Overhaul, [Timed] on
TES::AddToExteriorBuffer 0x0043FED0, HighProcess::RunDetection 0x006411E0, HighProcess::DetectActor 0x00640900,
HighProcess::EvaluateDetection 0x00642880, ProcessLists 0x00678510; one run each):

- **A lower rate for perception: the game has it.** Read: an actor's detection runs only when its own timer is under
  0 (ProcessLists.cpp:3843 in tes4decomp, HighProcess::EvaluateDetection 0x00642880 sets it again to
  fDetectionTimerSetting plus a stagger that grows with every actor evaluated in the frame); fDetectionTimerSetting is
  0.3 s (read in the EXE: the setting's initialiser at 0x009EC6C0 loads the float at 0x00A3744C, 0.3). Measured in
  the market: RunDetection 94 us a step on average (7966 calls in 11 478 steps, the longest 0.54 ms) of 999 us for
  the whole process lists; in the flight 20 us a step. Halving the rate would save about 0.05 ms a frame. Not worth
  a route.
- **One eviction a frame: OBNG has it but for a rest of 0.2 - 0.7 ms.** Measured on the flight's 90 s: 95 steps over
  14 ms; 50 of them without a buffer push, 19 at a grid move (50 pushes there, 2 us in all - a grid move unloads
  nothing), 19 with one push (1.4 - 5.8 ms) and 7 with two. In each of the seven one push is the costly one (0.7 -
  9.2 ms) and the other 0.2 - 0.7 ms, so moving the second to the next frame gains nothing. What is left is the
  single cell's own unload, 1.4 - 9.2 ms in about 26 steps a flight (CellEvictSplit split 5 of 347 evictions; the
  rest have fewer than two actors with 3D). Spreading a cell's other references over frames would be the lever
  there: medium, with CellEvictSplit's open points B1 and B2. Not built.

