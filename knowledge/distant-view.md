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

## What a modern engine does instead

Builds the placement of distant objects from the loaded plugins at run time (no generated `.lod` files, no merged-mesh plugin), draws equal distant meshes instanced, and streams the distant view by need instead of holding one fixed square of 55 x 55 cells. Planned for OBNG in that order after the unload (Nadi, 2026-12-18): run-time placement lists, then instanced drawing. The low-poly meshes themselves stay art (JALOD).
