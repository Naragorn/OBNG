# The 0.2.0 package against 0.1.5 (2026-12-22)

The two release ZIPs as a player gets them, each with its own INI: 0.1.5 (OBNG.dll 75457489, INI 57f2f10b) and 0.2.0
(ZIP 535f0582, OBNG.dll 18d6db87, INI 4e10d2e2, with OBNG-texconv.exe; the code of 9069d95). Everything below is
**measured** unless marked. Runs in a harness slot of their own, `--exclusive`, performance profile, OBVR 889efcdc,
single-pass stereo against the stand-in Dream Air at 90 Hz, the Linux mod list (50 lines in Plugins.txt), order
A B B A. Not covered: Windows, SteamVR, a real headset, the flat game, long play.

Work = render + update between two pose waits. Beats beside a burst of another program are left out
(tools/viblivion/beside.py). "33+" counts beats of 33 ms or more, disturbed ones included. Means of the runs' values.

| Stretch | Runs each | Work 0.1.5 -> 0.2.0 | p99 | fps |
|---|---:|---:|---:|---:|
| Fifty fighters, wave50 | 2 | 21.80 -> 18.45 ms (-15 %) | 26.3 -> 22.7 | 37.5 -> 44.6 |
| - turn | 2 | 16.74 -> 14.56 (-13 %) | 20.7 -> 18.1 | 45.0 -> 45.0 |
| - return50 | 2 | 21.43 -> 18.78 (-12 %) | 26.0 -> 22.1 | 39.8 -> 44.7 |
| - reverse50 | 2 | 17.34 -> 15.15 (-13 %) | 22.5 -> 19.3 | 44.7 -> 45.0 |
| - check50 | 2 | 18.54 -> 16.08 (-13 %) | 26.4 -> 20.0 | 43.1 -> 44.8 |
| Bruma guild hall, heading 0 | 2 | 5.02 -> 4.22 (-16 %) | 7.1 -> 5.6 | 90 -> 90 |
| - heading 90 | 2 | 3.38 -> 3.06 (-9 %) | 4.9 -> 4.2 | 90 -> 90 |
| - headings 180, -90 | 2 | 1.94 -> 1.91 (no difference) | | 90 -> 90 |
| Flight round the Imperial City | 3 / 2 | 7.54 -> 7.46 (no difference) | 16.4 -> 15.8 | 82.1 -> 82.7 |

- The fight: every 0.2.0 run is below every 0.1.5 run in every window. The worst single frame is no better (32 -> 38 ms
  in wave50).
- The flight's 33+ beats: 19, 21, 24 with 0.1.5 and 11, 9 with 0.2.0. Few runs, so a lead and not a claim for players.
- Market District, AI on, weather fixed, 4 runs each, standing still: 4.41 8.29 4.60 4.25 against 4.07 4.92 4.10 7.53.
  One run in four is nearly twice as slow on either side, cause unknown (who stands in view differs). No difference shown.
- Market District with the AI off: -15 % and -10 % in two headings, none in the other two. That scenario does not fix
  the weather, and the eye pictures show sun in one run and fog in another: **not usable** as a gain. Anvil: no difference.
- Eye pictures of both packages at guild-y0, market-y0, market-y90 and anvil-y0, looked at side by side: no fault in the
  0.2.0 pictures.
- Two fast travels with a busy loader (obng-fast-travel-busy): both arrive. OBVR's lod-merge-travel with JALOD only:
  PASS, 1197 cells merged. The fast travels again with JALOD only: 4 loads, 4 done. OBVR's jalod-in-out with JALOD only
  (six times in and out): PASS, 10 loads, 10 done, 1145 cells merged. These four runs were not timed.

## A crash on the flight, in both versions

One of five flights with each version ended in an access violation, 2:22 and 2:21 into the game, between leg-5 and the
flight's end. EngineCrashFixes was in both with all 8 fixes installed; FreedListedActor logged no case.

- 0.1.5, 20261222-195712: 0x005E1DD9 in `Actor::GetRunsInLow` 0x005E1DB0, return address 0x00673CB4 in
  `UpdateHighProcesses` 0x00673C10. The base form came back null for Character 000C535F.
- 0.2.0, 20261222-201929: 0x0067425E in `ProcessLists::UpdateMiddleHighList` 0x00674200, reading the form flags of the
  item just taken from the list. The item is 0x0000000A and the next pointer 0 (**read** from the registers).
- **Derived:** the second is a list node that was freed and used again, not a freed actor. Both walks take the next node
  before they update the actor, so an update that frees the next node leaves them on it. FreedListedActor
  watches the actor's destructor and cannot see a freed node.
- **Measured (six flights of 0.2.0 with a probe, 21:07 - 21:11):** the game's loading thread takes actors out of the low
  list while the main thread walks it, 12 times in three of the flights; none crashed. The way there, from the return
  addresses: `TESSaveLoadGame::LoadForm` 0x004637C0 -> `Actor::LoadGame` 0x006022F0 -> `MobileObject::LoadGame` 0x00659C90
  -> `Actor::MovetoMiddleHigh` 0x005F1B50, and `TESWorldSpace::LoadCell` 0x004F1630 -> `TESSaveLoadGame::InitForms` ->
  `Actor::FinishInitLoadGame` 0x00602A70 -> `Actor::MovetoMiddleLow` 0x005EBB30, both into
  `ReferenceProcessList::RemoveReference` 0x0067B320, which frees the node. It waits for nobody (**read**). The probe
  notes return addresses in Oblivion.exe only, so it cannot show a frame of OBNG's.
- **Measured (a test build that holds the removal until the node is the walk's next one):** with the game's own code two
  of two flights crashed, at 0x00673C6E in the low walk with the item 0x0000000A and the next pointer 0 - the values of
  the 0.2.0 crash. With the fix none of two did, over 48 and 52 such meetings (both left a false
  crash report: the fix's log read past the thread's stack; gone in f980982). Two plain flights with the fix passed.
- **Derived:** this is the cause of the 0.2.0 crash, and of the 0.1.5 one too (there the node went to a cell's reference
  list). It is the engine's fault; the fix is EngineCrashFixes' `ProcessListWalk`, not a change in OBNG.
- **Measured (22:01, OBNG.dll replaced by an empty DLL, dual pass):** the same test build without the fix crashes without
  OBNG too, at 0x00673C6E with the item 0x0000000A and the next pointer 0, at the first such meeting. With the fix's
  last build (f980982) one more forced flight, 41 meetings, and one plain flight passed.
- One in five on each side shows no regression, and is far too few to exclude one.

## Repeat

`artifacts/accept-0.2.0-20261222/` (not in Git): `fly.sh <old|new> <plan>` flies one run, `TIMED=1` alone on the machine,
`calm.py` prints the table. The flight needs its capture to start 44 s after the game (58 in the scenario file is timed
for the game without OBNG: the capture then begins 9 - 10 s into the flight and the run fails).

The crash: `plans/crash.txt` is the flight without its `Performance` lines, so it needs no machine of its own;
`crash-noobng.txt` is the same with `SinglePassStereo=0` and without the line that expects OBNG's stereo.
`watch.sh <tag> <key> <runs>` flies it in parallel slots with EngineCrashFixes (key 1 fix, 2 probe, 0 off; `DLL=` another
build, `SIDE=old|new|none`, `PLAN=`), `last-series.sh` is the final series. The test build that forces the case:
`cmake -DECF_LIST_WALK_STRESS=ON` in EngineCrashFixes, `tests/harness/ListWalkStress.h`. Look at `CrashLogger.log` even
when a run passes: that is how the fix's own false report was found.
