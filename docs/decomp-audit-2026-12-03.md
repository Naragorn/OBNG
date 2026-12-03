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
- **The first packs are not what a spike frame costs** (no Walkers): the head sweep creates 985 vertex buffers
  (CreateChip 184 / 105 / 506 / 152 / 38 a window), all of CreateChip 12 ms over those 25 s and PackGeometryBuffer's
  own time no higher in those windows than before them. The longest single calls: CreateChip 4.4 ms, a pack 3.5 ms,
  LockVB 3.5 ms.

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
