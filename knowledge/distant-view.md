# The distant view (object and tree LOD)

What the game shows beyond the loaded cells: low-poly buildings (`_far.nif`), tree billboards, and the land LOD. LOD mods (JALOD's meshes, TES4LODGen's or slowLODGen's placement lists) feed this system; they do not change it.

## How the engine holds it

Read (re/tes4decomp-public `TESShared/GridDistant.cpp`, `DistantLODLoader.cpp`, `BSShader/DistantLODShaderProperty.cpp`; the two called functions checked against the shipped bytes in re/export/rea-all):

- `TES` (pointer 0x00B333A0) keeps a `GridDistantArray` at +0x04: a square of slots, side `uGridsToLoad + 2 * uGridDistantCount` (+0x0C), slots at +0x10, a slot 0x10 bytes (attached +0x00, has trees +0x01, its `NiNode` +0x04, cell x +0x08, y +0x0C).
- `GridDistantArray::UpdateDistant3DForWorld` 0x00483D60, called from `TES::GridArrayLoad` 0x00444340 at every exterior grid load, walks all slots and queues one background load a slot that has no node (`DistantLODLoader::QueueCellLoad`, the task reads `DistantLOD\<world>_<x>_<y>.lod`: `DistantLODLoader.cpp:982`, `GridDistant.cpp:370` (pre-1.2 only), `TESObjectCELL.cpp:6475`). Tree range and object range are separate (`uGridDistantTreeRange`, `uGridDistantCount`, the City pair for child worldspaces).
- The distant shader keeps two caches: placed copies 0x00B2C33C (`g_kCachedDistantLODMap`) and loaded shapes 0x00B2C34C (`g_kCachedDistantLODGeometryMap`), a `NiTPointerMap` each (count +0x0C); a geometry count at 0x00B42D5C.
- `GridDistantArray::UnloadAll` (0x0060D0A0 on the PC, an empty function shared by folding) is the Xbox build's drop of the distant view in an interior: `DistantLODShaderProperty::RemoveAllDistantLOD` 0x007B3DB0, `GridArray::DetachAll` 0x00481E20, the terrain LOD hidden. On the PC its body is compiled out; the out-of-memory passes in Main.cpp still call it.

## In a building the PC keeps all of it (measured 2026-12-18)

Measured (OBVR harness, Linux, slot runs without SteamVR, Dream Air stand-in, Nadi's mod list with JALOD - Cyrodiil + slowLODGen's merged LOD, uGridDistantCount 25, OBNG `[Probe] DistantLod=1`, working tree on 8440698): after `cow Tamriel 7 3` 2817 of 3025 slots carry a node, 124 placed copies, 124 shapes. After `coc WeynonPrioryHouse` the numbers are the same: 2817 nodes, 124 copies, 124 shapes. Three runs, the same each time.

## Dropping it inside: `[Route] DistantViewUnload=1`

OBNG calls the Xbox sequence (RemoveAllDistantLOD, then DetachAll on the distant grid; not the terrain LOD) from a step hook on the first update step in an interior. Measured, one twelve-load run of OBVR's `jalod-in-out.txt` with it and one without:

- The drop takes 5.7 to 7.3 ms and leaves 0 nodes and 0 placed copies; the shapes cache stays (135).
- Outside the game builds it again by itself: 2817 or 2820 nodes and 124 copies after every exterior load, five times in a row.
- The loads take the same: 1.8 to 3.4 s a load in both runs, each load within 0.15 s of its twin.
- Free address space inside (VirtualQuery, every 4 s): 126 to 172 MB with it, 105 to 141 MB without. One run each, and the numbers move by 30 MB within a run; a gain of about 20 to 40 MB is derived, not secured. The game's heap is one 1024 MB block (MoreHeap), so freed nodes return room to the heap, not to the address space.
- The runs that "ended early" that day were not game ends: OBVR's harness runner closed the living game itself after one look at the process list that missed it (fixed in OBVR ebce1416; ../OBVR/docs/hand-script-harness.md, the jalod-in-out row). With the fixed runner the twelve-load scenario passes 6 of 6 with JALOD. So there is no crash at loads with JALOD on Linux to fix here. The picture was not looked at (a headless run's frame is black); that the view is back rests on the node counts.

Off by default until a gain is shown.

## The engine's own reading of placements from the plugins: there, but it crashes (2026-12-18)

Read (re/tes4decomp-public `TESWorldSpace.cpp` LoadDistant3DForCell, `TESObjectCELL.cpp` LoadDistant3DFromExternalFile / LoadDistant3DFromTESFile, `DistantLODLoader.cpp` QueueCellLoad):

- A `.lod` file is: a count; then for each base object its form id, a count n, n x 3 floats positions, n x 3 floats rotations, n floats scale/colour (28 bytes an instance). Trees and other objects are told apart by the base form's type. `DistantLOD\<world>.cmp` lists the cells that have objects and ends with the worldspace's flags (trees 1, objects 2); without it every cell counts as having objects.
- `bExternalLODDataFiles:General` (0x00B09DB0, default 1) chooses the source. With 0 the loader's task has no file: for each plugin of the worldspace that has the cell, `LoadDistant3DFromTESFile` walks the cell's children group 10 (visible when distant) only, skips the persistent group 8, and adds each reference's place to its base object's table, the height snapped to the LOD land. The result goes through the same attach (`TESBoundObject::CreateDistant3D`), so a base object still needs its `_far.nif`.
- Derived: the game's own plugin path covers only references a plugin keeps in group 10. A generator like TES4LODGen lists every reference whose base has a `_far.nif`, whatever group it is in; that difference is what a run-time list in OBNG has to supply.
- Measured 2026-12-18 (two slot runs, `--game-ini General:bExternalLODDataFiles=0`, OBNG dfe604f): the game crashes at the first exterior load both times, an access violation at 0x00431056 (`FileFinder::GetFile` +0x166, called from +0xA1 of itself, ecx the FileFinder), 25 s into play, before one slot got a node. Derived from the source: `DistantLODLoaderTask::Run` 0x004BCC60 always asks for the task's file, and the task made without a name has none. So the plugin path is dead code in 1.2.0416; using it needs Run to skip the file when the setting is 0.
- Where a run-time list hooks in: `TESWorldSpace::LoadDistant3DForCell` (one call a cell, on the IO thread, fills the task's table map) and `GetCellHasLODObjects`.

## The lists from the load order: `[Route] LodLists=1` (2026-12-18)

OBNG works the placement lists out itself at the game's start (plugin/src/LodListLogic.h, LodLists.cpp).

- **The rules** (read in slowLODGen 1.3's source, without its mesh merge; TES4LODGen's are the same in effect): a STAT or ACTI counts when `Meshes\<model, .nif -> _far.nif>` exists loose or in an archive, a TREE when `Textures\Trees\Billboards\<model, .spt -> .dds>` does; a reference counts when its LAST record in the load order lies in a worldspace and is not deleted (0x20), disabled (0x800), ignored (0x1000) or enabled opposite to the player (XESP parent 0x14, flags 1). A later record replaces an earlier one even when it is empty - Knights.esp deletes Oblivion.esm's trees at the Priory with REFR records of size 0 - or lies in an interior. Cell = position / 4096 floored. Row: position rounded half-to-even plus 0.5 (z plus 0.970703125), angles into [0, 2 pi), scale * 100 + 0.97. File: base objects by form id, rows in the references' form id order; `.cmp`: y, x as 16-bit a cell, then the dword 7.
- **Checked** against the 11139 files slowLODGen left in Nadi's Linux game (46 plugins, 204231 placements): all 9267 cells without a merged mesh the same bytes, and in the 1872 cells with one the trees' rows the same. The C++ logic against a reference in Python: all 11765 cells the same rows.
- **How the game gets them** (read in the shipped bytes): `DistantLODLoader::QueueCellLoad` asks `FileFinder::Exist` for the cell's file at 0x004BD59B (esi the DISTANT_LOD_DATA: x +0, y +4, world +8) and makes a task only on yes; the task ends in `TESWorldSpace::LoadDistant3DForCell` 0x004F1990 (thiscall x, y, map, what, file; on the IO thread), which hands the file to the reader `TESObjectCELL::LoadDistant3DFromExternalFile` 0x004D16D0 (cdecl file, map, what). The reader uses of the file object only vtable +0x18 Open(0,0), the byte +0x24 good, the function pointer +0x04 cdecl(file, buffer, bytes, sizes, count), vtable +0x0C Seek(offset, from) and vtable +0x00 the deleting destructor. OBNG answers the Exist from its lists, replaces LoadDistant3DForCell and calls the game's reader with a memory block behind those five members; `GetCellHasLODObjects` 0x004F0DA0 is answered from the lists too. No file is written.
- **Measured** (slot runs, Dream Air stand-in, OBNG working tree after 9858c67): built in 271 ms from 46 plugins plus 337 ms for the look at the archives and loose files (11510 base objects, 3103 distant; 11460 cells of 40 worldspaces, 5986 KB kept). Writing the same lists as 11460 files took 17.7 s under Wine, which is why they stay in memory. At `cow Tamriel 7 3`: 2817 slots with a node and 124 placed tree copies either way; 5260 objects under the slots' nodes with OBNG's lists against 741 with slowLODGen's files (its merged cell meshes).
- **The cost of not merging** (perf-jalod.txt, exclusive, one run each): scene pass 3.57 ms mean with slowLODGen's files, 6.42 to 6.48 ms with OBNG's lists; the frame paced at 13.9 ms in both. `[Route] DrawInstancing=2` does not win it back (6.60 against 3.77 ms) - why not is the next thing to read.
- Not looked at: the picture (a headless run's frame is black). Compressed records are read since 2026-12-22 (below). Not handled: a load order whose tie of equal file times the game breaks differently (unverified how the game breaks one).

## Where the unmerged distant objects' time goes (2026-12-18)

- Read (`ModelLoader::PlaceDistantLOD`, ModelLoader.cpp:1145): every placement is its own clone of the far model as a BSFadeNode (the LOD fade range set), attached under the slot's node, prepared by `BSShaderManager::PrepareObject` and marked with the lighting property's flag 0x2000.
- Measured (OBVR's profiler samples of the two perf-jalod runs above, tools/re/pass-shares.py): the scene pass grows in every part at once - Oblivion.exe 1.18 to 2.30 ms, D3D9.DLL 0.80 to 1.37 ms, OBNG.dll 0.31 to 0.69 ms a frame. The functions that grow most: BSShaderAccumulator::IsGroupingAlphas 0x007AA380 (0.03 to 0.17 ms), the accumulator's Sort 0x007AA550 (0.02 to 0.12), RenderAlphaTestPassList 0x007F8DB0 (new in the list, 0.09), the constant uploads (ApplyConstants, SetDefinedConstant) and SetRenderState. So the extra time is draws, and they run through the accumulator's alpha-test list.
- Measured (`[Route] DrawInstancing=2` with its summary, valley view, lists on): 359 records a frame in the pass lists it watches, 90 of them waiting, 40 instanced draws a frame - the distant objects are not among them. DrawInstancing hooks RenderPassList 0x007AC9A0 and knows SLS2003's and the one pass's programs only.
- Derived: winning the 2.9 ms back means an instanced path for the alpha-test list's records with the far models' programs (which programs: not read yet), with the fade alpha per copy. Not started. The comparison run with slowLODGen's files under the same census did not fly (the machine was held by another session's exclusive runs).

## Which list the distant objects draw from, and the cost with the player's settings (2026-12-18, later)

- Checked: none of JALOD's 716 loose `_far.nif` files holds an NiAlphaProperty. The meshes are not what sends them to an alpha list.
- Read (`BSShaderAccumulator::RegisterObject` 0x007AD270, BSShaderAccumulator.cpp:1493 on): a lit geometry's pass goes to `akPassLists[pass]` only when the accumulator's `m_bClearZEnabled` is set and the pass is not alpha-blended below full alpha. Otherwise, with `g_bSortByModelData`, a pass of kind BSSM_ADT goes to `kAlphaTestPasses` and a grass pass to `kGrassPasses`, anything else to an unsorted group. `RenderAlphaTestPassList` 0x007F8DB0 and the accumulator's Sort 0x007AA550 are what grows in the profile. Derived, not verified at run time: the distant objects are registered while `m_bClearZEnabled` is off and so land, as ADT passes, in `kAlphaTestPasses`, which the engine sorts by model data - copies of one far mesh then stand next to each other, the order an instanced draw wants. They cannot simply be moved to the pass lists DrawInstancing watches.
- Each object is also a fade node: `BSFadeNode_OnVisible` 0x004A0920 and `IsGroupingAlphas` 0x007AA380 run once an object (0.03 to 0.17 ms a frame in the profile).
- **With the player's settings - NOT a clean measurement.** plugin/OBNG-player.ini as the run's OBNG.ini (the occlusion culler, DrawInstancing=2, AlphaGeometryIndex=2 and the rest; the runs above used the Linux game's own, much shorter OBNG.ini, in which neither the culler nor DrawInstancing is on), perf-jalod, one run each at 20:21 and 20:23: scene pass 4.55 / 4.33 ms with slowLODGen's files, 9.61 / 9.33 ms with `LodLists=1` and the frame at 15.8 to 18.5 ms. Another game (Frostpunk 2, started 19:52) was running on the machine during both, which the harness's exclusive lock does not see. Both runs carry that load, so "about twice the scene pass" may hold, but the absolute times and the frame not holding are not established. To be flown again on a quiet machine.
- The culler's count on the distant objects (`OcclusionCullLod=2`) and the size census did not fly: the run used the short INI, in which the culler is off.

## The lists with slowLODGen's merged meshes: `LodListsMerged=1` (2026-12-18, evening)

- What slowLODGen leaves (read in its source): for a cell with two or more mergeable buildings one mesh `Meshes\MergedLOD\<world>_<x>_<y>_far.nif`, a STAT for it in MergedLOD.esm (model `MergedLOD\<world>_<x>_<y>.nif`), and in the cell's `.lod` file ONE row of that STAT in place of the merged references' rows: at ((x + 0.5) * 4096, (y + 0.5) * 4096), z the merged references' mean height, no rotation, scale 1. Trees and the meshes on its skip list keep their own rows.
- OBNG's rule (LodListLogic.h FitsMergedFile): for every cell MergedLOD.esm has a mesh for, the generator's file in `Data\DistantLOD` is read at the start. It is served instead of the lists' rows when every row it names is in the lists, what the lists hold beyond that is two or more references that are not trees, and the merged row stands exactly where those references' mean height puts it. Otherwise the cell keeps the lists' rows (every object by itself) - so a cell a mod changed since the generator ran is right at once and dear until the generator runs again. Not caught: a merged reference moved only sideways, or a change that leaves the mean height's rounding where it was.
- Measured (slot run, OBNG working tree after c9ae04b): all 1872 cells with a merged mesh take the generator's file; at `cow Tamriel 7 3` 741 objects hang under the distant nodes and 730 at `cow Tamriel 1 15` - the numbers of the generator's own files (741, 730), against 5260 and 5640 without the merge. The start takes 838 ms (336 the archives and loose files, 501 the plugins and the 1872 files). The frame time with it was not measured (another game was running on the machine); derived: the cells' bytes are the generator's own, so the cost is that of its files.
- The picture, looked at once (the left eye at perf-jalod's "view", the two runs of 18:34): with the lists (unmerged) the valley shows the same distant ruins, bridge and trees as with the generator's files; the weather differed between the runs.
- Since 2026-12-22 `LodLists=1` and `LodMerge=1` are in plugin/OBNG-player.ini, for 0.2.0 (Nadi); plugin/OBNG.ini keeps 0. State of 2026-12-18: off, plugin/OBNG.ini has `LodLists=0` as every route, and it is not in plugin/OBNG-player.ini (that file is what 0.1.0's archive ships, frozen with the DLL of c96f9a7; eba761b had put the two lines in, taken out again the same evening). docs/after-0.1.0.md has its row. Not deployed.

## What the distant view costs per eye in VR, and whether drawing it once pays (2026-12-18, night)

- Read (tes4decomp `Main::DrawWorld` 0x0040C830, `BSShaderAccumulator::FinishAccumulating` 0x007AE070, `BSClearZNode::OnVisible` 0x004A0140, `Main` scene setup): the whole world is one `NiDrawScene` (call at 0x0040CCD3 to 0x0070C0B0). Land LOD, distant objects (`DistantRefLOD`, `LOD Trees`) and LOD water hang under `LODRoot`, a `BSClearZNode`; it only turns the accumulator's `m_bClearZEnabled` off while its subtree is visited, so its passes go to the unsorted group and `kAlphaTestPasses` instead of the sorted lists. Despite the name nothing clears Z on PC: the finish draws the near opaque lists (passes 4 up to WATER_LOD) first, then the unsorted LOD group, the model-sorted alpha-test LOD list, grass and LOD water, all depth-tested against the near picture, then sorted alpha. So there is no point in one engine pass where "the far layer" is finished alone; drawing it once for two eyes needs its own render (far roots only) into a target with colour and depth, pasted into each eye before the near draw, with the sun's occlusion query and MSAA handled separately.
- Measured (OBVR harness, `perf-jalod.txt` at the JALOD valley, `--exclusive`, stand-in Dream Air 4036x3376, no SteamVR, one run each, CPU `scene_pass` only - GPU time is not available under DXVK without SteamVR). The distant view off is `[LOD] bDisplayLODLand/Buildings/Trees=0`, which also pulls the fog in, so "off" is an upper bound of the cost:

| Mode | distant view on | off | its cost a frame |
|---|---:|---:|---:|
| Single-pass stereo (OBVR's default, OBNG `StereoEyes=2`) | 3.42 / 3.31 ms | 1.65 / 1.91 ms | about 1.6 ms |
| Dual pass (`StereoEyes=1`), each of the two passes | 2.23 / 2.45 ms | 1.28 / 1.39 ms | about 1.0 ms a pass, 2.0 a frame |

  (the two numbers are the phases "view" and "turn"; runs 20261218-213456/213836/214157/214613-slot2 under OBVR `artifacts/hand-script/perf-jalod/`).
- Derived: in single-pass stereo the walk, culling and sorting of the distant view already run once (about 0.4 ms); what is paid twice is only the second eye's draw submissions, about 0.6 ms (dual: walk + draws = 1.0 a pass; single: walk + 2 x draws = 1.6). Drawing the far layer once could save at most that 0.6 ms of CPU, before its own costs (an extra accumulator round for the far render, two render-target switches, two full-eye pastes with depth). The frame waited 5-9 ms for the headset in every run, so the CPU is not what holds the frame here. Not built: the bound is near the 0.5 ms line Nadi set, the net gain would be below it, and the GPU side is unmeasured.
- What would settle the GPU side: the same pair on SteamVR (the compositor's `pre_submit_gpu_ms`), with and without the distant view.

## Merging the distant copies while the game runs: `[Route] LodMerge` (2026-12-18, night)

- Read (tes4decomp `DistantLODLoader::AttachLoadedCell` 0x004BCEF0, `TESBoundObject::CreateDistant3D` 0x004B3030, `ModelLoader::QueueDistantLOD` 0x004385B0, `QueuedDistantLOD::BuildDistantLOD` 0x00435060 / `PostProcess` 0x004351E0): a cell's placements do not arrive together. Each one is its own model-loader task: on an IO thread the far model's fade node is cloned, placed, prepared (`BSShaderManager::PrepareObject(clone, 1, 1, 0)`, `SetFlagRecurse(0x2000)`), and on the main thread attached to the cell's node (the grid slot's node +0x04). So there is no "cell done" moment in the engine; a merge has to wait until a node's child count stops changing.
- Measured (`[Probe] LodMergeLook`, Tamriel 7 3, LodLists unmerged): the fullest cell node holds 97 copies; each is a BSFadeNode with one NiTriShape of 6 to 20 vertices. The CPU arrays are there and shared between copies of one model (same vertex pointer); every copy has its own cloned NiMaterialProperty and BSShaderPPLightingProperty (no NiTexturingProperty any more: `BSShaderPPLightingProperty::SetupGeometry` 0x007DA220 detaches it after taking its textures), the model's shader, and BSPackedAdditionalGeometryData on the shared data. The slot node stands at the origin with no rotation and scale 1.
- Read: the tangent space lives in the shader property (`spTangentSpaceData` +0xD4) and the draw's vertex streams in the geometry data's additional data, both made by the property's `SetupGeometry`; `PrepareObjectRecurse` 0x007B7FC0 on a shape that already has a shader calls only the shader's SetupGeometry. A new shape with a cloned property therefore needs the property's tangent pointer dropped and the property's SetupGeometry called, or the draw packs from a missing stream (seen: a crash in `NiAdditionalGeometryData::GetDataStream` 0x00726320 called with no data, from the stream copier 0x0076F590).
- Built (plugin/src/LodMerge.cpp, LodMergeLogic.h; off): a step hook scans the grid's slots ten times a second; a node whose child count has not changed for `LodMergeSettleMs` (2000) and holds two or more copies of a known kind (BSFadeNode/NiNode over NiTriShape/NiTriStrips, no controllers, no skin, no stored NBT frames, the per-pixel lighting property) is picked on the main thread: its copies get a reference each and their shapes' places in the node's space. A worker thread groups the shapes by look (shader, the property's flags and textures, the material's colours, gloss and alpha, the vertex layout; at most 65535 vertices and triangles a shape), merges each group into an NiTriShapeData from the engine's heap, builds an NiTriShape with clones of the first shape's properties and its shader, calls the property's SetupGeometry, and prepares the BSFadeNode over them like a copy (distant fade range, PrepareObject, the distant flag). The main thread then attaches the merged node and detaches the copies, if they are all still under the node; otherwise the merge is dropped. Copies of another kind stay as they are. Twelve engine entries are checked byte for byte at install (an entry another detour holds counts: they are only called).
- Measured (slot runs, Tamriel 7 3, LodLists=1 with LodListsMerged=0, OBNG working tree): 503 of 515 cells looked at merged; 4961 copies with 4999 shapes became 706 shapes; 778 objects hang under the slots' nodes against 5260 without and 741 with slowLODGen's files. The worker took 0.17 to 0.24 ms a cell (worst 1.4); on the main thread the pick 0.008 ms (worst 0.08) and the swap 0.02 ms (worst 0.14). 45 shapes were kept for their properties (another shader property kind or an animated one).
- Measured (perf-jalod.txt, `--exclusive`, no other game, stand-in Dream Air, the Linux game's short OBNG.ini, one run each, CPU scene pass mean, phases "view" / "turn"): lists unmerged 6.36 / 6.15 ms; with `LodMerge=1` 3.73 / 3.79 ms; with slowLODGen's merged files (`LodListsMerged=1`) 3.57 / 3.50 ms. The frame paced at 13.9 ms in all three. So the run-time merge takes back about 2.5 of the 2.7 ms the unmerged view costs; about 0.2 ms stays against the generator's meshes (derived: its 37 more objects, and per-look groups where slowLODGen merges by texture only).
- The picture, looked at once (left eye after the head turned to the valley, one run each, LodMerge off and on): the same distant ruins, bridge, buildings and trees, the same lighting; the head stood a little differently in the two runs, so no pixel comparison.
- Travelling, measured 2026-12-18/19 (OBVR `tools/hand-scripts/lod-merge-travel.txt`: three `cow` jumps far apart, then four `setpos` steps of one cell; slot runs, full eyes): 3 of 4 runs with LodLists + LodMerge reached the end, 1162 to 1197 cells merged, none dropped; objects under the slots' nodes after each jump or step settle at 626 to 687 against 5517 to 7169 unmerged. Left-eye pictures at four places, looked at once, show the same view with and without. The path where a copy leaves a cell between pick and swap never came up.
- One hang, cause open: the fourth run (20261218-221412-slot1) stopped in the first load, house to Tamriel 7 3, for the rest of its 300 s. Read from its hang watch and tes4decomp: the main thread stood in `TES::LeaveInterior` 0x00445A10 -> `IOManager::LoadQueuedPriority` 0x00434020 (return address 0x00434145), which loops until queued tasks + post-process queue + background clones (queue and running count) are all 0; two loader threads and the clone thread were asleep. Derived: one of those counts never came down, with nobody left working on it. LodMerge had looked at no cell yet (no node in any slot), so its merging cannot have done it; LodLists was on and is not ruled out. Repeated 2026-12-19: that same first load 12 times with both on and 12 times with both off, 24 of 24 clean. No other kept run with an OBNG.log shows this stack. The hang watch writes those counts since 2026-12-19 (src/engine/diagnostics/LoaderCountsLogic.h), with the loader thread's and the clone thread's wake and pause counts, and all of it again a second later; the next such hang names the count that stays. Checked in one run with the limit set to 0.3 s (`[Probe] HangWatchMs=300`, jalod-in-out 20261219-094811-slot1): three readings during loads, the task map's count equal to the buckets' sum in all six lines, 2, 199 and 9 tasks, two of them with the main thread's wait at priority 5 and 1, the counts at 0 or moved on a second later. Corrected by it: the task manager has one loader thread, not two (read: 0x004344AC, measured: "0 of 1"). Hunted again 2026-12-19 with 4aed0c9 (the hang watch writing the counts): 30 more first loads with both routes on, one at a time, Frostpunk 2 running beside them, 30 of 30 clean. So 1 hang in 46 first loads with both routes on, 0 in 13 with both off - too few without to say whose it is. All but two of the repeats with both on drew 1024x1024 eyes, the hung run full ones.
- The loading screen that stays up after a console `player.setpos` over a cell border is not ours: the same two steps do it with LodLists and LodMerge off (20261219-090853-slot1).
- Not checked: a cell changed after its merge (stragglers merge again with the merged node as one copy, by reading - not seen in a run), memory (each merged cell keeps its own arrays; the copies' shared model arrays stay in the model cache), SteamVR and the GPU side, the Windows game. LodMerge does not need LodLists: it works on any distant cell, also from TES4LODGen's files.

## JALOD alone, nothing generated: LodMerge took no cell with the players' settings (found and fixed 2026-12-22)

The case a player has: JALOD's download (its `_far.nif` meshes, textures, FringeLOD.esp) and OBNG, no generator run. Flown as a slot without MergedLOD.esm, without `Meshes/MergedLOD`, and with the six `.cmp` files the game ships as `DistantLOD`; Nadi's Windows OBNG.ini with `LodLists=1`, `LodMerge=1` (`LodListsMerged=1` finds nothing to use). Linux, headless, stand-in Dream Air at 90 Hz, no SteamVR.

- Measured (OBNG.dll c457c824, the installed build): the lists work - 204231 placements from 45 plugins in 495 ms, 2820 slots with a node, 5640 and 5260 objects at `cow Tamriel 1 15` and `7 3`. LodMerge merged 0 of 1021 cells; every copy was kept for "property".
- Cause: `[Probe] Lighting30Kinds=1`, which the players' INI has on, prepares the far models with Lighting30ShaderProperty (vtable 0x00A9576C); LodMerge took BSShaderPPLightingProperty (0x00A91384) only. The runs of 2026-12-18 used the Linux game's short OBNG.ini, which has no such key.
- Read (tes4decomp Lighting30ShaderProperty.h/.cpp, and both vtables in the shipped bytes): the class derives from BSShaderPPLightingProperty, so flags, texture sets and tangent space stand at the same places. Slot +0x58 SetupGeometry is its own, 0x00864400: it calls 0x007DA220 and detaches the vertex colour property.
- Fix: both classes are taken, the vtable is part of the key, and the merged shape gets its own class's setup (`lm::SetupForLighting`, LodMergeLogicTest).

Measured with the fix (OBNG.dll ca60e6aa, on 594b3f2):

| | JALOD + OBNG only | slowLODGen's files, LOD routes off |
|---|---:|---:|
| objects under the slots' nodes, Tamriel 1 15 / 7 3 | 748 / 778 | 730 / 741 |
| scene pass mean, perf-jalod "view" (two exclusive runs) | 4.05 / 4.02 ms | 3.77 / 3.85 ms |
| scene pass mean, "turn" | 3.73 / 3.83 ms | 3.50 / 3.58 ms |
| frame mean | 11.12 - 11.13 ms | 11.12 - 11.16 ms |

- About 0.2 ms of scene pass over the generator's meshes; both sides hold 90 Hz. What the unmerged view costs with these settings was not measured on a quiet machine.
- jalod-view, lod-merge-travel (1197 cells merged, none dropped) and jalod-in-out (twelve loads, 1145 merged, none dropped) pass, one run each. The swap on the main thread 0.03 ms a cell, worst 0.17.
- The picture, looked at once: at Tamriel 7 3 the same ruins, bridge and trees as with the generator's files, under other clouds. At Tamriel 1 15 the first runs it could be compared with had fog; a later one is in the next section.
- Not checked: the Windows game (JALOD is not installed there), SteamVR and the GPU side, the one hang of 2026-12-18 (not seen again in these runs).

## slowLODGen's files first, OBNG where they do not fit (2026-12-22)

The rule (`LodListsMerged=1`, as shipped): a cell with a merged mesh takes the generator's file when it still says what the load order says, else the lists' rows, which LodMerge then merges. Two gaps closed:

- **The mesh is gone, MergedLOD.esm still active**: the file was served all the same (read in the code, not flown), and its one row names a mesh that is not there. Now the `_far.nif` must exist, loose or in an archive.
- **The load order moved**: a file holds form ids with the plugins' places of the generator's run, so one master more or less in front made every row of every cell unequal and all of them were dropped. Rows are now compared without the first byte (placement, angles and scale must still be the same), and what is served is written with today's ids.

Measured (OBNG.dll e2b49af1, both routes on, Nadi's Windows OBNG.ini, slot runs as above):

| Run | cells that take the generator's file | objects, Tamriel 1 15 / 7 3 |
|---|---:|---:|
| files as generated | 1872 of 1872, all the generator's own bytes | 722 / 733 |
| Enhanced Genetics Overhaul.esm and its two plugins off (MergedLOD.esm from 02 to 01) | 1872 of 1872, all rewritten | 722 / 733 |
| `Meshes/MergedLOD` missing | 0, 1872 counted as "mesh is missing" | 748 / 778 |

LodMerge touches 4 cells beside the generator's meshes (12 loose copies to 7 shapes).

Scene pass mean, perf-jalod, exclusive runs of one afternoon, "view" / "turn":

| | runs | view ms | turn ms |
|---|---:|---:|---:|
| generator's files, LOD routes off | 4 | 3.77, 3.85, 3.85, 3.92 | 3.50, 3.58, 3.54, 3.57 |
| generator's files, routes on | 2 | 3.89, 3.84 | 3.65, 3.51 |
| nothing generated, routes on | 3 | 4.05, 4.02, 4.10 | 3.73, 3.83, 3.86 |

So with the files there the routes cost nothing measurable a frame (the start 0.63 - 0.67 s against 0.48 - 0.50 without files); without them about 0.2 ms. The picture at Tamriel 1 15 in clear air, looked at once: OBNG's own merge and the generator's files show the same ruin, towers and forest.

Not caught, as before: a merged reference moved only sideways, a change that leaves the mean height's rounding, and a LOD pack updated after the generator's run (the old meshes are in its files).

## Without JALOD (2026-12-22)

Flown as a slot without JALOD's files, FringeLOD.esp, MergedLOD.esm and the merged meshes, the three `_far.nif` files JALOD had overwritten put back, the game's own `DistantLOD`; the rest of the mod list as before (44 plugins). OBNG.dll be86fa7f (24d09c5), jalod-view, one run each, both pass.

| | routes off | `LodLists=1`, `LodMerge=1` |
|---|---:|---:|
| slots with a node, Tamriel 1 15 / 7 3 | 1272 / 1741 | 2795 / 2827 |
| placed tree copies | 50 / 55 | 124 / 135 |
| objects under the slots' nodes | 550 / 512 | 220 / 230 |

- The lists find 617 distant base objects (1231 with JALOD) and 185975 placements: the far meshes and billboards of the game and of the mods (Better Cities, Unique Landscapes, Shivering Isles). The game's own lists do not know the mods, so more cells have a distant view with the routes on.
- The picture, looked at once: the city wall, towers and bridges stand in both; some trees differ, those with the routes on come from the load order; the ruin on the slope at Tamriel 1 15 is JALOD's and missing in both.
- Not checked: a game without any mods, and the frame time in this case.

## The 0.2.0 package with JALOD only (2026-12-22)

OBNG-0.2.0.zip as packed from `main` (OBNG.dll be86fa7f, the players' INI 68c0dcac with both routes on), JALOD without any generated file, one run each: jalod-view PASS (204231 placements, 629 cells merged, 520 ms at the start), jalod-in-out PASS (1145 cells merged, 0 left as they were). The picture looked at once: ruins, tower and bridge stand.

## Compressed records (2026-12-22)

A plugin may hold a record's fields compressed (flag 0x00040000). None of the plugins in Nadi's Linux game has a STAT, ACTI, TREE, WRLD or REFR like that; other load orders may. Until this change LodLists stepped over them, so such an object was missing from the distance or stood where an earlier plugin had it.

- **The format** (read in the reconstructed source, `TESFile::DecompressCurrentForm` 0x00450550): four bytes with the unpacked size, then a zlib stream that has to end inside that size; the game gives a broken one up. OBNG does the same (plugin/src/InflateLogic.h, `detail::Unpack` in LodListLogic.h), leaves a broken one out and counts it in the log.
- **Unpacker against Python's zlib:** 322049 streams, whole and damaged, no difference.
- **Lists:** copies of 111 plugins, Oblivion.esm among them, with every record of the five kinds compressed: the same lists byte for byte as from the originals (818269 placements with every base object taken as distant, 2035053 records unpacked over both passes).
- **In the game** (slot runs, JALOD only, players' INI, OBNG.dll 18d6db87, jalod-view, one run each, both pass): 204231 placements, 11460 cells and 629 merged cells with the plain plugins and with all of them compressed (1428725 records unpacked, 0 broken). The picture looked at once: the same ruins, tower and trees at Tamriel 1 15; at 7 3 the plain run had fog, so nothing to compare there.
- **Cost, reading the plugins** (111 plugins, outside the game, best of three): 645 ms before, 564 ms now with plain plugins, because each pass now steps over the records it does not use; 2270 ms with everything compressed. In the game 361 ms plain and 1442 ms all compressed (45 plugins, other runs beside it, one run each).

## What a modern engine does instead

Builds the placement of distant objects from the loaded plugins at run time (no generated `.lod` files, no merged-mesh plugin), draws equal distant meshes instanced, and streams the distant view by need instead of holding one fixed square of 55 x 55 cells. Planned for OBNG in that order after the unload (Nadi, 2026-12-18): run-time placement lists, then instanced drawing. The low-poly meshes themselves stay art (JALOD).

## Landscape LOD before launch (2026-12-28)

**Read** in Oblivion.exe 1.2.0416 (Steam MD5 cdd2f0c5eff198d4f26b7b5b54ce4930,
objdump, names from tes4decomp). TESTerrainLODQuad::BuildMesh 0x004ED320
shifts both indices left five at 0x004ED3E8 and 0x004ED3EF before calling
0x004ECC60. The LAND loader 0x004C4C80 compares VHGT at 0x004C4D41 and VCLR
at 0x004C5042. The VHGT path requests 0x448 bytes at 0x004C515D and has
a 33-count at 0x004C51C3. **Read** in the local mesh BSA, the root translation
of 60.-32.00.32.nif is (-131072,0,0), of 60.00.00.32.nif (0,0,0).
Both are NiTriStrips with a single strip. Unique Landscapes.bsa instead
supplies a NiTriShape for 60.00.32.32.nif. **Derived** from those observations
and the cell positions below, write local vertices and a root translation of
4096 times the cell origin on each axis. A single cell is 32 height intervals.

**Measured** on Steam Deck, [generator](../docs/subsystems/landscape-lod.md)
5ce272e (native Release SHA-256 d4507aabfcbff5d5dbf896825a05c7ad33343de3a3d3892e6b5135ddebb4f99b).
Class C. The grid retains every eighth LAND vertex. The tolerance is 0.01
game units at retained samples, identical shared edge heights, and at most
192 units absolute error at the centre of each 1024-unit square covered by
LAND. A centre outside that limit gets its own vertex. The independent
`tools/landscape/check.py` prefix sums compare the effective heights after
overrides and deterministic north/east ownership at shared samples. The
centre test uses the strip diagonal or its inserted vertex. A synthetic
strip test checks winding and total projected area.

| Offline input | Tiles | Samples at retained vertices | Shared edges equal | Square centres | Centre absolute error mean / p95 / max |
|---|---:|---:|---:|---:|---:|
| 11 official plugins, Tamriel 60 | 21 | 239417 | 32/32 | 234976 | 45.45 / 148 / 192 |
| Same, OblivionRD001 255242 | 1 | 1369 | none | 1296 | 30.34 / 148 / 192 |
| Deck AutoPatch profile, Tamriel | 21 | 239417 | 32/32 | 234976 | 45.41 / 148 / 192 |

**Measured** with the 11 official plugins across 60, 255242, 259409,
305567, 181732, 326381, 336426, 629781, 118972, 181496 and 346632.
All 43 tiles passed, 329335 retained samples, 322352 centres and 48
shared edges. The earlier uniform prototype on the same inputs had
64.40 / 216 / 1932 centre error in Tamriel, 121.83 / 520 / 1052 in
OblivionRD001. A first pass using each stock background independently
had unequal edge samples at 11 Tamriel joins beyond LAND. Each side
now takes the highest of the same touching stock projections before LAND.

**Measured** offline with the other worktree's finished41/preflight order
(42 entries including MOO, plus OBNG-AutoPatch.esp before MOO), base and
available plugin BSAs, Better Cities and Unique Landscapes. With Unique
Landscapes alone over Oblivion.esm, one layer in (-4,23) names
textures/landscape/chrock01.dds, absent in the tested archives.
The strict build refused the missing asset. The profile row used
`--default-missing` and reported this path. Two opacities at (23,-2)
read 1.003209 and 1.002084. Overshoots up to 1/255 clamp to 1 and
larger ones fail. A LAND without its height bit in OblivionRD003 uses
the existing distant background. **Unverified** elsewhere on those maps,
between the sample locations, and for exact shader or texture fidelity.

**Measured** with tools/hand-scripts/obng-landscape.txt, OBVR Deck runner,
exclusive parallel slots, headless, no SteamVR, Dream Air stand-in at
1536x1536 per eye and 72 Hz. Full LOD settings for eye inspection, no
`--light`. OBNG.dll 1bacda2c6b8ff0b0, OBVR.dll 16f19d0903a2b857.
Private Meshes and Textures overlays retained the Deck harness assets
and included JALOD – Oblivion Realm 1.0, Nexus 56951 file 1000047728.

- 20261228-120944-slot1 completed but the valley eye showed overlapping
  mountains in the sky and absent land under trees. Stock terrain control
  20261228-121148-slot3 had a clear valley. The first prototype had zero
  translations on every tile. Corrected 20261228-121346-slot1 had a clear
  valley. The realm destination changed from lava at (4,4) to land at (13,14).
- Final 20261228-122036-slot2 passed. Tamriel (1,15), OblivionRD001
  (13,14), Tamriel (-2,14). The left-eye valley, gate, realm and west
  pictures show terrain without the earlier overlap. The realm sight line
  was partly blocked by nearby rocks. Linux IN_ACCESS on the private
  overlay recorded 13 generated NIFs, their 26 DDS maps, four JALOD
  tower and bridge meshes and the JALOD diffuse atlas. File access alone
  does not establish visibility of each model.
- Release and ASan/UBSan CTest passed the native suite and 11 Python
  tests. Two mock Steam launches with a blocking check command created
  66 links each and left none, the second reusing 22 tiles. The real
  game scenarios used the harness overlays. **Unverified** for a real
  Steam launch through the wrapper, the 43-plugin order in game, native
  Windows, SteamVR, frame cost and GPU load. No deployment.

## Tree billboards before launch (2026-12-28)

Class C, implementation 4841c8e. [Build and launch](../docs/subsystems/tree-lod.md).
The addresses below refer to the Steam 1.2.0416 game with the repository's
expected MD5. Names use the corresponding TESObjectTREE, BSTreeManager,
BSTreeModel and SpeedTreeRT entries in the local symbol source.

- **Read** in TESObjectTREE::GetBillboardTextureFilename 0x004B9C40.
  The virtual model name is appended up to its first dot, then DDS replaces
  the extension (0x004B9C6A through 0x004B9CA0). For conventional paths
  this agrees with LodListLogic.h, DistantFile for kTree.
  **Read** at 0x004B9CB0, positive width up to 200 or positive height up
  to 350 rejects distant placement (constants 0x00A37478 and 0x00A44F64).
  **Read** at 0x004BA3C0, the square uses height and a nonpositive value
  falls back to 1400 (0x00A451D0). **Read** at 0x0055EB19 to 0x0055EB3E
  in 0x0055E850, alpha testing on, greater, reference 84, blending off.
- **Read** at 0x0055F96C, 0x0055F985 and 0x0055F9DC, the original manager
  allocates 0x58 bytes and calls 0x00560960 and 0x00560600. The former
  installs the table 0x00A654D4 at 0x005609A1. Its deleting destructor
  calls 0x00563560 at 0x00563963. The latter gets the model at form +0x24
  via virtual +0x14 (0x00560650), stores the tree at model +0x0C, calls
  ApplyBaseObject 0x00560AC0 via +0x0C, computes at 0x00560888 and calls
  CreateGeometry 0x005636E0 via +0x14 at 0x005608C3 before cleanup.
  **Derived** from those calls and the vtable, a private stack model can
  supply its own geometry consumer. No shared vtable or code is written.
  The form lookup 0x0046B250 is also used in EditorIdKeys.cpp.
- **Read** at 0x00561730, 0x005617D2 and 0x00562289, with independent
  calls at 0x005622EA, 0x00562744 and 0x00562DF3, scratch geometry uses
  0x007879A0 and 0x00787B20 around GetGeometry 0x0078C6F0 for strips
  (mask 1) and leaf cards (4). The leaf count is at +0x84 (0x00562749)
  and centres at +0x90 (0x0056276E). Texture names use 0x00786FA0,
  0x0078A890 and 0x00786FC0 at 0x0056071D, 0x00560735, 0x00560861
  and again at 0x005622FF, 0x005623BD, 0x00562DDC.
- **Measured** in quick/20261228-124743-slot1. English oak 00000B79
  seed 1 yielded 1776 wood triangles and 1586 leaf triangles. 323 wood
  vertex occurrences had nonfinite normals. Ambient lighting handles
  those. Invalid positions or UVs still fail. The earlier probe
  20261228-124642-slot1 ended before script start with no capture.
  **Unverified** cause. The successful port uses ordinary binary output
  in a new private directory and records per-form results.
- **Measured** offline at 4841c8e. The 11-plugin profile supplied all
  142 TREE winners (139 model paths), the 43-plugin profile including
  OBNG-AutoPatch all 182 (144 paths). A temporary 12th plugin over
  the first profile gave 13 existing trees distinct model names and
  added two unplaced Unique Landscapes variants under fresh names.
  It supplied the SPT, bark and leaf inputs and withheld all 15 DDS
  billboards. No authored files were changed.
- **Measured** in obng-tree-capture/20261228-125237-slot1 and
  20261228-130008-slot1 (final DLL c07059151c983706). Two cold builds
  gave byte-identical DDS for all 15. A recheck reused all 15.
  **Measured** by check_billboards.py, all 135 levels of the 256-square
  BC3 files met the class C coverage gate. Compare the number of texels
  above 84 with the exact base coverage scaled by mip area, tolerance
  0.5 texel per level. The independent square fixture covers exactly
  4096 of 128 squared at the top level and passes the same gate.
  This tests cutout coverage, not colour agreement with an artist.
- **Measured** in obng-tree-lod/20261228-125643-slot1 without the
  billboards and 20261228-125529-slot1 with them, both PASS. OBNG
  1bacda2c6b8ff0b0, 12 plugins, headless exclusive slots, stand-in
  Dream Air at 1536 by 1536 per eye and 72 Hz, normal settings for
  eye dumps. Neither run loaded the capture DLL. LodLists reported
  282 versus 297 distant bases and 117232 versus 143941 placements.
  IN_ACCESS recorded all 15 generated DDS. The ridge images at Tamriel
  (1,15) show added trees on the slope. Reads do not establish that each
  species appeared. The longer attempt 20261228-125327-slot1 lost its
  runner before collection and is excluded.
- **Measured** at 4841c8e. Native and nine Python tests passed, including
  ASan/UBSan on the native code. The instrumented baker produced the same
  15 DDS. Landscape CTest also passed. Two mock blocking launches with
  both sections enabled linked 22 NIFs, 44 terrain DDS and 15 tree DDS
  each, then removed all links. The first integration attempt exposed
  argparse consuming Proton's separator. The regression test passes it
  through unchanged. **Unverified** in a live Steam wrapper launch, on
  native Windows, with SteamVR, for frame cost or the complete 43-plugin
  profile in game. No deployment.
