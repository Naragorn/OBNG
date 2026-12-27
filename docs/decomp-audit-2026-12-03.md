# The source audit of 2026-12-03: candidates, none measured yet

Five reading agents went through tes4decomp for work that grows with n x m every frame, for what the first draw of an
object costs, and for what a crowd costs (docs/decomp-levers-spec.md N1, N2). Their full reports are local
(`artifacts/audit/*.md`, not in Git). This is the list to measure from. **Nothing here is measured unless it says
so**; "read" means in the source and, where named, in the shipped instructions. The count run for all of it:
`tools/hand-scripts/obng-count-audit-keys.txt` ([Timed] on 20 functions, entry bytes read with objdump; the spike
watch on FinishAccumulating), with and without Oblivion Walkers. Blocked on 2026-12-03 by a driver upgrade without a
reboot.

## The first draw of an object (as Nadi plays: the single long frames)

- **Read**: geometry is packed into Direct3D buffers at its first draw, never at load, but for land, FaceGen heads
  and trees: Do_RenderShape 0x007693E0 -> AddObjectToGroup 0x00778DB0 -> PrepareGeometryForRendering 0x0077A310 ->
  PackGeometryBuffer 0x00767B40 (skinned 0x00763130) -> PackUntransformedVB 0x0076FE20 -> CreateChip 0x0077DE40 (a
  managed vertex buffer per geometry data), LockVB 0x00776C90 (lock flags 0: the new, empty buffer is copied into a
  staging buffer first, 0x00776D20), the pack into staging, UnlockVB 0x00776D80 (staging copied into the buffer);
  the index buffer through 0x007781F0. Two resource creations, three copies of the vertex bytes, about five
  allocations a first pack. No eviction: freed with the NiGeometryData (0x007291E0); clones share it.
- **Read**: the engine has a pack without a draw - PrecacheGeometry 0x00768E90 (renderer vtable +0xB0) queues,
  PerformPrecache 0x00769030 packs, called from Do_BeginFrame every frame; used today by land (0x004C5640), FaceGen
  (0x00551140) and trees (0x005610C0, 0x00562E20) only.
- **Read**: textures are created on the loader's thread, shaders per shader class at its first use - neither is
  first-draw work in the engine. DXVK uploads a managed buffer or texture at the first draw that uses it and may make
  a pipeline at the first draw of a new state (DeepWiki on doitsujin/dxvk; not read in DXVK's source here).
- **Candidates**: (a) pack straight into the locked buffer at a first pack - two of three vertex copies gone, the
  drawn bytes the same (class A, small); (b) a warmer: geometry without a buffer packed ahead through
  PrecacheGeometry in the slack before the pose wait, nearest the view first, about 1.5 ms a frame, buffers and
  later textures pre-loaded on DXVK (class B, medium). The risk in (b): the vertex declaration must be the one the
  first draw would pick (ShadowLightShader::UpdatePipeline 0x007C9F30 chooses per draw; a packed static buffer is
  never repacked) - a check mode compares at the real first draw.
- **Not known**: how a spike frame splits between the pack, the creations, DXVK's upload and pipeline compiles.

## A crowd in view (Linux with Oblivion Walkers)

- **Read, conclusion derived**: RegisterObject 0x007AD270 sends every pass of a geometry whose shader alpha is below
  1 to the sorted blended path; BSFadeNode::OnVisible 0x004A0920 writes that alpha through RecursiveSetMaterialAlpha
  0x004A2A90 on every call while a node fades. So every lit pass of every part of a fading NPC is drawn one by one
  through RenderAlphaGeometry. How many actors are in the fade band is not counted.
- RenderAlphaGeometry is called from three sites in FinishAccumulating 0x007AE070 only: 15 calls a frame are 5
  accumulator finishes (the world, shadow maps, water reflections, first person - which, unverified).
- **Candidates** (gains derived from the perf profile of the heavy frames, run 20261202-124406): the fade walk as one
  scan of the properties instead of three GetProperty walks an object (A, 0.2 - 0.4 ms); the light detach's linear
  Remove 0x007D5F80 by an index (A, designed in knowledge/shadow-light-list-remove.md on 2026-10-27 and never
  built; 0.19 ms here, 2.0 ms a pass measured at 100 walkers then); CalculateBoneMatrices 0x007655F0 as a flat loop
  (A, 0.15 - 0.35 ms); the reference count traffic (0.68 ms in Wine's Interlocked calls, callers unknown); fading
  NPCs off the blended path, e.g. a dithered fade (C, visible - Nadi's decision; large).
- New in the light code: ShadowSceneNode::ReorderLightPriority 0x007C71B0, an insertion sort from the head once a
  frame (lights x lights); UpdateQueuedObjectLighting 0x007C6100 tests every relit geometry against every scene
  light; a moved light rescans the scene (UpdateQueuedLight 0x007C5F60). Dead in the shipped game: the occluded-list
  walk in RenderPassList (bOcclusionQuery 0x00B42E97 only by the console) and the reference volume list (needs
  Meshes\TestSphere.NIF).

## The update

- HighProcess::RunDetection 0x006411E0: every high actor against every high actor within 1 500 (3 000 outdoors) each
  0.3 s (fDetectionTimerSetting), several walks of the detection list a pair.
- TES::RunScripts 0x004402F0 -> TESObjectCELL::RunScripts 0x004CB8C0: every reference of every attached cell every
  frame (about 4 760 at Anvil's docks), with the inventory changes of containers and actors.
- TESQuest::RunScript 0x00529AA0: all quests start their delay at 0, so quests with one delay run in the same frame
  (a candidate for the 8 - 25 ms steps of 0x004402F0 measured in the Anvil ride; unverified).
- HighProcess::CheckforNewPackage 0x00629B70: at each game hour every high actor evaluates its package in one frame.
- Actor::ProcessTracking 0x00603500: three GetObjectByName walks an actor a frame, before the frustum test (the
  whole function measured at 0.57 - 0.62 ms with 58 skeletons).
- NiNode::UpdateUpwardPass 0x00709EC0 after every explicit Update: each ancestor merges all its children's bounds
  again, per actor.
- ShadowSceneNode::UpdateLight 0x007C6FF0 for each actor with a carried light, every frame.

## Read and found clean

The scene update and cull passes, the alpha accumulator's sort, the controllers and sequences, the draw path's state
loops, the pass lists and their sorts, the constant maps (SortByEnabled is one linear partition), the gated process
lists, the audio positions.

## Counted (2026-12-03, runs obng-profile-anvil-harbour/20261203-102701 without Oblivion Walkers' DLL and -103020 with it)

Both as played but for the DLL, OBNG.dll b2ac2a52, `[Timed]` on 19 of the 20 functions (FinishAccumulating is held
by the culler's own detour, so no spike watch) and perf beside it; ms a frame are the functions' own time (without
the timed functions inside), over five-second windows. The timing adds about 0.1 us a call.

| function | calls a frame | ms a frame, no Walkers | ms a frame, Walkers' heavy windows |
|---|---:|---:|---:|
| RecursiveSetMaterialAlpha 0x004A2A90 | 380 - 1 170 (5 200 - 6 500) | 0.03 - 0.09 | **0.72 - 0.81** |
| UpdateQueuedObjectLighting 0x007C6100 | 20 - 100 (310 - 370) | 0.02 - 0.09 | 0.33 - 0.37 |
| RemoveTriGeom 0x007D6940 | 6 - 100 (190 - 270) | 0.00 - 0.03 | 0.25 - 0.34 |
| CalculateBoneMatrices 0x007655F0 | 25 - 100 (670 - 820) | 0.01 - 0.04 | 0.41 |
| RunDetection 0x006411E0 | 1 (2) | 0.09 - 0.15 | **0.5 - 1.0** |
| ProcessManager::Update 0x00678510 (own) | 1 | 0.9 - 1.5 | 2.3 - 3.2 |
| UpdateUpwardPass 0x00709EC0 | 1 330 - 1 610 (2 020) | 0.13 - 0.17 | 0.32 - 0.34 |
| TES::RunScripts 0x004402F0 (all) | 1 | 0.33 - 0.53 | 0.5 - 1.0 |
| - TESObjectCELL::RunScripts 0x004CB8C0 | 25 | 0.18 - 0.30 | 0.4 - 0.56 |
| - TESQuest::RunScript 0x00529AA0 | 445 | 0.13 - 0.21 | 0.2 - 0.39 |
| UpdateLight 0x007C6FF0 / UpdateQueuedLight | 2 - 4 | 0.08 - 0.16 | 0.09 - 0.14 |
| ProcessTracking 0x00603500 | 10 - 15 (25 - 40) | 0.05 - 0.10 | 0.1 - 0.2 |
| ReorderLightPriority 0x007C71B0 | 1 | 0.00 - 0.01 | 0.01 |
| PackGeometryBuffer 0x00767B40 | 1 000 - 1 600 | 0.1 - 0.2 (mostly the early-out) | 0.3 |

- **Without a crowd nothing here is large**: the scripts 0.35 - 0.5 ms, the upward pass 0.13 - 0.17, detection
  0.1, all peas. ReorderLightPriority is nothing (few lights).
- **With the crowd** the fade walk, the relight with its linear remove, the bone matrices and the detection add up to
  about 2.5 - 3 ms a frame in the heavy windows (in which the game ran at 30 - 45 fps with the probes on).
- (Corrected the same day, see "The spike frames, frame by frame": the window sums hid that the head sweep's 985
  vertex buffer creations fall into a handful of frames.)

**The spike frames without Walkers** (run -102701): the scene pass is 4.4 ms at the median; the frame in which the
head turns to a heading not seen yet is 12 - 32 ms (20.5, 14.5, 31.8, 31.3, 19.6, 18.6, 11.7 for the seven turns),
the frames after it normal; turns back to headings seen (the walks) 4 - 8.6 ms. perf on the nine passes of 14 ms and
more, ms a pass: Oblivion.exe 6.7 (1.5 in a normal pass), D3D9.DLL 6.1 (1.1), OBNG.dll 2.9 (0.6), msvcrt 1.6 (0.07),
kernel32 1.2, OblivionFrameFixes 0.8, ntdll 0.6 - a flat list in the engine (no function above 0.6 ms; 1 318
samples). Derived: about half of the extra 16 ms is DXVK and the C runtime under it (msvcrt is DXVK's memcpy: its
loads miss the cache 526 of 1 000 times) - the uploads DXVK defers to a managed texture's or buffer's first draw
(DeepWiki on doitsujin/dxvk: UnlockRect defers, PrepareDraw uploads what is bound and pending, PreLoad uploads at
once under the device lock). Built for it: `[Route] TextureUploadAhead` (class B, TextureUploadAheadLogic.h; the
textures the loader creates under the renderer's lock pre-loaded at a step's start within a budget) - **not
measured yet**.

## The spike frames, frame by frame (2026-12-03, no Walkers)

**`[Route] TextureUploadAhead` off against on** (runs obng-profile-anvil-harbour/20261203-104817 and -105143, OBNG.dll
8cceb7c8, perf beside both): the route noted 1 696 textures (320 MB by its estimate) after the load and pre-loaded
them in 88 steps, 14.6 ms in all, 0.36 ms the longest step. The turn-in frames: 17.9 / 14.0 / 23.7 / 30.3 / 19.5 /
17.9 / 11.0 ms off, 11.2 / 9.1 / 28.4 / 20.8 / 20.0 / 12.9 / 11.2 ms on (134 against 114 ms in all; two runs of the
same setting differ by up to 8 ms in one turn). perf on the passes of 11 ms and more: msvcrt 2.94 -> 0.58 ms a pass,
D3D9.DLL 3.47 -> 3.11, the rest unchanged. So the deferred texture uploads are about 2.5 ms of a spike frame: real,
and not the main part. The route stays off until the rest is done; not deployed.

**The spike watch on NiDrawScene 0x0070C0B0** (run -105621, `tools/hand-scripts/obng-count-spike-keys.txt`: every
call over 9 ms with what the timed functions did inside it). A normal frame: 1 430 RegisterObject calls, 1 100 -
1 600 PackGeometryBuffer calls (0.15 ms, the early-out), no CreateChip. The turn-in frames:

| turn to | NiDrawScene | CreateChip | PackGeometryBuffer (own) | RegisterObject | UpdateQueuedObjectLighting |
|---|---:|---:|---:|---:|---:|
| -90 | 14.8 ms | 101 calls, 4.3 ms | 1 353 calls, 6.2 ms | 1 663, 0.9 ms | |
| -135 | 18.5 ms | | 1 587, 1.4 ms | 1 843, 1.8 ms | 876, 1.0 ms |
| 180 | 25.9 ms | 347, 5.7 ms | 2 127, 3.2 ms | 2 949, 2.6 ms | 1 559, 1.4 ms |
| 135 | 22.4 ms | 158, 3.6 ms | 1 848, 5.1 ms | 3 241, 2.5 ms | 1 032, 1.2 ms |
| 90 | 11.4 ms | | 1 492, 0.6 ms | 2 296, 0.9 ms | |
| 45 | 10.3 ms | | 1 858, 0.5 ms | 2 551, 1.2 ms | 217, 0.4 ms |

No shader was compiled and no texture created in any of them (0 calls).

Derived, a spike frame has three parts:
1. **First use** - the vertex and index buffers made and packed (up to 9 ms in one frame: the audit's first-draw
   finding holds), DXVK's deferred uploads of them and of the textures (about 2.5 ms for the textures, the buffers'
   share not separated).
2. **The culler starts cold** - up to twice the objects registered and a half more draws for that one frame (the
   verdicts are dropped when the camera turns, and nothing in the new view has one).
3. **The newly visible objects are relit** (500 - 1 500 UpdateQueuedObjectLighting calls, 1 - 1.4 ms).
Turns back to headings seen cost 4.6 - 10 ms: parts 2 and 3 alone. Part 1 is the difference to the 15 - 30 ms.

The lever for part 1: what is about to come into view drawn ahead, a few objects a frame - either through the
engine's PrecacheGeometry 0x00768E90 (it takes the geometry shader's own declaration when none is given; a pack
kept under a wrong declaration is never repacked, read 0x00767B6B - 0x00767B8F, so the real first draw must check
and force a repack), or by registering geometry just outside the frustum with the scene's accumulator so that the
engine's own first draw runs early and clipped (it warms the pack, DXVK's uploads and pipelines and the relight in
one). Not built.

## `[Route] CullWarm` built and measured (2026-12-03 midday, no Walkers)

CullWarmLogic.h / CullWarm.cpp (class B, off, not deployed): what the eye walk's frustum test rejects is walked by the
route itself (plain and fade nodes, not app-culled, a bound radius), and geometry with no renderer buffer yet
(NiGeometryData +0x38 null), not skinned, within 10 000 units is handed to the culling process as the walk would
have - 8 a frame at most; the occlusion culler draws those although they lie outside both frustums.

- **The frustum test's replica is exact** (mode 1, run obng-profile-anvil-harbour/20261203-112710): 19 126 549
  geometry visits of the eye walk compared with what NiCullingProcess::Append 0x0070E1A0 saw, 0 mismatches.
- **It warms what it is meant to** (runs -113038, -113406): 1 095 geometries handed over in the first window after
  the load (43 - 45 frames cut at the 4 000-object budget there), none cold afterwards, none still cold after its
  draw; later about 575 objects walked a frame, 413 rejected objects looked below, 267 subtrees known clean. With it
  the turn-in frames hold no CreateChip and no pack above the early-out (the spike watch, run -113038).
- **The spikes are still there** (run -113406, with TextureUploadAhead=2): the turn-in frames 10.2 / 7.7 / 26.6 /
  23.5 / 14.8 / 17.7 / 11.8 ms (134 ms in all without both routes, 114 with the texture route alone, 112 with both).
  The first packs are gone and the frames cost nearly the same: the pack was a part that something else replaces.
- **What the remaining spike frames are made of** (perf, 24 passes of 13 ms and more from three runs, against the
  mean pass): BSShaderAccumulator::DrawPass 0.31 against 0.03 ms, the instancing's record step 0.19 against 0.02,
  Lighting30ShaderProperty::GetRenderPasses 0.19 against 0.01, UpdateQueuedObjectLighting 0.20 against 0.006,
  SetupShaderPrograms 0.18 against 0.013, ModelDataSort 0.15 against 0.013 - the per-record work at about ten times
  its mean, the per-object work (RegisterObject 0.25 against 0.03) at seven. **Derived, not counted yet: a
  geometry that comes into view is drawn with far more records in its first frame** (its lights set anew, its pass
  list rebuilt). The count run for it: `tools/hand-scripts/obng-count-records-keys.txt`.

## The jumps are the harness's; a smooth turn (2026-12-03 afternoon, no Walkers)

- **The count of records does not explain the remaining spike** (run obng-profile-anvil-harbour/20261203-114537,
  `obng-count-records-keys.txt`): the light slot resets, light setups and pipeline updates of a turn-in frame stay
  under the spike line's 3 %; what the frame holds is 1 000 - 1 800 objects that enter the view at once, each
  registered (1.3 us against 0.1), lit (775 - 1 300 UpdateQueuedObjectLighting calls), tested by the culler and bound
  in DXVK for the first time in this view. The scenario turns the head 45 degrees in one frame; a head turns 2 - 3
  degrees a frame, the stick 4.6.
- **`tools/hand-scripts/obng-profile-anvil-harbour-sweep.txt`**: the same save, a full turn at 300 degrees a second in
  steps of a frame over headings not seen (sweep-1), again over the same (sweep-2), and at 600 degrees a second
  (sweep-3). Both routes off, a quiet machine (run obng-profile-anvil-harbour-sweep/20261203-115151; standing 89.4
  fps): **sweep-1 90 of 109 frames (19 beats missed), sweep-2 108 (1 missed), sweep-3 39 of 55 (16 missed)**. So a
  first look costs a smooth turn 17 % of its beats, a second look nothing, and at 600 degrees a second headings
  already seen cost 29 %.
- **The routes on are not measured cleanly.** Six more runs of the afternoon stood at 69 - 79 fps before any turn
  (an Android emulator, node and Java jobs of other sessions beside them) and are void; the one that stood at
  89.0 fps (run -134230, CullWarm with the unlit rule and TextureUploadAhead on) lost 19 beats in sweep-1, 6 in
  sweep-2, 8 in sweep-3 - no gain in sweep-1 against the 19 of the run without them, one run a side. The captures of
  these runs ended before the sweeps (CaptureSeconds 46 from the game's start; 70 since).
- **The unlit rule does not settle** (the same run): with "never lit" as cold the route handed over 4 265 geometries
  in the first ten seconds and 30 - 870 in every later window, with 3 700 - 5 800 meetings a window of geometry
  handed over and cold again - shaders that set no lit flag, and geometry whose bound moves. `[Route] CullWarmUnlit`
  (0 by default) since; the buffer alone is the mark again.
- State: `[Route] CullWarm` and `TextureUploadAhead` built, tested, off, not deployed. Proven: the frustum test's
  replica (19 million visits), the first packs gone from the turn-in frames, the texture uploads' 2.4 ms gone from
  them. Not proven: a gain in beats. Open: the A B A B of the sweep on a quiet machine; the cost of an object
  entering the view (the relight and the pass list) as its own item.

## The smooth turn measured cleanly: no gain from the two routes (2026-12-03 15:16 - 15:28)

A fresh boot (7 of 30 GB used, no swap, no other run), A B A B, `tools/sweep-beats.py`; standing 88.5 - 89.5 fps in
all four (runs obng-profile-anvil-harbour-sweep/20261203-151655, -151944, -152234, -152524):

| | sweep-1 (first look, 300 deg/s) | sweep-2 (second look) | sweep-3 (600 deg/s) |
|---|---|---|---|
| routes off | 31 of 109 beats missed, scene max 21.5 ms | 8 | 2 of 56 |
| CullWarm + TextureUploadAhead | 19 of 110, max 14.7 | 7 | 18 of 55 |
| routes off | 19 of 109, max 34.3 | 4 | 15 of 56 |
| CullWarm + TextureUploadAhead | 32 of 109, max 27.1 | 16 | 2 of 55 |

Two runs of one setting differ by more (19 against 31 - 32 beats) than the settings do: **no measurable gain**. Both
routes stay built and off; not to be deployed. What a first look costs in a smooth turn (17 - 29 % of its beats)
is the work an object entering the view takes, not the buffers or the textures alone.

## Nadi's Windows session of 2026-12-03 14:37 in Anvil's harbour (read from its capture)

`artifacts/windows/2026-12-03-harbour/` (OBVR-performance-2026-12-03_14-37-55-2, 60 s in AnvilBay / AnvilBayEast01,
no Walkers, OBNG.dll 0a1801d7 with the instancing, the culler's edge rule and AlphaGeometryIndex, real SteamVR at
90 Hz): the work between two pose waits **10.4 ms at the median** (9.4 - 11.2 ms in every five-second bin), the scene
pass 5.1 ms (p95 7.7, the longest 18.0), present 1.1 ms, between the passes and the HUD 1.2 ms; **21.5 % of the beats
late**, no scene pass over 20 ms. The harbour on Windows stands steadily at the beat's edge; its trouble is the
steady frame, not a turn. (Nadi: the arms flicker lightly in the heavy scenes only - derived: a late frame is
reprojected for the head, the hands stay a beat behind.)

The sampler by module (tools/re/pass-shares.py; outside the pass rescaled by the pass's samples): inside the pass
Oblivion.exe 2.02 ms, **OBNG.dll 1.06**, D3D9.DLL 1.02, OBVR.dll 0.37, ntdll 0.26; outside it Oblivion.exe 2.4 ms
(the update, flat: no function above 0.1 ms), OBNG.dll 0.32, OBVR.dll 0.30, win32u 0.27, the waits 3.4. Against
Linux at the same place (run 20261201-112010: Oblivion.exe 1.47, D3D9 1.07, OBNG 0.59, OBVR 0.15 in a pass of 3.8
ms) OBNG's own code costs nearly twice as much in the Windows pass - not explained yet (the Windows build's map is
needed to name its functions).

### OBNG's own 1.4 ms in that Windows capture, by function

The DLL that ran (md5 642991db, built by the Windows session 2026-12-03 14:30) has no map here;
`tools/re/name-foreign-build.py` names its samples by finding each one's code bytes in the Linux build (5aac19c1,
the same source and compiler) and reading that build's map - 94 % of the samples found.

| inside the scene pass (1.06 ms) | ms a frame |
|---|---|
| the second eye: EyeSwitch::Switch 0.178, RouteDrawPrimitive 0.087, the constants' Apply 0.014, ViewReapply, RouteDrawTriStripsDirect, TimedEyeSwitch | about 0.31 |
| the occlusion culler: DecideDraw 0.059, BoundRect 0.057, CullDrawRenderPass 0.036, RectFromExtremes 0.031, NodeBook::Find 0.027, RectsFor 0.021, the see-through ends 0.014, CullVisit 0.012, OcclusionCullRects 0.012 | about 0.28 |
| the draw instancing: Pending::Add 0.058, ReadKeyUnguarded 0.039, RenderPassList 0.022, Flush 0.021, ReadFactsUnguarded 0.019, Predictions::SlotOf 0.018, Splits::AddGroup 0.015, LightsWord 0.012, Table::Find 0.012, DecideRecord 0.010 | about 0.23 |
| not found in the reference build | 0.068 |

Outside the pass (0.31 ms): the flat skeleton update's RoutedDown 0.111, Matches 0.042, SkinBound 0.033, its Update
0.024; Table::Claim 0.041.

No single hot spot: three routes at a quarter to a third of a millisecond each. The largest is the second eye's
switch, and it is only the plugin's side of it - the device calls it makes are in D3D9.DLL's 1.0 ms. The place
Nadi stood drew more than the harness's spot (1 230 - 1 640 draws a pass in the culler's lines after the cell
changes against about 1 200), which is a part of the difference to Linux; the rest is not explained (a head that
moves makes the culler test more - derived, not measured).

### The system libraries' time in that capture, by the engine's caller

`tools/re/system-callers.py` (the first stack word in Oblivion.exe above a sample in ntdll, KERNEL32, ucrtbase or
win32u; stack words can be stale - a hint, checked in the instructions where named): inside the pass 0.33 ms a
frame has an engine caller, outside it 0.64 ms (3.06 ms more are the waits). Spread thin: NiObjectNET::GetExtraData
0x006FF9C0 0.056 ms (read: it enters the one global critical section at 0x00B3F600 at 0x006FF9D8 and leaves it at
0x006FFA77, for every lookup - NiD3DShaderConstantMap::SetShaderConstants 0x009A8E30 and
NiD3DShader::SetupShaderPrograms 0x0077A1F0 look up a name a draw), NiGeometry::GetPropertyState 0x00405760 0.027 ms
(read: an InterlockedIncrement through the import at 0x00A28078), ShadowSceneLight::GetLight 0x00405AD0 0.020, the
pass lists' node allocator 0x0044D810 / 0x0044D880 0.028; outside the pass TESGameSound::IsPlaying under
AudioManager::UpdateAudio 0.10, the allocator 0.05. No caller above 0.06 ms that the instructions confirm: not a
lever by itself (peas).

## Entering the view, counted in a smooth turn (2026-12-03 15:52)

The reading is in `artifacts/audit/entering-view.md` (an agent's, checked here only where named): RegisterObject
relights a geometry whose flag 0x80 is clear, and only NiGeometry::UpdateWorldBound clears it (on a moved bound);
ShadowSceneLight::TestFrustumCull 0x007D6390 zeroes the pass-list key of every geometry in a light's list when the
light's sphere goes in or out of the frustum (0x007D6840 - 0x007D6869). Its first proposal was to light geometry
ahead of the turn. The count says no:

Run obng-profile-anvil-harbour-sweep/20261203-155257 (`tools/hand-scripts/obng-count-entering-keys.txt`, the spike
watch at 6 ms with `[Timed] SpikeLeastPercent=0`, read with `tools/spike-phases.py`). **A build ran beside this
run: its times are disturbed (77 long frames while standing), its counts are not.**

| per long frame (median, largest) | standing | sweep-1 (first look) | sweep-2 (second look) | sweep-3 (600 deg/s) |
|---|---|---|---|---|
| RegisterObject calls | 1 434 | 1 675, 2 331 | 1 953, 2 163 | 2 233, 2 625 |
| UpdateQueuedObjectLighting calls | 39 | 152, 695 | 111, 153 | 143, 243 |
| its time | 0.06 ms | 0.16, 0.74 ms | 0.09, 0.16 ms | 0.15, 0.28 ms |
| ClearRenderPasses calls | 9 | 91, 678 | 53, 114 | 74, 164 |
| RemoveTriGeom calls | 9 | 55, 506 | 41, 106 | 121, 147 |
| TestFrustumCull calls | 41 | 41 | 41 | 41 |
| UpdateProperties calls | 0 | 1, 31 | 0 | 0 |

- **The relight is not the turn's cost** (measured): in sweep-1's 21 long frames (186 ms of NiDrawScene together)
  UpdateQueuedObjectLighting took 4.4 ms, 2.4 %; all of RegisterObject with what it calls 14.8 ms, 8 %. Lighting
  ahead would gain 0.1 - 0.2 ms in a frame of 7 - 18 ms: **not built**.
- 41 lights are tested a pass (20 or 21 an eye walk - derived). Pass lists cleared beyond the relights: none worth
  naming (ClearRenderPasses follows the relights' count), so the lights' flips are not the cost either.
- Relights at a second look (111 a long frame against 39 standing): geometry whose bound moves is relit in every
  frame it is seen (the standing 39), and a turn sees other such geometry - derived, not separated from a true
  second relight of still geometry.
- What a long frame of a smooth turn is made of is therefore not in the engine's cull walk; the profile of the
  sweeps (below) is the next evidence.


## The smooth turn's long passes, profiled (2026-12-03 16:32)

Run obng-profile-anvil-harbour-sweep/20261203-163241 (no Walkers, build 2a58ec34, perf from the mark `stood` for 9 s:
the three sweeps; standing 88.6 fps, nothing beside the run). `tools/re/perf-pass.py` with the new `--max-ms`: the
scene passes of 7 ms and more (148 of them, 9.24 ms in the mean) against those under 5.5 ms (260, 4.82 ms).

| module, ms a pass | under 5.5 ms | 7 ms and more | more | x |
|---|---|---|---|---|
| Oblivion.exe | 1.78 | 3.35 | +1.57 | 1.9 |
| D3D9.DLL (DXVK) | 1.34 | 2.55 | +1.21 | 1.9 |
| OBNG.dll | 0.79 | 1.52 | +0.73 | 1.9 |
| kernel32 | 0.21 | 0.58 | +0.37 | 2.8 |
| ntdll | 0.20 | 0.33 | +0.13 | 1.7 |
| OBVR.dll | 0.16 | 0.29 | +0.13 | 1.8 |

- **A long pass of a smooth turn is more of everything, not one function** (measured): every module grows by the same
  factor. In Oblivion.exe the largest growths are NiAVObject::GetProperty +0.12 ms, RegisterObject +0.09,
  NiTransform's product +0.08, the water's cull +0.07, the texture stage states +0.05; in OBNG the culler's rectangles
  (RectFromExtremes +0.08, BoundRect +0.06), the instancing's key and list (ReadKeyUnguarded +0.06, Pending::Add
  +0.06) and the route's replacement +0.05. Nothing above 0.13 ms; 12 500 samples in each group, so the single
  functions are rough.
- Derived: a long pass draws and prepares more objects (the same factor in the engine, the driver and OBNG), and
  kernel32's larger factor is the reference counts and locks of objects handled for the first time. What makes a
  pass draw more is not separated here: new objects in the view, and the culler's tests of objects without a verdict
  ("drawn and tested every frame until it has a result", artifacts/audit/entering-view.md section 4).
- The spread between equal runs is as large as the effect: sweep-1 missed 20, 28 and 36 of 109 beats in three runs
  with the same settings (16:20, 16:26, 16:32), sweep-2 3, 38 and 50. A setting's gain below that cannot be shown
  with single runs of this scenario.

## The one-eye ceiling, second try: void again (2026-12-03 16:20 - 16:32)

`[Route] StereoTestOneEye=1` as built in 2a58ec34 (the second eye's switch and device draws left out, the two-eye
plan kept) made the scene pass longer, not shorter: 5.13 against 4.14 ms. Read in the logs: the occlusion culler
left out nothing ("0.0 candidate nodes asked, 0.0 left out", "its skips saved 0.000 ms a pass") and the pass lists
held 2 333 records a frame against 1 094. Cause (read, OcclusionCull.cpp): a test is a rectangle for each eye, and
in the second eye's empty half every rectangle passes. Fixed for the third try: in the test the culler is told the
drawn eye twice (`second_eye_skip::EyeTold`, `OffsetTold`), so it tests as many rectangles as in play with eye 0's
verdicts.

## Block 3 (2026-12-03 17:01 - 17:27): the cell scripts in the game, the one-eye ceiling, the eye switch's steps

Build 6b92858b, no Walkers, `[Route] AlphaGeometryIndex=2`, OBVR's stand-in Dream Air at 90 Hz, headless, each run
alone. The A and B runs alternate: base, `CellScripts=2`, `StereoTestOneEye=1`, twice; then one run with
`StereoDrawTimer=1`. Scenario obng-profile-anvil-harbour-sweep (stand, three sweeps).

| run | scene ms (stand..stood) | work ms | beats missed of 2 700 | TES::RunScripts a frame (median of the 5 s windows) |
|---|---|---|---|---|
| base-1 170758 | 4.16 | 7.29 | 14 | 336 us |
| CellScripts=2 171051 | 4.43 | 8.17 | 97 | 347 us |
| one eye 171345 | 3.70 | 7.39 | 49 | 389 us |
| base-2 171639 | 4.59 | 8.20 | 70 | 371 us |
| CellScripts=2 171936 | 4.51 | 8.25 | 107 | 346 us |
| one eye 172233 | 3.79 | 7.37 | 34 | 365 us |
| draw timer 172529 | 4.77 | 8.39 | 100 | 368 us |

- **The cell scripts' route is clean in the game** (measured, run obng-verify-cell-scripts/20261203-170204,
  `CellScripts=1`): 23 827 frames, 20 431 870 inert visits checked and 2 749 423 of 3 336 846 inventory calls predicted
  to run nothing, 0 mismatches. The harbour: 25 cell walks a frame, 4 650 references, 85 % of them inert, 465 scripts
  run a frame. The jumps reached five more cells by OBVR's cell lines (0006E30F, 0002C170, 000260DF, 0001FBB9,
  000313B2; `coc ICMarketDistrict` left no new cell), each with one walk a frame and 2 to 510 references, so the
  grid's call site was checked in the harbour only. The harness's pictures of this run are black.
- **It gains nothing measurable** (measured): TES::RunScripts took 336 and 371 us a frame in the base runs and 347 and
  346 us with the route; the two base runs differ by more than the modes do. Where the pass's time is (measured,
  perf of block 2's run 163241, the game thread's own cycles): RunScript 0x004D7190 0.21 %, the cell walk 0x004CB8C0
  0.33 %, InventoryChanges::RunScripts 0x0048E740 0.96 %, Script::Run 0x004FBE00 0.27 % of the thread - together about
  0.13 ms a frame at the thread's 7.3 ms of work (derived from the cycles and the counters' 26.4 G cycles in 9 s).
  Why the route cannot win (derived, CellScriptsLogic.h): to know that a visit does nothing it reads the same
  reference, base form and extra list flags the original reads; it saves only the calls. The earlier estimate of 0.07
  to 0.12 ms counted the visits' cost without the route's own reads, and was wrong. The rest of the pass is the scripts
  that do run. The route stays off (`CellScripts=0`) and goes into no player INI.
- **The one-eye ceiling, third try, is valid** (measured): the culler worked as in play (95 to 97 nodes left out a pass
  against 94 to 95, 945 and 997 records a frame against 982 and 949). Scene 3.70 and 3.79 ms against 4.16 and 4.59:
  **0.63 ms** in the mean of the two pairs. That bounds what the second eye costs the processor in the scene pass:
  its switch and its device draws. The work time moved less (7.38 against 7.74 ms) and within the spread.
- **The eye switch's steps** (measured, the draw timer run; the timers' own cost is in the numbers, its scene pass was
  0.4 ms longer than the base runs'): about 1 150 switches a frame, 0.42 to 0.44 us each and 0.08 to 0.09 us for the
  re-apply after it: about 0.6 ms a frame. Its device calls: GetVertexShaderConstantF 2 x 0.028 us,
  SetTransform(VIEW) 2 x 0.018, SetViewport 2 x 0.011, SetVertexShaderConstantF 1.1 x 0.026, GetViewport 1.1 x 0.011,
  the view read 0.009 and the two rows written 2 x 0.008: 0.18 us of the 0.44. The rest is the route's own work
  between them (the registers' compare, carry and restore) and the timers.
- Derived for stage 1 of the one draw for both eyes (artifacts/audit/one-draw-stereo.md): a switch that is one
  viewport and one register would leave about 0.05 us of the 0.44, about 0.4 ms a frame on Linux before the timers'
  share is taken off. Stage 2 (one draw) would add the second eye's device draw calls, about 0.2 ms (2 180 device
  calls a frame at 0.2 us, half of them the second eye's). The ceiling above, 0.63 ms, holds both.

## Block 4 (2026-12-03 17:39 - 17:57): the fade node's lookup in the game, the word hash, the kept cosine

Build fd980ed7 (new: the instancing key hashed by words with MurmurHash3, the culler's kept cosine, `[Route]
FadeNodeExtraData`) against 6b92858b (old), no Walkers, `[Route] AlphaGeometryIndex=2`, OBVR's stand-in Dream Air at
90 Hz, headless, each run alone, `Timed.F1=004A0920` (BSFadeNode::OnVisible) in all four; the new runs with
`FadeNodeExtraData=2`. Scenario obng-profile-anvil-harbour-sweep.

| run | scene ms | work ms | beats missed of 2 700 | OnVisible a call | instancing record step a frame | culler decide a pass |
|---|---|---|---|---|---|---|
| old-1 174603 | 4.15 | 7.25 | 7 | 0.733 us | 0.165 ms | 0.303 ms |
| new-1 174855 | 4.06 | 7.09 | 7 | 0.707 us | 0.094 ms | 0.303 ms |
| old-2 175147 | 4.32 | 7.73 | 111 | 0.756 us | 0.170 ms | 0.310 ms |
| new-2 175439 | 4.23 | 7.42 | 7 | 0.790 us | 0.096 ms | 0.306 ms |

- **The fade node's lookup without the lock is clean in the game** (measured, run
  obng-verify-cell-scripts/20261203-174003, `FadeNodeExtraData=1`): 2 704 078 lookups, 0 mismatches, and no other
  thread held the lock during any of them. Every one of them was "not found": no fade node in the harbour or the five
  interiors carries "MAL", so the game only ran the search's not-found path. The found path is covered by
  tests/ExtraDataFindOracleTest.cpp against the EXE's own 0x006FF9C0 (40 000 lookups), not in the game.
- **It gains nothing measurable on Linux** (measured): the harbour makes 346 lookups a frame (the on mode's line);
  OnVisible took 0.733 and 0.756 us a call with the lock and 0.707 and 0.790 without it - the two runs of one build
  differ by more than the builds do. OnVisible itself runs about 390 times a frame, about 0.29 ms (measured; its
  subtree's culling is inside, no function in it was timed). Derived: 346 uncontended critical-section pairs are about
  0.01 ms if a pair costs 20 - 30 ns (that cost is an assumption, not measured here), below this spread. The 0.056 ms of
  Nadi's Windows capture is NiObjectNET::GetExtraData's lock time for all its callers - SetupShaderPrograms 0x0077A1F0
  and ApplyConstants 0x009A8E30 look a name up for every draw - not this call site's; the knowledge file said "for this
  caller" and is corrected. The route stays off (`FadeNodeExtraData=0`), in no player INI.
- **The word hash halves the instancing's record step** (measured): 0.165 and 0.170 ms a frame before, 0.094 and 0.096
  after, in both pairs. The grouping did not change within the runs' spread: 2.674 - 2.682 records a group in both
  builds, 45.4 - 46.0 % of the waited records in groups. The scene pass went down by 0.09 ms in both pairs (4.15 to 4.06,
  4.32 to 4.23 ms).
- **The kept cosine changes nothing measurable** (measured): the culler's decide 0.303 and 0.310 ms a pass before, 0.303
  and 0.306 after; 25.2 - 25.6 % of the draws skipped in both builds. It stays: the decisions are the same (derived: the
  cosine of the same angle, now taken once per setting instead of once per hidden verdict).
- **Deployed** 2026-12-03 17:59: OBNG.dll fd980ed7 in both games (the word hash and the kept cosine on, as the
  instancing and the culler already were; `FadeNodeExtraData` off). The INIs unchanged. Backups of both games'
  OBNG.dll 5aac19c1 and OBNG.ini in artifacts/backups/20261203-1759-word-hash-both. Not tested on Windows.

## Block 5 (2026-12-03 18:34 - 19:01): stage 1 of the one draw for both eyes, the stereo twin

`[Route] StereoTwin` (plugin/src/StereoTwin{,Switch,Logic,PatchLogic}.h, StereoTwin.cpp; tests StereoTwinLogicTest,
StereoTwinSwitchTest, StereoTwinPatchLogicTest, StereoTwinPatchPackageTest): the second eye draws through a twin of the
draw's vertex program, the game's program with every write to oPos moved into a free temp and `add oPos, rT, c96`;
c96 holds D = dt x P, dt the shift of the view's translation row today's switch makes, P the renderer's projection
(+0x9C0, re/functions/0x00762640.md). The engine uploads ModelViewProj transposed, so the second eye's four registers
are the first eye's with D[k] added to register k's .w (derived; StereoTwinLogicTest: x/y/z bitwise, .w within 0.8 %
of D at 40 000 units in single precision). That replaces, for a twinned draw, the view rows, SetTransform(VIEW), the
re-apply and the carry. Class C (a different computation on purpose); the tolerance below. Build 9ff1f13d, then
1418fccf with the instancing fix; no Walkers, OBVR's stand-in Dream Air at 90 Hz, headless.

- **The check is clean** (measured, run obng-profile-anvil-harbour-eyedump/20261203-183444, `StereoTwin=1`: today's
  switch, and per switched draw the re-apply's ModelViewProj against the first eye's plus D): about 470 000 draws a
  5 s window, 0 with x/y/z differing, 0 off by more than 5 % of D in any window, the worst .w off by 0.0078 (0.25 % of
  D). One window of the loading (2 063 draws) had 28 draws whose second eye kept the first eye's registers under
  today's switch; none after it (not looked into). 50 - 55 twins made in the harbour, 2 programs refused: they declare
  InstanceData (the distant LOD's, 0x00A946B4; the instance uploads run far past their table, so c96 is not theirs to
  keep, knowledge/culling-and-draw-setup.md), and with the fixed-function draws (NiD3DDefaultShader 0x00A896EC) and
  the camera followers they go today's way: about 25 000 of 490 000 second eyes a window.
- **The instanced draws needed D too** (measured, runs -183841 before the fix and -184243 after): OBNG's instanced
  draws bind their own programs inside the eye's draw and read the leader's ModelViewProj from the device, which in
  the twin path is the first eye's; the ship's ratlines, a yard and a crate lost their parallax in the right eye.
  Fixed in 4dc0d15 (they add D themselves while the switch marks the second eye); knowledge/draw-instancing.md has
  the numbers. After the fix both eyes match today's switch within the noise between two runs at every mark.
- **It costs more than it saves** (measured, obng-profile-anvil-harbour-sweep, `AlphaGeometryIndex=2`, build 1418fccf
  in all four, A B A B; OBVR.dll md5 b9d74740 in all four):

| run | scene ms | work ms | beats missed of 2 700 | present ms a frame | of it the interop flush | second eyes a window |
|---|---|---|---|---|---|---|
| today-1 185023 | 3.949 | 7.125 | 9 | 0.318 | 0.145 | 444 671 today's way |
| twin-1 185316 | 4.082 | 8.078 | 4 | 1.098 | 0.919 | 415 568 twin, 29 864 today's |
| today-2 185608 | 3.977 | 7.120 | 3 | 0.309 | 0.138 | 454 248 today's way |
| twin-2 185900 | 4.021 | 7.639 | 9 | 0.822 | 0.646 | 415 349 twin, 30 268 today's |

  The scene pass did not get shorter (+0.13 and +0.04 ms), and the frame's work grew by 0.95 and 0.52 ms, all of it
  in OBVR's interop flush at the present: the main thread waits there for what DXVK and the GPU still have to do.
  Why (read, DXVK master d3d9_device.cpp SetVertexShader and DeepWiki on doitsujin/dxvk; the Linux game runs DXVK
  v3.1.1-97 of proton-cachyos, assumed the same): every change of vertex shader marks the input layout and the fog
  dirty, compares the constant layouts and binds the shader; the next draw rebuilds the input layout and the
  context binds another pipeline. The first build changed the program twice a draw (twin, then the game's program
  back), about 2 300 changes a frame that today's switch never made, and they cost more downstream than the re-apply
  saved on the main thread. The derived 0.15 - 0.25 ms of the stage plan counted the calls removed and not the ones
  added. The eye register's place is not the cost (DeepWiki: a statically indexed program uploads only the registers
  it reads, so c96 adds one register, not c31 - c95).
- **The cause addressed** (stage 1b, build 9ebcccd4, commit 403f8e2): the twin stays bound after the second eye with a zero eye register
  (oPos = rT + 0, the program's own value), and the engine binds a program only when it changes
  (NiDX9RenderState::SetVertexShader 0x0077B350, tes4decomp: `if (m_hCurrentVertexShader != hShader)`), so the next
  draw of the same program draws both eyes with the twin and the eyes no longer change programs. Per draw that leaves
  two eye-register writes and two viewports. Programs change only where the engine changes them, once more each time
  (the game's program, then its twin). The first eye of a draw is then drawn by the twin with c96 = 0: the same
  position except the sign of a zero (derived; the picture gate checks the left eye against today's).
- **Stage 1b: the downstream cost gone, still no gain** (measured, A B A B 19:14 - 19:25, the same setup):

| run | scene ms | work ms | beats missed of 2 700 | present ms a frame | of it the interop flush |
|---|---|---|---|---|---|
| today-1 191451 | 3.991 | 7.126 | 11 | 0.326 | 0.151 |
| twin-1 191744 | 4.129 | 7.371 | 5 | 0.317 | 0.140 |
| today-2 192036 | 3.992 | 7.084 | 7 | 0.329 | 0.151 |
| twin-2 192328 | 4.007 | 7.268 | 9 | 0.322 | 0.148 |

  The twin had to be bound for 7 % of the second eyes (35 000 - 40 000 of 530 000 - 566 000 a window): the engine's
  cache keeps it as read. The present and the interop flush are back at today's. But the scene pass is 0.14 and 0.02
  ms longer, the work 0.25 and 0.18 ms; the expected gain (the switch's 0.3 - 0.4 ms a frame on Linux, derived from
  block 3's draw timer and the one-eye ceiling, less the twin's own calls) is not there - for the reason below. The
  picture gate holds (measured, run obng-profile-anvil-harbour-eyedump/20261203-191055): the
  disparity per band of rows equal to today's at every mark, both eyes; pixels more than 8 grey levels apart 0.36 -
  0.40 % left and 0.20 - 0.23 % right at the ship's marks, all but 0.03 - 0.05 % of it in one block - a furled sail on
  a yard, which differs in every pair of runs (left eye, the six pairs of the four picture runs: 0.075 - 0.42 % with it,
  0.013 - 0.06 % without it); at the
  other marks 0.001 - 0.003 %. No z-fighting where the first eye's passes mix the game's program (a draw right after the
  engine bound it) and the twin with a zero eye register. Off in play (`StereoTwin=0`), in no player INI.
- **Why stage 1b gained nothing: the twin kept bound switched the draw instancing off.** Measured in the same runs:
  the instancing drew no group at all in both twin runs (0 groups in each of their 20 windows; in window 8, 0 records
  waited and 743 - 785 records a frame "pass not predicted") against 40 000 - 58 800 groups a window once warm and 51
  "not predicted" in the two today runs - and 53 900 / 54 500 groups (window 8) in the first build's twin runs
  (185316, 185900), where the program was bound back after each second eye. The route's whole draws rose by 17 - 20 % (from window 7 on about 465 000 a window today, 545 000 -
  613 000 with the twin). Read: the instancing's learner and its emission check classify the device's bound vertex
  program by its code (DrawInstancingDevice.cpp ProgramKindOf: size and FNV-1a against SLS2003's and the one pass's);
  with the twin kept bound they found the twin's code, 12 bytes longer, and took every pass for "none". The
  render sampler (tools/re/beat-compare.py over the whole captures, ms a beat, today -> twin, both pairs): OBNG.dll
  0.906 -> 0.694 and 0.915 -> 0.695 (the switch the twin replaces), msvcrt -0.03 / -0.04, OBVR.dll -0.02, but
  Oblivion.exe's own render code +0.22 / +0.22 (37 functions up by 2 us or more, 3 down: the render state setters
  NiD3DRenderState::SetTextureStage(State) 0x0077B140, NiDX9RenderState::SetSamplerState 0x0077B610,
  NiD3DTextureStageGroup::SetAllStates 0x007732B0 / 0x00773330, Lighting30Shader::SetupTransformations 0x007FB6F0, ...
  - the draws the instancing no longer merged) and D3D9.DLL +0.10 / +0.11; the same-mode pairs differ by +0.005 /
  +0.008 in Oblivion.exe. Derived: the twin saved what it should; the instancing's loss ate it and more.
  The fix: the program classifier sees through a twin - a twin's kind is its original's
  (plugin/src/ProgramKindMemoLogic.h, test ProgramKindMemoLogicTest; StereoTwinOriginalOf in StereoTwin.cpp; the memo
  256 slots for the programs and their twins); the verify mode compares the programs the engine bound. Built
  and run on 2026-12-27 on the Steam Deck: 0.25 to 0.30 ms a pass saved with the instancing working as before, but
  only about 0.1 ms of a whole beat (docs/performance-backlog.md, "The second eye without a second set-up"); it stays off.
