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
| A creature's body parts joined ([findings](../../knowledge/asset-optimizer.md#body-parts-joined-at-load-2026-12-27)) | on `main` and on for players (2026-12-27), not installed; run in the game: 2.2 ms a frame less with fifty zombies in view; 1.8 ms less in VR with fifty of OblivionWalkers' walkers (stand-in headset) | `JoinBodies` |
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

## Large archive reads at full update rates on Deck, 2026-12-29

**Measured.** read_maps 20261229-031229-slot1. Exclusive desktop,
1280x800, 506 s [six returns](../../knowledge/memory-and-address-space.md#six-market-returns-with-full-update-rates-on-deck-2026-12-29)
3e50d96396b5ca35, full-rate checked INI 73d83567723b3444, PaletteRows=2,
summaries every five seconds. Private timing build 23683ea5615e2ca8
from 2d2c25d, run from 7c01e3f. The script finished, only the usual
headset assertion failed with VR off. Diagnostic run, no frame rate
comparison. No cache or archive substitution added.

**Read.** The instrumented ReadBig in ArchiveInflate.cpp records QPC
at entry, after Gather (allocate packed input, copy prefix, read rest),
before the whole decode and on return from Unpack. The middle cost
includes destination selection. A bounded array records successful
main thread calls. The summary emits lengths, stream checksum and
FNV-1a of up to 32 leading packed bytes. Match each interval to the
first desktop frame end at or after entry, rejecting a different end
interval for the return. Class a pair as menu if either endpoint has
the flag. This also covers boundaries.

**Measured.** 3,534 large files, 1,275.3 MB, 4,641.4 ms summed across
threads, zero refusals. All 485 main thread records matched the last
summary and the frame clock. All used a direct destination. Thus
there is no game allocation for the expanded bytes in this sample.
Times in ms, total / mean / maximum.

| Phase | Files | Gather | Select destination, total | Decode and check | Whole call |
| --- | ---: | --- | ---: | --- | --- |
| Before ready | 23 | 1.17 / 0.05 / 0.28 | <0.01 | 15.46 / 0.67 / 2.06 | 16.62 / 0.72 / 2.24 |
| Menu or its boundary | 462 | 34.97 / 0.08 / 2.27 | 0.06 | 441.21 / 0.96 / 9.79 | 476.24 / 1.03 / 12.05 |

**Measured.** The latter occupy 13 frame intervals. None of these
large reads on the main thread fell wholly in active play. 95 distinct
signatures matched the four packed archive indices, ten signatures
with multiple candidate names. The 12.05 ms event matched just
`textures/menus/map/world/cyrodiil_resized.dds`. Two other unambiguous
matches in `textures/menus/loading`, `loading_background.dds` and
`load_in_game_default.dds`, accounted for 12 and 14 decodes, 41.44
and 19.65 ms respectively. The 390 later occurrences of signatures
took 385.27 ms including input preparation.

**Read.** MenuTextureKeepLogic.h explicitly excludes loading pictures
and the learning gate observes play. These two recurring images
contradict the earlier one-use assumption for this particular trip.
The route still avoids retaining every large loading screen.

**Derived.** Simulate least-recently-used eviction on this main thread
trace, insert on the second occurrence, charge both packed and expanded
bytes and sum only avoided decode time. A budget of 8 / 16 / 24 / 32
MiB would give 14 / 87 / 301 / 333 hits worth 11.46 / 88.81 /
282.73 / 309.57 ms for the whole run before copying, comparison,
bookkeeping or memory pressure. A signature is for measurement only.
Reuse would require validating the actual bytes. Keep this cache out
of the 32-bit process. **Unverified.** Net load gain, behavior with
loose texture overrides and costs in other cells or on Windows.

### Validate the archive buffers before decode, 2026-12-29

**Read.** In the existing ArchiveInflate guard, adding the four-byte
size prefix to a 32-bit length could wrap. BigOf checked bytes held
against the full member length but not against buffer capacity.
CompressedArchiveFile::ReadF 0x0042C6F0 reads the capacity at +0x0C
and data pointer at +0x18 at 0x0042C7D7..DA and stores the byte count at
+0x10 at 0x0042C7E8. The fields agree with the constructor 0x0042D6D0
and the PC1.2.1 file layout. The other affected caller is TESFile
0x00450550 through 0x0045068B.

**Derived.** Class A maintenance 457a0a8. Check the room before
subtracting the prefix and validate nonzero disjoint ranges including
the one-past cursor and x86 signed pointer distances. Decline a missing
source for the unbuffered remainder, allow a fully buffered file
without a further read. Reuse the game's existing inflate path on
refusal. A null z_stream goes to zlib directly. Make the main thread ID
shared with reader threads an atomic diagnostic, with no change to file
ordering. The ArchiveInflate switch stays at 0 off, 1 compare, 2 route.

**Measured.** Replaying the new numeric boundary cases against the
previous 2d2c25d decision functions exposed 14 incorrect admissions.
No invalid range was dereferenced. InflateTest passed in 32 bits and
under 64-bit ASan and UBSan after the correction. GCC required
explicit grouping of two table expressions under warnings as errors.
An independent 32-bit count of the four local archives consumed all
2,055,316,571 compressed bytes in 41,419 members and produced
3,730,126,851 bytes with valid stream checksums. This count differs
by one from the December 22 inventory and is not an output comparison.

**Measured.** Live differential on aa06a5a, arena_probe
20261229-033250-slot1, DLL 118ed0cf38f3f754, ArchiveInflate=1. The
last summary recorded 1,696 whole small archive members, 2,912
records and 400 large members checked with the game's own zlib,
zero differences, zero refusals. The 1,934 partial calls use the game
and are outside this comparison. The script finished with only
the desktop headset assertion missing. **Unverified.** No malformed
archive issue observed in play. These checks do not prove that the
game handles a broken file safely after fallback.
