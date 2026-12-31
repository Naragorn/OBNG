# Nexus Mods page for OBNG

Everything the upload form asks for, ready to paste (the layout of OBVR's `docs/nexusmods-page.md`). The description
is BBCode in `docs/nexus-description.bbcode`. Written 2026-11-30 for the first release, 0.1.0, and rewritten
2026-12-06 for players on a normal screen too (OBVR ships OBNG for VR players already) and measured again 2026-12-08
(the build with OblivionPerfFix's fifteen routes, the mod list at 101 plugins); the texts were brought up to the
flight's work of 2026-12-09 that evening (the stutters, the new parts, the files OBNG leaves, 109 plugins - the
Linux runs load the Windows list's 101 and 8 more). The checklist at the end records the first release work.
The [live page](https://www.nexusmods.com/oblivion/mods/56922) has since been edited separately.
On Nexus the maintainer is dzzjj, on GitHub Naragorn: a comment there that addresses dzzjj is meant for this project.

The full-plugin benchmarks come from `tools/release/` (below). The Lighting 3.0 comparison uses separate
[runs with OBNG active on both sides](../knowledge/lighting-passes.md#lighting-30-comparison).

## General

| Field | Value |
| --- | --- |
| Game | Oblivion (the 2006 game, not Remastered) |
| Name | `OBNG - Oblivion Next Generation` |
| Category | Utilities (where xOBSE and OBVR's page are; "Performance Optimizations" if the form offers it) |
| Language | English |
| Version | 0.1.0 (`plugin/VERSION`) |
| Author | Naragorn |
| Classification | not adult |

**Short description** (shown on the mod card; two sentences at most):

> Makes the original Oblivion faster and takes the stutter out of travelling: 89 - 90 fps in VR towns where it was
> 45 - 81, and 33 - 48 % more frames on a normal screen. An xOBSE plugin, nothing to set up, free and open source.

## Description (BBCode)

For the **Lighting 3.0** update, keep the live page's other edits. In the editor's BBCode view, copy the
Lighting 3.0 section from [the template](nexus-description.bbcode) between **What you get** and **Numbers in VR**.
Also add the lighting bullet in **What you get** and update the one about lights in **How it does that**.
Preview the links after the images are on GitHub. The side-by-side link opens the README at the comparison.

For the donation links, copy the **Support the work** section from the same template to just above **Thanks to**.
Its crypto link opens the README's section, so that has to be on `main` first.

## Files tab

| Field | Value |
| --- | --- |
| File name | `OBNG 0.1.0` |
| File version | 0.1.0 |
| Category | Main Files |
| Main Vortex file | yes |
| Description | Extracts into Oblivion's Data folder: OBSE/Plugins/OBNG.dll, OBNG.ini and the GPL license. Needs xOBSE; for VR also OBVR 0.3 or newer. |
| Archive | `dist/OBNG-0.1.0.zip`, built by `python3 tools/release/package.py` (after `tools/build-plugin.sh --no-deploy`) |

The archive has the game-relative folders and no parent folder. `package.py` refuses a DLL older than its sources and
a player INI with a development switch on, and writes the linker map and the SHA-256 sums beside the archive.

## Requirements tab

| Requirement | URL | Note |
| --- | --- | --- |
| Oblivion Script Extender (xOBSE) | https://www.nexusmods.com/oblivion/mods/37952 | 22.13 or newer; pick it from the Nexus list so it links |
| OBVR | https://github.com/Naragorn/OBVR | for VR only: 0.3 (beta 9) or newer; link OBVR's Nexus page once 0.3 is on it |

Official DLC requirements: none. **Mirror:** GitHub Releases, https://github.com/Naragorn/OBNG/releases.

## Permissions tab

GPL-3.0, so "Write your own (custom)" with this text in "Author's instructions" (final 2026-12-20):

> OBNG is licensed under the GNU General Public License v3.0. You may use, modify, redistribute and build on it under
> the terms of that license: keep the license and the copyright notice, publish the source of any modified version
> you distribute under the same license, and say what you changed. No further permission is needed and none will be
> refused. Source: https://github.com/Naragorn/OBNG

Third-party content: yes - minimp3 by lieff (CC0), built into OBNG.dll.

**File credits** (final 2026-12-20; the same list is in `README.md` and, as BBCode, in the description's "Thanks to"):

> - The [xOBSE](https://github.com/llde/xOBSE) team, for the script extender OBNG plugs into.
> - LTSharpe, for [OblivionPerfFix](https://github.com/LTSharpe/OblivionRemasteredPerformanceFix) (MIT): several of OBNG's fixes follow ideas from it, and the test flight is its benchmark route.
> - lieff, for [minimp3](https://github.com/lieff/minimp3) (CC0), the voice decoder.
> - surdno, for [tes4decomp](https://github.com/surdno/tes4decomp-public), a reference for the engine's names and layouts.
> - Everyone who tested OBVR's betas and sent logs.

**Donation Points:** opted in.

**AI disclosure** (tag "AI-Generated"; the text of 2026-12-20):

> I'm a senior software developer and used AI as a tool to analyse the original game and write the code. The architecture, the priorities and the decision what ships are mine. Rebuilt functions have automated tests, and those that must behave exactly like the original are checked against it. An automated test harness also starts the real game, plays scripted scenes such as towns, rides and flights, and checks the logs for errors. The fps and stutter numbers on this page come from such runs, with and without OBNG. Every part can be switched off in the INI. Source code and engine notes: https://github.com/Naragorn/OBNG

## Media tab

For the Lighting 3.0 gallery, upload the four unedited [captures](lighting-30/) in pairs. Use the captions
below to keep the setting visible when players switch between images. OBNG is active in all four.

| File | Caption |
| --- | --- |
| [prison-0.png](lighting-30/prison-0.png) | Prison with four extra lights · Original lighting (Lighting30Kinds=0) |
| [prison-1.png](lighting-30/prison-1.png) | Prison with four extra lights · Lighting 3.0 (Lighting30Kinds=1, default) |
| [camp-0.png](lighting-30/camp-0.png) | Gold Road camp with HDR · Original lighting (Lighting30Kinds=0) |
| [camp-1.png](lighting-30/camp-1.png) | Gold Road camp with HDR · Lighting 3.0 (Lighting30Kinds=1, default) |

The other media come from `tools/release/` and live in `artifacts/release/` (outside Git).

| What | File | From |
| --- | --- | --- |
| Chart: frames per second | `charts/fps.png` | `tools/release/charts.py` |
| Chart: time for one frame | `charts/frame-time.png` | the same |
| Chart: frames per second over a run, a place each | `charts/trace-<place>.png` | the same |
| The same three for the normal screen | `charts/fps-flat.png`, `charts/frame-time-flat.png`, `charts/trace-flat-<place>.png` | the same (MangoHud's frame log) |
| Videos: without and with OBNG side by side, real time; under each picture the frame rate, the frame time, the stutters counted since the film began (frames of 33.3 ms or more) and the longest frame | `video/<place>.mp4` (VR), `video/<place>-flat.mp4` (normal screen); places harbour, market, flight, waterfront (the VR flights are 55 s from 3.5 s after the start: OBVR's recorder films 60 s at most; the flat flight is 89 s from 3 s after the start, past the harness's own picture of the window, the flat Waterfront 86 s). The four VR films were cut again on 2026-12-15 from the same takes: the side with OBNG ran 1.3 - 3.1 s behind the other (knowledge/scripted-flights.md); the films before are in `video/before-sync-fix-20261215/` | `tools/release/make-video.py` (upload to YouTube, link in the Videos tab) |
| Screenshots, 1920 x 1080 | `pictures/*.jpg`: `day-*` from 2026-12-08 (docks-a, docks-b, docks-set, market-a, market-c; market-b and market-set left out for a pale face close to the camera, the road's pictures look into a rock, ready, done, end and the travel marks are loading screens), `harbour-*` the harbour at night from 2026-11-30 | `tools/hand-scripts/obng-release-pictures.txt`, the films' first pictures cut to 16:9 (`tools/release/pictures.py`) |

Nexus shows the first picture as the thumbnail and the first five without scrolling: a screenshot first (the harbour or
the Market District), then `fps.png`, `frame-time.png`, two more screenshots. Nexus discourages text on screenshots;
the charts are charts, the screenshots stay clean.

## Documentation tab

- **ReadMe**: the description's Requirements, Installing, Uninstalling and Found-a-bug sections as plain text.
- **Changelog**:

  > 0.1.5 — Fixed missing sounds when rapidly opening and closing gates, stretched faces with Oblivion
  > Reloaded E3, and dark or missing water reflections near Bawn. Also fixed a memory leak in the optional
  > menu cache. Updating from 0.1.4 only requires replacing OBNG.dll.

  > 0.1.4: fast travel no longer ends in a loading screen that never closes. It could
  > happen when the game was still loading something at the moment of the travel. Only OBNG.dll has changed.

  > 0.1.3: works beside Oblivion Reloaded - two parts of OBNG that exchange the game's shaders stay off by themselves
  > while Reloaded is loaded. MenuFileCache is off for now: one player's game crashed at the first loading screen with
  > it, the cause is not found yet. Let the new OBNG.ini replace the old one.

  > 0.1.2: with HDR on, rocks, forts, tents and creatures in the sun are no longer too dark. A
  > horse and its rider no longer jump forward when the rider gets off. Music starts when it should: the title music
  > was silent while the logo video ran, and a new track could come seconds late.

  > 0.1.1: fixes a crash at the first loading screen with Mod Organizer 2, when OBNG is installed in the game's own Data
  > folder and a font comes from a mod in MO2. OBNG.log now names a font the game cannot find.

  > 0.1.0: first release of OBNG by itself, for VR and for a normal screen. The build that OBVR's betas have shipped
  > since beta 9, with what came since: the culler also works where windows, bars or water are in view, and things
  > at the edge of the view no longer flicker; wandering NPCs look for furniture once a frame instead of each of them
  > every frame, and one that cannot reach its spot no longer holds up the others; copies of the same object are drawn
  > together with the one-pass lighting too; short waits when people come into view, when an area is left, when a
  > menu opens and when the game saves are spread over frames or left out; a millisecond of sleep the game took in crowds is left out; a crash at
  > about one game start in twelve on Windows is fixed. Against stutter while travelling: the sounds of a new area
  > start a few a frame and its lights come on a few frames later; a torch or weapon an NPC draws, the first message box and the picture of a spell effect are kept ready from the second
  > session on; a pause the game took before it moved its cells is asked for ahead; the archives' file lists stay in
  > memory; a search through all distant trees at every cell border is left out; other plugins' log lines no longer
  > make the game wait for the disk; less memory held for body textures.

## Videos

One film a place and screen, 1920 x 1080 at 60 frames a second, 21 to 92 s, no sound. For YouTube:

- VR titles: `Oblivion (2006) in VR: Anvil harbour with Better Cities, without and with OBNG` (and
  `... Imperial City Market District ...`, `... a flight round the Imperial City ...`).
- VR description:

  > The original Oblivion in VR with OBVR, the same walk filmed twice: without OBNG on the left, with it on the right.
  > Played in real time - each picture stays as long as it stayed in the headset. Under each side: frames per second
  > and the time the game needed for a frame, measured in that run. Picture size of a Pimax Dream Air (4036 x 3376 an
  > eye) at 90 Hz, a load order of 108 plugins, view distances at the top, Ryzen 7 7800X3D and RTX 4090. The film
  > shows the right eye.
  > OBNG: (the Nexus link)

- Normal screen titles: `Oblivion (2006) on a normal screen: Anvil harbour with Better Cities, without and with OBNG`
  (and `... Imperial City Market District ...`); the flight: `Oblivion (2006) on a normal screen: a flight with 55 stutters without OBNG, 0 with it`
  (the film's own counters at its end).
- Normal screen description:

  > The original Oblivion on a normal screen, the same walk recorded twice: without OBNG on the left, with it on the
  > right. Played in real time, 2560 x 1440, no frame cap. The numbers in the corner are MangoHud's: frames per second
  > and the time of a frame. A load order of 108 plugins, view distances at the top, Ryzen 7 7800X3D and RTX 4090.
  > OBNG: (the Nexus link)

## How the numbers are made

- `tools/release/measure.sh <round> [place ...]` runs each place twice through OBVR's harness: once with OBNG.dll
  moved out of the game (OBVR draws each eye by itself) and once with the deployed OBNG.dll and the player's settings.
  90 Hz, the Dream Air's picture size, the Windows mod list and the Windows game's view distances, no SteamVR (a
  stand-in headset), each run alone on the machine. As Nadi plays: without the Walkers DLL (the block runs inside
  `tools/without-plugin-dll.sh OblivionWalkers.dll`; its ESP stays, as on Windows).
- `FLAT=1` runs the normal screen: OBVR loaded (the harness lives in it) but drawing nothing, the game in its own
  window at 2560 x 1440 without a frame cap, MangoHud logging every frame. The side without OBNG moves OBNG.dll out as
  in VR.
- `tools/release/no-obvr-start.sh` starts the game with OBVR.dll moved out, as a player on a normal screen has it, and
  looks at it from outside (gamescope's screenshots, xdotool's clicks): whether OBNG loads and the game plays without
  OBVR. The harness cannot drive that game, so it measures nothing.
- The block of 2026-12-08 (OBNG.dll e026e7f6, main ed35592, 101 plugins): `artifacts/release/block-20261208.sh` - VR and
  flat, harbour, market and ride twice each, the four films, the pictures. The flat ride is left out: the flat
  camera's pitch is not level, the collision-free flight leaves the ground (`runs-superseded.txt`). The flat runs
  report FAIL for the stand-in headset's check only, which a flat run cannot pass.
- The flight (2026-12-08, the same build): `tools/release/make-flight-script.py` writes
  `tools/hand-scripts/obng-profile-ic-flight.txt` from the route of OblivionPerfFix's benchmark (LTSharpe, MIT,
  `bench/scenarios/showcase.json`: up the Niben, once round the Imperial City island over Lake Rumare, 246,000 units
  in 111 s, 18:15, clear); `tools/release/measure.sh <round> flight`, twice for VR and flat. Flown without collision at
  one speed, steered by the scripted head, the run speed made independent of the character (a mod of the list resets
  the attributes after the load); all eight runs passed the route's five check points within 2,400 units. The
  stretch is the first 90 s (OBVR's capture ends there). Without OBNG every run has one frame of 830 - 880 ms, with
  it the longest is 54 - 56 ms. Runs with `OBNG_WITHOUT_PLUGINS="Basic Primary Needs.esp"` (the hour is set).
- The flight on 2026-12-09 (knowledge/cell-change-hitches.md, the three sections of that day): a stutter is a
  frame of 33.3 ms or more between the marks `flight` and `leg-5` (`artifacts/release/flight-profile/count.py`); a
  flight beside a foreign process of 15 % of a core or more is not counted (`tools/foreign-load.py`). The text's "0
  to 4 with OBNG" are the seven quiet flights with the whole load order (0, 2, 2, 2, 3, 4, 4), "0 to 2 without
  Maskar's Oblivion Overhaul" the eleven quiet ones with that plugin left out (three of the last five with none) - flown with
  test builds and probes of that day, not with the release build. `tools/hand-scripts/obng-profile-ic-flight-quiet.txt`
  is the flight without the marks' eye pictures inside the stretch (the stutter at 18.5 s is the harness's picture
  at the mark leg-1); the last measurement uses it.
- 0.1.0 built again on 2026-12-15 (Nadi's yes) with one route more, `[Route] EquipReloadOnce`
  (knowledge/equip-animation-reload.md): OBNG.dll md5 21498992, sha256 9ad066d1..., in both games and in
  `artifacts/release/dist/OBNG-0.1.0.zip` (sha256 0ec335a4...). The numbers on this page are from OBNG.dll 40845074
  and were not measured again; the new build was held against them with the runs of
  `artifacts/release/deployed-20261215-runs.txt` (quiet machine, power profile `performance`): the Imperial City
  flight 88.6 fps and no stutter (the page: 89 fps, 1 and 0), the Waterfront flight 89.5 and 89.6 fps in VR and 272
  and 275 flat, the market 89.4 - 89.7 fps. In the market the stutters in the counted stretches were 6, 0, 0, 0 with
  the new build and 0, 2, 2, 0 with the old one flown in turn that day (0 and 0 on 2026-12-11): the market varies
  that day with either build - two of the old build's long steps stand in an actors' alarm (CallforHelp) -, so no
  difference between the builds is shown. The description got one line for the route.
- The measurement with the whole load order, 2026-12-11 by day (OBNG.dll 40845074, main 8cd0a0a, Engine Crash Fixes
  ace040ec, Frame Fixes 1.1): `artifacts/release/block-20261209.sh`, two rounds a place in VR and flat
  (`artifacts/release/runs.day-20261211.txt`). Towns 44 - 62 fps without OBNG, 87 - 90 with; the flight's stutters a
  run: without OBNG 99 and 140, with it 1 and 3; flat 44 and 44 without, 0 and 0 with. The description's "1 to 3
  stutters with Maskar's Oblivion Overhaul" is from it. Every run with OBNG was quiet by `tools/foreign-load.py` (two disturbed ones flown
  again); the runs without OBNG write no load log. A desktop session (Citrix) ran beside the whole block, and the
  game's sound went to a null sink. Three of the day's seven VR flights crashed on the leg back after the measured
  stretch, near 61700 / 8300, one of them without OBNG - a heap fault of the game with this load order, to be fixed
  in Engine Crash Fixes.
- The last measurement, 2026-12-11 in the evening, without Maskar's Oblivion Overhaul (Nadi's call; the same
  build): `artifacts/release/block-nomoo-20261211.sh`, two rounds a place in VR and flat, the films and the pictures,
  every run with `OBNG_WITHOUT_PLUGINS` naming that plugin (108 plugins; the runs that set the hour leave Basic
  Primary Needs out too). Every description number is from it (`artifacts/release/numbers.json`,
  `tools/release/stutters.py`). The flight's stutters a run: without OBNG 114 and 108, with it 1 and 0 (in VR flown again on 2026-12-15, see the checklist: 112 and 108, 1 and 2); flat 43 and
  35 without, 0 and 0 with. The harbour's save does not load without that plugin (a crash at 0x007D22D5, with and
  without OBNG), so the harbour starts from the harness's save and is placed by the console
  (`tools/hand-scripts/obng-profile-anvil-harbour-nomoo.txt`, `obng-release-film-harbour-nomoo.txt`: the same spot
  and heading, 22:00, clear weather) - its numbers do not compare with the harbour's of earlier measurements. Flown
  again: the market without OBNG, round 2 (the city watch walked up and opened a dialogue, which pauses the world -
  in 6 of the 33 market runs of two days, the cause not found), the harbour with OBNG, round 2 (gh ran beside it),
  the flat harbour film without OBNG (the game crashed at 0x0078C56C during the film, without OBNG). Every run with
  OBNG was quiet by `tools/foreign-load.py`; the film runs show their own recorder's ffmpeg after the film. No flight
  crashed on the leg back that evening (56 runs).
- The flat films and their recorder (2026-12-11, late): the first flat films of that evening showed a stutter with
  OBNG that the measuring flights do not have. Measured on the flat flight with OBNG: without a recorder 385 fps and
  no frame of 33.3 ms; with `tools/release/flat-record.sh` on gamescope's stream at the game's size (2560x1440)
  118 - 270 fps and 1 to 4 stutters in each of eight takes; with gamescope's output at 1280x720
  (`PATH=tools/release/film-gamescope:$PATH`, the game still renders 2560x1440) 354 - 358 fps, but one frame of 150 -
  280 ms in two of three takes while the recording (2.2 GB a flight) went to the game's disk, then 94 % full; with
  the recording written to memory (`/dev/shm`, moved to the disk after the run) 379 and 386 fps and no long frame in
  two of two. So the films are taken with both, and the towns' flat films now show the gain the measurement has
  (before: 104 against 115 fps in the harbour, both sides slowed by the recorder). Unverified: that the disk's
  fullness was the cause - no take on the emptier disk was flown. The takes used: `flatfilm/<place>-<side>-nomoo2`
  and `-nomoo4` (`artifacts/release/flatfilm2-nomoo-20261211.sh`).
- The blocks of 2026-12-06 (OBNG.dll 55d6a486, main 13ff34e), superseded: `artifacts/release/block-20261206.sh` (VR, the
  market and the ride, the VR films, the pictures), `block2-20261206.sh` (the flat runs and films of the market),
  `block3b-20261206.sh` and `block4-20261206.sh` (the harbour again: the save's player was over-encumbered since the
  mod list of 2026-12-02 and stood still; the scenarios now empty its inventory). The runs used are listed in
  `artifacts/release/runs.txt`; the ones left out, with the reason, in `runs-superseded.txt` (the runs of 2026-11-30
  with older builds, the flat runs without a MangoHud log, the harbour's runs without a walk, a film that crashed).
- `tools/release/beats.py` counts a run's frames at OBVR's pose wait; `tools/release/charts.py` writes
  `artifacts/release/numbers.json` and the charts.
- With `RECORD=36 RECORD_WIDTH=960` the same driver films `tools/hand-scripts/obng-release-film-<place>.txt`;
  `tools/release/make-video.py` puts the two films side by side, each picture shown for as long as its frame was on
  the headset, with that run's own frame rate under it.
- The normal screen's films: `artifacts/release/block2-20261206.sh` (and block3b for the harbour) runs the flat game on the film scripts with
  MangoHud's overlay drawn large, while `tools/release/flat-record.sh` records gamescope's stream beside it (the
  harness's own recorder films only OBVR's eye); `tools/release/make-video.py --flat <rec without>,<rec with>` puts
  both recordings side by side from the same hand script mark, each picture at its own time, with that run's numbers
  from MangoHud's frame log under it (MangoHud's own overlay in the corner is too small to read in the film).

## Publishing checklist

- [x] The flight measured again with the release build and the quiet script, VR and the normal screen, without and
      with OBNG (2026-12-11, in the evening without Maskar's Oblivion Overhaul; the runs with OBNG quiet by `tools/foreign-load.py`).
- [x] Nadi's call (2026-12-11): everything is measured and filmed without Maskar's Oblivion Overhaul.
- [x] Nadi's call (2026-12-11): the description keeps its sentence on that mod (1 to 3 stutters with it).
- [x] The VR flight flown again for the page (Nadi 2026-12-15: "ja neu"), the capture from 1.7 - 2.0 s before the
      flight's start on both sides, OBNG.dll 21498992 (`artifacts/release/flight-again-20261215.sh`; two quiet flights
      a side, three more beside the terminal's `gh` calls not counted): without OBNG 80.0 and 79.5 fps, 112 and 108
      stutters, longest frame 856 ms; with OBNG 88.7 and 88.6 fps, 1 and 2 stutters, longest 33.3 and 77.8 ms. No
      stutter with OBNG in a flight's first 3.4 s. The runs of 2026-12-11 (80.1 and 80.4 fps, 114 and 108; 88.9 and
      88.8 fps, 1 and 0, measured from 3.1 - 3.4 s after the start with OBNG) are in `runs.txt` as `late-capture-`.
      `numbers.json` and the charts were drawn again from `artifacts/release/runs.page.txt` (`runs.txt` without the
      Waterfront, which is no place of the page); the ones before are `numbers.before-flight-again-20261215.json`
      and `charts-before-flight-again-20261215/`. Only the flight's numbers changed; every other VR place is still
      measured with OBNG.dll 40845074. The description's line says "once or twice" now (it said "once or not at all");
      its list of numbers still had the old flight's "0 or 1" and 33 ms, corrected 2026-12-19.
- [x] The stutter line of every text (Nadi 2026-12-19): "0" for the normal screen, "99 % fewer" for VR. Normal
      screen: 0 stutters in both flights with OBNG (and in both harbour and both market runs). VR: all 18 measuring
      flights with OBNG of 2026-12-11 and 12-15 counted again (`stutters.py --times`): 0 stutters in 4, 1 in 10, 2 in
      3, 3 in 1, so 1.06 a flight against 110 without (the mean of the two quiet flights, 112 and 108). Two of the 18
      are OBNG.dll 40845074 and begin 3 s late, the rest 21498992; eleven flew under the hitch watch, some beside
      `gh`. 9 of the 18 have the stutter at 22.1 s, the harbour's grid move. The charts do not count stutters.
      The VR film of the Waterfront shows 0 with OBNG, its measuring flights had 1 to 3: no text claims 0 there.
- [ ] Open: two of the day's five flights with OBNG have one update of 60 - 64 ms (45.2 s in
      `obng-profile-ic-flight-quiet/20261215-154217`, 69.3 s in `-162451`), which the flights of 2026-12-11 did not
      have. Looked for that evening with ten more flights under the hitch watch: it did not come again
      (knowledge/scripted-flights.md). 2 of 16 flights with OBNG.dll 21498992 have it; cause unverified.
      From 2026-12-15 on `tools/release/measure.sh` flies every VR run with OBNG under the hitch watch, so the
      next one names its code (`WATCH=0` turns that off).
- [ ] Somebody has listened to an area with many sounds with SoundAttachSpread on (they start up to 0.2 s late).
- [ ] Nadi has played the release build in the headset on Windows (the build of the last measurement, in both games).
- [ ] The normal screen on Windows without DXVK: not tested (Linux runs use DXVK under Proton); Nadi's call whether
      the page goes out for normal screens before a short test there.
- [x] The normal screen without OBVR.dll in the game (2026-12-18, `tools/release/no-obvr-start.sh` with `LOAD_SAVE`,
      `artifacts/release/no-obvr-20261218-1927`): the Linux game with the release's OBNG.dll (md5 21498992) and
      player INI, OBVR.dll and the Walkers DLL moved out, the Windows mod list. A test-only xOBSE plugin
      (`tools/release/load-save-plugin`) asked the main menu's console for the save - the mouse and the keys do not
      reach the headless game. The save loaded (an interior, drawn right), the game went on to the open land by
      `cow Tamriel 7 3` and ran there with the HUD up and the world moving for about two minutes, 250 s in all, no
      crash, OBNG.log normal. Not covered: a `coc ICMarketDistrict` asked after it did not take place (not looked
      into), a played session of any length, Windows. The flat numbers above were measured with OBVR.dll loaded and
      not drawing (the harness lives in it). Two runs before it (`-1915`, `-1921`) loaded the save too and stood
      under a mod's "Quest added" box, which pauses the world; `CloseAllMenus` closes it, `ClickMenuButton "#4"
      1001` does not.
- [ ] Decided: which OBVR the page points to. OBVR's Nexus page is at 0.2.2, which has no single pass; OBNG needs
      0.3 (beta 9) or newer.
- [ ] `tools/build-plugin.sh --no-deploy`, then `python3 tools/release/package.py`; the archive's OBNG.dll is the one
      deployed and played.
- [ ] A GitHub release 0.1.0 with the same archive (the mirror).
- [ ] Videos uploaded, their links in the Videos tab and in the description.
- [ ] Draft created; short description and BBCode pasted; preview checked.
- [ ] Files, requirements, permissions, media as above.
- [ ] Publish. Then add the Nexus link to README.md.

What is left for the version after: `docs/after-0.1.0.md`.
