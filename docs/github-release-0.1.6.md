# GitHub release 0.1.6 (draft, open for more fixes)

Not published, no tag. Branch `release-0.1.6`, based on `v0.1.5` (62f3728). Only fixes go in, the notice about a
new version, the news, the sharper water reflections, the crash report, the frame limit and the precise clock, none of the
other new work on `main`. The player INI is that of 0.1.5 plus `[Updates] CheckForUpdates=1`, `[Fix] WaterReflectionMapSize=1024`,
`[Display] FrameLimit=0`, `[Display] PreciseFrameClock=1` and `[Log] CrashReport=1`.

Publish on Nexus first and on GitHub last. From this version on, the GitHub release is what makes the players' games
announce the next one. 0.1.5 and older have no such check, so 0.1.6 itself is announced to nobody.

| Change | Release | Origin | Evidence |
| --- | --- | --- | --- |
| Crash and cut-short save when the game saves while a cell is being unloaded (since 0.1.1) | 87fa707 | 5c6503e, `claude/save-while-cell-held` | `knowledge/background-loading.md` on that branch, 2026-12-30 |
| Low FPS near people, with or without Reloaded E3 (since 0.1.5) | ccdc9c8, on a33cede | 0d95585 on `claude/reloaded-head-repack`, 32bdfe2 on `main` | `knowledge/other-plugins-code-patches.md` on that branch, "the managed head buffers"; without E3: [the Oak and Crosier](../knowledge/skinned-vertex-streams.md#heads-packed-again-in-015-without-reloaded-e3-2026-12-31) |
| Distant grass missing or popping in when the camera turns | f8e08c7 | 5dd21fc, `main` | [Grass](subsystems/grass-fade.md#keeping-grass-in-place-through-a-turn) |
| Followers go on past the player after a mod teleports them (in every version since 0.1.1) | 4f432e7 | made here, 6b6bd49 on `main` | `docs/performance-backlog.md`, "A follower that a script puts beside the player" |
| Notice in the main menu when a newer OBNG is out | fec8e50 | 0bb8639, `main` | `plugin/src/UpdateNotice.cpp`, [the message box](../knowledge/main-menu-xml.md#a-message-box-over-the-main-menu) |
| Our news in the main menu, each shown once | f169fc3 | made here, on `main` as 146bec6 | [how to write one](news.md), `plugin/src/NewsLogic.h`, the checks below |
| Water reflections at 1024x1024 instead of the game's 256x256 | b8f22e2 | made here, on `main` as 04b7457 | [the size on the flat screen](../knowledge/water-reflections.md#the-size-on-the-flat-screen-measured-obng-2026-12-31) |
| A crash writes its address, registers and return addresses into `OBNG.log` | 2928e68 | made here, on `main` as f16468e | `plugin/src/CrashReport.h`, the checks below |
| Light and shadow flicker on large surfaces in rooms with many lights, as the player walks or turns | 8ed1372 | made here, on `main` as c41af45 | [the rule must not follow the view](../knowledge/lighting-passes.md#the-rule-must-not-follow-the-view-found-and-measured-2026-12-31) |
| Parallax walls flicker without their texture near people (since 0.1.1) | 6845697 | made here, on `main` as f6badf7 | [the depth bias left over](../knowledge/lighting-passes.md#the-depth-bias-left-over-probe-lighting30depthreset-built-and-measured-2026-12-31) |
| A frame limit, off by default | 87647c5 | made here, on `main` as 63270c8 | [a frame limit](../knowledge/frame-clock.md#a-frame-limit-built-in-obng-and-measured-2026-12-31) |
| Uneven movement at a steady frame rate, and a game that runs too fast above 64 FPS, from Windows' tick of 64 steps a second (the "64 Hz bug", the game's own) | 2d00004 | made here, on `main` as 9c0678c | [the precise clock](../knowledge/frame-clock.md#the-precise-clock-in-obng-built-and-measured-2027-01-01) |
| A freeze after slow loading screens or Alt+Tab was missing from `OBNG.log`, and no entry said when it was (since 0.1.1) | e4d5e8b | made here, on `main` as 6c7e6ba | [a pause, a loading screen or a freeze](../knowledge/frame-clock.md#when-no-update-step-comes-a-pause-a-loading-screen-or-a-freeze-read-and-measured-obng-2026-12-31) |
| Many of OBNG's parts stay off when Oblivion Stutter Remover loads before it (since 0.1.1) | 325a058 | made here, on `main` as 6242f3a | [beside Stutter Remover](../knowledge/frame-clock.md#beside-oblivion-stutter-remover-4137-and-other-limits-read-and-measured-2026-12-31) |
| With Self Shadows on, an actor's armour and eyes lost the shadow of what lies close above them (since 0.1.1) | 6129b29 | made here, on `main` as b568def | [the one-pass shadow's distance](../knowledge/lighting-passes.md#the-one-pass-shadows-distance-probe-lighting30shadowbias-built-and-measured-2026-12-31) |

The first two rows are on `main` too since 2026-12-31 (0218808 and 1bdcf8b). a33cede brings `VolatilePack=2`; the player INI
keeps 1. `[Fix] GrassAllAround` is on without a line in the INI, so it also reaches players who keep theirs. So are
the notice, the water reflections, the crash report and the precise clock.

## To add a fix

1. Commit it on this branch by itself, naming the commit it comes from. Add a row above and a line to the text below.
2. Run the unit tests and a run in the game for that fix.
3. When the list is closed, repeat the package checks with the final DLL and record the checksums here.

## Looked at, not in

- Issue 4, the crash after Exit Game at Oblivion.exe+33A5E8. **Read:** the last of the 54 passes of
  `Lighting30Shader` (0x00B473D0) is released by the C runtime's exit, after the pass pool (0x00B42044) is gone. Only
  the shader's destructor (0x007FAF20) empties that array, so something still holds the shader when the game quits.
  **Derived:** `Lighting30Kinds=1` puts far more geometry on that shader than the game does. **Measured:** a plain quit
  (`qqq`) after a load ends cleanly with 0.1.5, with it and `Lighting30Kinds=0`, and without OBNG, one run each.
  What holds the shader is not known, so there is no fix yet.
- `TrackingBones` (ba14607) and `WavGuard` (2bcab56, 8cbba0a) on `codex/obng-engine-modernization`: guards for faults
  of the game itself, in work there, their cases not seen in play.

## Package checks

Interim, 2026-12-31, at 4f432e7 (OBNG.dll SHA-256 prefix d4a4e214a695f7f7), Linux on the Steam Deck. 96 engine and 75
plugin tests pass. `tools/release/package.py` builds the ZIP, its INI was 57f2f10b94718d7c as in 0.1.5 then.

**Measured** in OBVR's harness, flat, the players' INI with a shorter summary interval, one run each. Only the
followers' runs are with this DLL; the others are of 2026-12-30, at f8e08c7 (291c51503d465650) or before, and not
repeated:

- Saving while a cell is held, with a test-only trigger on the same source: 11 held cells finished before a save, no
  crash, all 12 saves whole. The same trigger on 0.1.5 crashed in three runs of three. Three more runs before the last
  fix went in: 38 held cells, no crash.
- Seven fast travels round the Nibenay Basin with an autosave each time: all seven returned, no crash.
- Reloaded E3, Bruma's chapel with twelve people more (at ccdc9c8): 0 packs into managed buffers, 7,809 left to the
  game in the last window. 0.1.5 had 6,652 in 5 s there.
- Without E3, the Oak and Crosier with three people in view (2026-12-31, OBNG.dll 5742cfc78e5dfd96): 0 packs into
  managed buffers, about 7,200 left to the game in 5 s. 0.1.5 had about 6,000 there.
- Grass, `obng-grass-max` without its profiler, the same DLL with `GrassAllAround` 0 and 1: 27 to 76 patches while
  turning against a steady 134.
- A running actor put beside the player from out of sight, eight times a run: it went on by up to 57 units at once
  before the fix and by 5.5 to 7.4 with it. This DLL ran the same scenario to its end without a crash.

The update notice, 2026-12-31, at fec8e50 (bf1960906bf0639f, a build before the rebase over e4fef97, which changed only
this draft): 96 engine and 76 plugin tests pass. **Measured**, one run each:

- With the 0.1.5 player INI and `PretendLatest=0.2.0` the box opened over the main menu. OK closed it (button 0), Skip
  this version wrote `0.2.0` to `OBNG-update-skip.txt`. A start with a version skipped was checked on `main` only.
- With the new INI the real question to GitHub answered "latest release v0.1.5, running 0.1.6 - up to date".
- Beside Engine Refinements 1.1.0-beta, Market District then Anvil: both installed, the script ran to its end.

The water reflections, 2026-12-31, built on f89584a (OBNG.dll 5742cfc78e5dfd96): 96 engine and 77 plugin tests pass.
**Measured** on the Deck, 29 runs with sizes from 256 to 4096, all but one flat, no crash; the 0.1.5 player INI gets 1024; OBVR's
own 2048 stays. 1024 costs 0.1 ms of GPU time and under 0.1 ms a frame. Beside Oblivion
Reloaded E3 3.6.0mc and E3 Extended 1.0.0-beta its own size stays (512 and 1024), no crash. Not tried: a lost device
(Alt+Tab in full screen on Windows).

The crash report, 2026-12-31, built on 6e5cc10 (OBNG.dll 8f21e8c3caeebf5f, the later commit changes a comment only): 96
engine and 78 plugin tests pass. **Measured** on the Deck, flat, one run each, with a test plugin that crashes the game:

- A report each for a write to nothing on the main thread and on another one, a read inside the game's own code
  (named as `007077FF`), a jump to a wrong address, a C++ exception, four threads at once (one report), a crash 2 s after
  loading and before the first update step, and a crash in play with a save loaded.
- With OBNG alone, without OBVR: the game's C runtime sets its filter 0x00992800 over OBNG's after the plugins have
  loaded. OBNG sets its own again at the first update step, and the report came.
- A crash filter of another plugin still gets the crash, whether it calls the one before it or not. OBVR wrote its own
  report as well. A fault put into the report on purpose ended the report early and the crash still went on.
- The 0.1.5 player INI has it on; `CrashReport=0` writes nothing. An ordinary run with a cell change wrote no report.
- Not reported: a stack overflow. The game hung there until the run's time was up, with OBNG and without it.
- The free addresses in it are too low under Wine; on Windows they are not checked.
- The build at 2928e68 (2f0234b917b797d0) repeated the crash in the game's code without OBVR and the ordinary run.

The flickering light, 2026-12-31, at 8ed1372 (OBNG.dll bdc45309defb0ddb): 96 engine and 78 plugin tests pass. **Measured** on
the Deck, flat, filmed walks through Benirus Manor and Rosethorn Hall, no crash:

- 0.1.5's rule hands 20 and 28 geometries to the game's own passes and takes 10 and 28 back. This build hands 11 and 14
  over, each once, and takes none back. The ceiling and the stone under the fire look as with the game's own lighting.
- Rosethorn Hall flickers only with a shader package whose plain program draws seven lights. The Deck's draws eight, so
  the walk there ran with `Lighting30MostLights=7`. Not seen on a card that gets such a package.
- The cost in rooms with many lights is not measured.

The parallax walls, 2026-12-31, at 6845697 (OBNG.dll 038f3bff013cca7d, with every fix above): 97 engine and 78 plugin tests
pass. **Measured** on the Deck, flat, the players' INI, the tutorial's cell beside a guard, one run each, no crash: over
twelve places and over six the walls keep their texture, the picture jumps only with the camera (41 and 21 times). Without
the reset, on a build before the flickering light's fix, 458 times over the same six. Not tried: parallax mods.

The frame limit, 2026-12-31, at 87647c5 (OBNG.dll 35fcd32c9c4ebb09): 97 engine and 79 plugin tests pass. **Measured** on
the Deck, flat, one run each, no crash: 60 and 120 hold beside Oblivion Display Tweaks 1.3, with its default INI and with
D3D9Ex, 60 also with Engine Refinements, Engine Tweaks and Reloaded E3 Extended on top. An earlier build held them alone,
beside vertical sync and beside MangoHud's own limit, the lower of two counted. With OBVR's stand-in headset it stands
aside. Not tried: Windows, a real headset.

The precise clock, 2027-01-01, at 2d00004 (OBNG.dll 6ddc09993b100f46): 98 engine and 82 plugin tests pass. **Measured** on the Deck,
flat, one run each, no crash, with a test plugin that gives the game Windows' 64 steps a second: at 144 FPS the game ran
8 % too fast before and runs right now, at 60 FPS the frames are 2.0 ms off on average before and 0.00 now. It works beside
OBVR, Display Tweaks and Stutter Remover, each alone and all three together, and with OBVR's stand-in headset. Not tried:
Windows itself, a real headset.

A plugin at the main loop's call before OBNG, 2026-12-31, at 325a058 (OBNG.dll bc431825d20d20b3): 97 engine and 80 plugin
tests pass. **Measured** on the Deck, flat, one run each, no crash: with Oblivion Stutter Remover 4.1.37 loaded first, all
15 of OBNG's step hooks and the frame limit work, before none did; loaded behind OBNG, with a limit of its own and
together with Display Tweaks as well. Not tried: Windows, Mod Organizer 2.

The hang watch, 2026-12-31, at e4d5e8b (OBNG.dll 31ee4461bcc7600e): 97 engine and 79 plugin tests pass. **Measured** on the Deck, flat,
the players' INI, one run each, no crash: a freeze after three slow loading screens, and one after two pauses behind
another window, are in the log with their time and length; with 0.1.5 both are missing. A loading screen held for 66 s is
in it as well, after three slow ones, and leaving the game during a loading screen makes no entry. Not tried: Windows.

The self shadows, 2026-12-31, at 6129b29 (OBNG.dll afb194c41bc6e7ab, with every fix above): 98 engine and 79 plugin tests
pass. **Measured** on the Deck, flat, the players' INI, one run each, no crash: with Self Shadows on, a shoulder plate's
shadow on the mail and the eyelid's on the eye are there as in the game, with Shadow Filtering off and at its highest,
their edges as soft as with the highest. What the sun lights stays within 0.6 % of the game, and an actor's shadow on a
table, the floor and the wall is as before. The hard patches on faces come with the option, without OBNG too. Not tried:
Windows, a headset.

The news, 2026-12-31, at f169fc3 (OBNG.dll 058619e90075530a, with every fix above): 98 engine and 81 plugin tests pass.
**Measured** on the Deck, flat, the players' INI, one run each, no crash:

- News alone: the box opened, OK closed it, and the next start with the kept `OBNG-news-seen.txt` had none.
- News and an update: the update, at the next start the news, at the third the update again.
- The longest text (600 characters) with the 0.1.5 player INI fits the screen at 1280x720. `CheckForUpdates=0` asked
  for nothing.
- The real GitHub: "up to date" and no news, because there is no `news.txt` yet. A test build with a wrong address for
  the release and this repository's README as the news: the first failed (12007), the second still arrived whole (11,532
  bytes) and was turned down.

The files out of `dist/OBNG-0.1.6.zip` (11b76931a41244bb) repeated the news alone and the real GitHub.

Not tried: Windows, a headset, a `news.txt` on GitHub itself.

**Unverified.** Windows, SteamVR and a headset, the FPS gain near people on Windows, with and without Reloaded E3, the
cost of the grass with other mods' grass settings, and the follower mods themselves (Vilja, CM Partners and the like).

## The text

## OBNG 0.1.6

If you're updating from 0.1.5, replace `OBSE/Plugins/OBNG.dll`. You can keep your existing `OBNG.ini`.

- Fixed a rare crash while saving. It could happen when the game saved, for example with an autosave, just as OBNG was unloading an area with several people or creatures in it. The save being written was cut short. Older saves were not affected.
- Fixed low FPS near people, with or without Oblivion Reloaded E3 (since 0.1.5). If you set `VolatilePack=0` because of it, you can set it back to 1. Thanks to KillerHell for the report.
- Distant grass now stays in place when you turn the camera. Before, patches could be missing at the edge of the view and pop in. To turn this off, add `GrassAllAround=0` under `[Fix]` in `OBNG.ini`.
- Fixed followers overshooting you when a mod teleports them to you while they are running to catch up. Thanks to ElderScrollsFan001 for the report.
- Fixed walls and other surfaces with parallax textures flickering and losing their texture up close when a person or creature was nearby. If you set `Lighting30Kinds=0` because of it, you can set it back to 1. Thanks to papayoyos for the report.
- From now on a message box in the main menu tells you when a newer OBNG is out. If there is other news about OBNG, it is shown there too, each only once. OBNG asks GitHub when the game starts and sends nothing about you or your game. To turn both off, add `CheckForUpdates=0` under `[Updates]` in `OBNG.ini`.
- Reflections on water are sharper. The game renders them at 256x256 on every PC, OBNG now uses 1024x1024. On a 4K screen, try `WaterReflectionMapSize=2048` under `[Fix]` in `OBNG.ini`. 0 brings back the original. If you use Oblivion Reloaded, its own `WaterReflectionMapSize` in `OblivionReloaded.ini` counts instead. Thanks to TheDragonborn99 for the suggestion.
- If the game crashes, OBNG now writes where it happened into `OBNG.log`, so a report can be looked into without a crash logger. A crash logger still works as before. To turn it off, add `CrashReport=0` under `[Log]` in `OBNG.ini`.
- If the game freezes for more than ten seconds, `OBNG.log` now says when it was and, if the game went on, for how long. Slow loading screens and switching to another program no longer use up the three freezes OBNG writes down per game start. Thanks to ElderScrollsFan001 for the log that showed this.
- Fixed shadows with the video option Self Shadows. On armor, clothes and eyes, the shadow of something close above was missing, for example a shoulder plate's shadow on the chest. If you set `Lighting30Kinds=0` because of it, you can set it back to 1. The hard dark patches this option puts on faces are Oblivion's own.
- Fixed light and shadow flickering on ceilings, walls and floors in rooms with many lights, for example in the dining room of Benirus Manor and at the fireplace in Rosethorn Hall. If you set `Lighting30Kinds=0` because of it, you can set it back to 1. Thanks to Tiwaz1992 for the report.
- New: a frame limit. Set `FrameLimit=60` (or 72, 120, any number from 20 to 1000) under `[Display]` in `OBNG.ini`. If you keep your old `OBNG.ini`, add both lines at its end. It is off by default. In VR it does nothing, the headset sets the pace there. It works beside Oblivion Display Tweaks; for a limit above 140, set its `iMaxFPSTolerance` to your limit plus 60. Thanks to falloutnut194567 for the suggestion.
- Fixed the "64 Hz bug", the same one `bFix64Hertz` in Oblivion Stutter Remover is for. On Windows, the game's clock moves only 64 times a second, so movement could stutter even at a steady frame rate, and above 64 FPS the game ran a little too fast. OBNG now gives the game the exact length of every frame. It works beside Oblivion Display Tweaks and Oblivion Stutter Remover, and you can leave their own fix on. To turn it off, add `PreciseFrameClock=0` under `[Display]` in `OBNG.ini`.
- Fixed many of OBNG's improvements staying off when another plugin, such as Oblivion Stutter Remover, was loaded before OBNG and hooked the same place in the game.

For a new installation, use Oblivion 1.2.0.416 with [xOBSE](https://www.nexusmods.com/oblivion/mods/37952) 22.13 or newer. Install `OBNG-0.1.6.zip` with your mod manager or extract it into Oblivion's `Data` folder. Launch through xOBSE.

Please include `OBNG.log` from the Oblivion folder when [reporting a problem](https://github.com/Naragorn/OBNG/issues). If you have already started the game again, the log of the crash is in the folder `OBNG-logs`.
