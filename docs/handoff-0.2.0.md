# Handoff: OBNG 0.2.0, JALOD without a generator, and the flight's crash (2026-12-22)

Nadi stopped here on 2026-12-22. Nothing is running and nothing is half done; what is left is listed under "Open".

## Where things stand

- **JALOD plus OBNG, nothing generated:** done, on `main`, on for players (`LodLists=1`, `LodMerge=1`). Files made with
  slowLODGen go first wherever they still match the mods. Without JALOD the lists still follow the active mods.
  Findings and measurements: [distant view](../knowledge/distant-view.md), from "JALOD alone, nothing generated" on.
- **0.2.0:** not published, no tag. Text, list of changes and publishing steps: [the draft](github-release-0.2.0.md).
- **0.2.0 against 0.1.5 on Linux:** fights 12 to 15 % less work a frame in stereo, nothing measured got slower.
  All numbers and what was not covered: [the check](../knowledge/release-0.2.0-check.md).
- **The crash on the flight:** the game's own fault, also without OBNG. Fixed in EngineCrashFixes (`ProcessListWalk`,
  on its `main` since 3893137). OBNG needs no change. What the engine does there:
  [threads](../knowledge/threading.md#the-loading-thread-changes-the-actor-lists-while-the-main-thread-walks-them-2026-12-22).

## Open

1. **Windows.** Neither JALOD with OBNG nor the 0.2.0 package was played on Windows or with SteamVR. On 2026-12-22 the
   Windows game had no JALOD. Get `main`, install JALOD, play; `OBNG.log` says what the lists and the merge did.
2. **Build the package again.** The checked ZIP (535f0582, code of 9069d95) is older than `main`: `ArchiveInflate` and
   `JoinBodies` came after it and are on for players. The check does not cover them. Repeat at least the fight and the two travels.
3. **Publish 0.2.0:** Nadi's decision. Nexus first, GitHub last (the GitHub release triggers the players' notice).
4. **EngineCrashFixes 0.3:** `ProcessListWalk` is in neither game, not run on Windows, its cost is not measured, and
   0.3 is not packed. Its list is in that repository's `docs/nexus.md`.
5. **Unexplained:** in the Market District one run in four is nearly twice as slow, with either version.

Nadi's word is needed to copy anything of this into the games for the Windows test ("Noch nicht", 2026-12-22) and to
publish.

## Material on the Linux machine, not in Git

`~/Projects/OBNG/artifacts/accept-0.2.0-20261222/`: both packages (`old/`, `new/`), the plans, all runs with their logs,
the builds of the fix (`ecf-builds/`), and the scripts named in the check under "Repeat".
