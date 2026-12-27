# Mod files: what OBNG improves while loading

[Master roadmap](../master-roadmap.md) · Evidence: [asset-optimizer.md](../../knowledge/asset-optimizer.md)

OBNG does at load, for every mod, what players otherwise do by hand with tools
(PyFFI, texture optimizers, TES4Edit's cleaning). No mod file is changed.
Nadi decided that this is done for all mods, even where one list gains little.

## Where it stands (2026-12-22, handoff)

Nadi stopped the work here on 2026-12-22. Nothing is running. Two routes are
built and tested outside the game. **Neither has run in the game.** Both are
off, not on `main` and not installed.

| Part | State | Switch |
|---|---|---|
| Mipmaps for textures without them | on `main`, installed | `AssetOptimizer` |
| PyFFI's steps for meshes | on `main`, installed | `MeshMerge`, `MeshTidy`, `MeshCollision` |
| Packed archives and records | on `main`, installed | `ArchiveInflate` |
| Deleted references hidden | built, unit tests pass, game check open | `DeletedReferences=0` |
| Large uncompressed textures from DXT copies | built, checked with the real converter, game check open | `CompressTextures=0` |
| A creature's body parts joined ([findings](../../knowledge/asset-optimizer.md#body-parts-joined-at-load-2026-12-27)) | built on `claude/join-creature-bodies` (2026-12-27), run in the game: 2.2 ms a frame less with fifty zombies in view; 1.8 ms less in VR with fifty of OblivionWalkers' walkers (stand-in headset); off | `JoinBodies=0` |
| Records identical to their master | not built | none |

**Branches.** `claude/texture-compress` holds both open routes. It contains
`claude/deleted-references`, which has the first one alone. This page and
the findings are on `main`; code, tests, scenarios and the check script are on
the branch only.

**Installed in both games** since 21:14: OBNG.dll `b3a285a66af99d24`, code of main
693f72b. Its backup is `artifacts/backups/obng-before-archive-inflate-20261222-211352`
(Linux machine only). Windows had not been played with it.

**Tests.** The branch, with main of 22:10 merged in, builds and passes 124 engine tests
and 80 plugin tests (2026-12-22, OBNG.dll `12483bd6f9a5bf14`).

## Next step: the game check

The other sessions share the machine: agree on a slot first, and copy nothing
into the game folders while they run. No timing is measured, so other load
beside it does no harm.

```
git switch claude/texture-compress
tools/build-plugin.sh --no-deploy
tools/asset-routes-check.sh build-assets/check
```

The script writes the INIs from the Windows game's own, runs four slots side by
side (about 4 minutes, an estimate) and prints the verdicts and log lines. Its INI part was
tried; **the runs themselves were never started**, so the scenarios may
need a correction too.

| Run | Must be seen |
|---|---|
| 0, 1, 2: `obng-deleted-references.txt` | No crash. In 2 nothing that a plugin deletes is visible. In 1, "hidden since" tells whether the game itself brings such objects back later |
| 3: `obng-compress-textures.txt` | The log names copies used. The crystals look the same before (originals) and after (copies) |

Compare pictures with `tools/eye-compare.py <run a> <run b>`; look at them too.
Run 3's before and after are in one run, so they are compared by eye. The ids in that
scenario are for the Linux mod list. If the slot's
`LocalAppData/OBNG/DXT-v1` already has the copies, the first picture is no original.

Not covered by the script: loading a savegame made without `DeletedReferences`
and a second load inside one session. Do both before it goes on.

**Then, for each route that is clean:** a row in `re/ledger.md` (class C, with the
tolerance), the line in `plugin/OBNG-player.ini` (`DeletedReferences=2`,
`CompressTextures=1`, a short text for players), a line in
[the 0.2.0 draft](../github-release-0.2.0.md), merge to `main`, install in both
games with backups of both.

## How the two routes work, and their weak points

**DeletedReferences.** A plugin marks an object of its master as deleted. The
route hides an object that exists already and cuts its link to an enable
parent, as TES4Edit's "undelete and disable" does. If the object comes later, with its cell,
the form id is kept and the object is hidden then. A later plugin that brings
it back wins. Actors that exist already stay with the game's way.
Most of the 589 records found are trees, rocks and the developers' test
rooms, so few crashes are to be expected from it on this list. Addresses and
the engine's behaviour: [the findings](../../knowledge/asset-optimizer.md#the-route-deletedreferences).

**CompressTextures.** A texture is compressed once in the background and used from
its next load on, if the copy is within 36 dB of the original.
[Numbers](../../knowledge/asset-optimizer.md#the-route-compresstextures). It saves graphics memory; no gain in fps is expected.
Open points in the code:

- The cache folder has no size limit, and copies of removed mods stay.
- Only the top level is compared, not the mipmaps.
- Normal maps use the same 36 dB. A limit by angle (2 degrees) was counted, not built.
- The key is computed on the thread that loads the texture: 5.8 ms for the
  largest (22 MB), and the copy is read from the disk there. The effect on a cell
  change is not measured.

## After that, in Nadi's order

1. **Body textures in the background.** The first try crashed in Blockhead.dll. Read its
   hooks before another try:
   [backlog](../performance-backlog.md), section "2026-12-09: the flight round the Imperial City".
2. **Distant terrain without an extra tool.** Distant objects are done
   (`LodLists`, `LodMerge`), see [distant-view.md](../../knowledge/distant-view.md). The terrain is not begun.
3. **Grass.** `GrassChunkIndex` is built and off. Two flights with it crashed for an unknown
   reason: [cell-change-hitches.md](../../knowledge/cell-change-hitches.md), 2026-12-10.

Records identical to their master (at least 424 on this list) come after these; TES4Edit
removes them, and they can undo another mod's change.
