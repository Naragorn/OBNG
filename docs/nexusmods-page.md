# Nexus Mods page for OBNG

Everything the upload form asks for, ready to paste (the layout of OBVR's `docs/nexusmods-page.md`). The description
is BBCode in `docs/nexus-description.bbcode`. Written 2026-11-30 for the first release, 0.1.0; nothing is published
yet - the checklist at the end says what is open.

The numbers on the page come from `tools/release/` (below); when a build changes them, run the measurement again and
change the description's list with it.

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

> Makes the original Oblivion run about twice as fast in VR with OBVR: 90 fps in towns where it was 45.
> An xOBSE plugin, nothing to set up, free and open source.

## Description (BBCode)

`docs/nexus-description.bbcode`, pasted into the editor's BBCode view. It uses `[size]`, `[b]`, `[list]`, `[list=1]`,
`[*]` and `[url=...]` only.

## Files tab

| Field | Value |
| --- | --- |
| File name | `OBNG 0.1.0` |
| File version | 0.1.0 |
| Category | Main Files |
| Main Vortex file | yes |
| Description | Extracts into Oblivion's Data folder: OBSE/Plugins/OBNG.dll, OBNG.ini and the GPL license. Needs xOBSE and OBVR 0.3 or newer. |
| Archive | `dist/OBNG-0.1.0.zip`, built by `python3 tools/release/package.py` (after `tools/build-plugin.sh --no-deploy`) |

The archive has the game-relative folders and no parent folder. `package.py` refuses a DLL older than its sources and
a player INI with a development switch on, and writes the linker map and the SHA-256 sums beside the archive.

## Requirements tab

| Requirement | URL | Note |
| --- | --- | --- |
| Oblivion Script Extender (xOBSE) | https://www.nexusmods.com/oblivion/mods/37952 | 22.13 or newer; pick it from the Nexus list so it links |
| OBVR | https://github.com/Naragorn/OBVR | 0.3 (beta 9) or newer; link OBVR's Nexus page once 0.3 is on it |

Official DLC requirements: none. **Mirror:** GitHub Releases, https://github.com/Naragorn/OBNG/releases.

## Permissions tab

GPL-3.0, so "specify my own permissions" with this text:

> OBNG is licensed under the GNU General Public License v3.0. You may use, modify, redistribute and build on it under
> the terms of that license: keep the license and the copyright notice, publish the source of any modified version
> you distribute under the same license, and say what you changed. No further permission is needed and none will be
> refused. Source: https://github.com/Naragorn/OBNG

- Third-party content: minimp3 by lieff (CC0), built into OBNG.dll. Everything else is OBNG's own.
- Credits field: the "Thanks to" section of the description.

## Media tab

All of it is made by `tools/release/` and lies in `artifacts/release/` (not in Git):

| What | File | From |
| --- | --- | --- |
| Chart: frames per second | `charts/fps.png` | `tools/release/charts.py` |
| Chart: time for one frame | `charts/frame-time.png` | the same |
| Chart: frames per second over a run, a place each | `charts/trace-<place>.png` | the same |
| Videos: without and with OBNG side by side, real time, the frame rate under each picture | `video/<place>.mp4` | `tools/release/make-video.py` (upload to YouTube, link in the Videos tab) |
| Screenshots, 1920 x 1080 | `pictures/*.jpg` | `tools/hand-scripts/obng-release-pictures.txt`, the eye pictures cut to 16:9 |

Nexus shows the first picture as the thumbnail and the first five without scrolling: a screenshot first (the harbour or
the Market District), then `fps.png`, `frame-time.png`, two more screenshots. Nexus discourages text on screenshots;
the charts are charts, the screenshots stay clean.

## Documentation tab

- **ReadMe**: the description's Requirements, Installing, Uninstalling and Found-a-bug sections as plain text.
- **Changelog**:

  > 0.1.0: first release of OBNG by itself. The build that OBVR's betas have shipped since beta 9, with what came
  > since: the culler also works where windows, bars or water are in view, wandering NPCs search for furniture once a
  > frame instead of each of them every frame, and a millisecond of sleep the game took in crowds is left out.

## Videos

One film a place, 1920 x 1080 at 60 frames a second, about 30 s, no sound. For YouTube:

- Title: `Oblivion (2006) in VR: Anvil harbour with Better Cities, without and with OBNG` (and
  `... Imperial City Market District ...`).
- Description:

  > The original Oblivion in VR with OBVR, the same walk filmed twice: without OBNG on the left, with it on the right.
  > Played in real time - each picture stays as long as it stayed in the headset. Under each side: frames per second
  > and the time the game needed for a frame, measured in that run. Picture size of a Pimax Dream Air (4036 x 3376 an
  > eye) at 90 Hz, 73 mods, view distances at the top, Ryzen 7 7800X3D and RTX 4090. The film shows the right eye.
  > OBNG: (the Nexus link)

## How the numbers are made

- `tools/release/measure.sh <round> [place ...]` runs each place twice through OBVR's harness: once with OBNG.dll
  moved out of the game (OBVR draws each eye by itself) and once with the deployed OBNG.dll and the player's settings.
  90 Hz, the Dream Air's picture size, the Windows mod list and the Windows game's view distances, no SteamVR (a
  stand-in headset), each run alone on the machine.
- `tools/release/beats.py` counts a run's frames at OBVR's pose wait; `tools/release/charts.py` writes
  `artifacts/release/numbers.json` and the charts.
- With `RECORD=36 RECORD_WIDTH=960` the same driver films `tools/hand-scripts/obng-release-film-<place>.txt`;
  `tools/release/make-video.py` puts the two films side by side, each picture shown for as long as its frame was on
  the headset, with that run's own frame rate under it.

## Publishing checklist

- [ ] Nadi has played the build in the headset on Windows (OBNG.dll f5714a8d with the culler's mode 2, DeferredSleep
      and WanderSearch is untested there as of 2026-11-30).
- [ ] Decided: which OBVR the page points to. OBVR's Nexus page is at 0.2.2, which has no single pass; OBNG needs
      0.3 (beta 9) or newer.
- [ ] `tools/build-plugin.sh --no-deploy`, then `python3 tools/release/package.py`; the archive's OBNG.dll is the one
      deployed and played.
- [ ] A GitHub release 0.1.0 with the same archive (the mirror).
- [ ] Videos uploaded, their links in the Videos tab and in the description.
- [ ] Draft created; short description and BBCode pasted; preview checked.
- [ ] Files, requirements, permissions, media as above.
- [ ] Publish. Then add the Nexus link to README.md.
