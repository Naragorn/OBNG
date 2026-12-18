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
- Not looked at: the picture (a headless run's frame is black). Not handled: compressed records (none among these 46 plugins; counted and logged), a load order whose tie of equal file times the game breaks differently (unverified how the game breaks one).

## Where the unmerged distant objects' time goes (2026-12-18)

- Read (`ModelLoader::PlaceDistantLOD`, ModelLoader.cpp:1145): every placement is its own clone of the far model as a BSFadeNode (the LOD fade range set), attached under the slot's node, prepared by `BSShaderManager::PrepareObject` and marked with the lighting property's flag 0x2000.
- Measured (OBVR's profiler samples of the two perf-jalod runs above, tools/re/pass-shares.py): the scene pass grows in every part at once - Oblivion.exe 1.18 to 2.30 ms, D3D9.DLL 0.80 to 1.37 ms, OBNG.dll 0.31 to 0.69 ms a frame. The functions that grow most: BSShaderAccumulator::IsGroupingAlphas 0x007AA380 (0.03 to 0.17 ms), the accumulator's Sort 0x007AA550 (0.02 to 0.12), RenderAlphaTestPassList 0x007F8DB0 (new in the list, 0.09), the constant uploads (ApplyConstants, SetDefinedConstant) and SetRenderState. So the extra time is draws, and they run through the accumulator's alpha-test list.
- Measured (`[Route] DrawInstancing=2` with its summary, valley view, lists on): 359 records a frame in the pass lists it watches, 90 of them waiting, 40 instanced draws a frame - the distant objects are not among them. DrawInstancing hooks RenderPassList 0x007AC9A0 and knows SLS2003's and the one pass's programs only.
- Derived: winning the 2.9 ms back means an instanced path for the alpha-test list's records with the far models' programs (which programs: not read yet), with the fade alpha per copy. Not started. The comparison run with slowLODGen's files under the same census did not fly (the machine was held by another session's exclusive runs).

## What a modern engine does instead

Builds the placement of distant objects from the loaded plugins at run time (no generated `.lod` files, no merged-mesh plugin), draws equal distant meshes instanced, and streams the distant view by need instead of holding one fixed square of 55 x 55 cells. Planned for OBNG in that order after the unload (Nadi, 2026-12-18): run-time placement lists, then instanced drawing. The low-poly meshes themselves stay art (JALOD).
