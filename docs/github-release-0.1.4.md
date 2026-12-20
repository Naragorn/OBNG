# GitHub release 0.1.4 - the text

Built 2026-12-20 on Nadi's "bau 0.1.4"; not published yet. Tag `v0.1.4` goes on 4ad7183 (branch `release-0.1.4`: 0.1.3
plus the grid move fix of main's 6471ce0 - GridMovePauseAhead holds only the frame's own update, GitHub issue 1).
OBNG.dll md5 16a39776ea6c087246cbf3f5895c9e2f (sha256 cd20d1d6...), built on Windows with clang-cl 23.1.6 against the
Visual Studio 2022 Build Tools' libraries; it imports KERNEL32, USER32 and WINMM and exports the two OBSE entries, as
0.1.3's does. The INI is 0.1.3's (md5 e55a88d7a5d0f91e9fb71be3683f1442). Files:
`artifacts/release/upload-0.1.4/OBNG-0.1.4.zip` (sha256
df33bed13c9e56dc4bbadafb4c9ec2b33800bdf1ddbb3294a4a8eec0b003869d), `.map`, `.sha256` (on the Windows machine, not in
Git). Checked: one run with the package's own files, the player INI as shipped
(`artifacts/release/upload-0.1.4/check/obng-fast-travel-busy/20261220-082045`, Windows, the stand-in runtime): two
fast travels with one load each, one of them a move the old rule would have held; two of a flight's moves asked for
ahead and taken over a frame later; no crash. Open: a run on Linux and in a headset; the reporter's word that the
travel from the map ends; the unit tests that do not build on Windows (`knowledge/cell-change-hitches.md`, the
section of 2026-12-20).

To publish: `gh release create v0.1.4 --target release-0.1.4 --title "OBNG 0.1.4" --notes-file <the text below>
OBNG-0.1.4.zip OBNG-0.1.4.map OBNG-0.1.4.sha256`, the archive on Nexus with the changelog line of
`docs/nexusmods-page.md`, then the README's version.

## The text

OBNG makes the original Oblivion (2006) run faster, on a normal screen and in VR with
[OBVR](https://github.com/Naragorn/OBVR).

**New in 0.1.4**

- Fast travel no longer ends in a loading screen that never closes. It could happen when the game was still loading
  something at the moment of the travel.
- If you set `GridMovePauseAhead=0` in `OBNG.ini` to get around it, you can set it back to 2.

**What you get**

- In VR: Anvil's harbour and the Imperial City market at 89 - 90 fps instead of 45 - 81 (Pimax Dream Air picture
  size, 90 Hz).
- On a normal screen: 33 to 48 % more frames in busy towns.
- Smooth travel, on a fast flight of 90 seconds round the Imperial City: 0 stutters on a normal screen (35 to 43
  without OBNG), and 99 % fewer in VR (usually 1, about 110 without).
  Most stutters came from the game stopping to load. OBNG cuts that work into small steps and gets files, faces and
  voices ready before they are needed.
- No graphics setting is lowered. Oblivion.exe and your saves stay untouched.

Measured with 108 plugins (Better Cities, Unique Landscapes and more), view distances at the top, Ryzen 7 7800X3D and
RTX 4090, in scripted runs on Linux. Your PC and mods will give other numbers.

**Installing**

1. You need Oblivion 1.2.0.416 and [xOBSE](https://www.nexusmods.com/oblivion/mods/37952) 22.13 or newer.
2. Unpack `OBNG-0.1.4.zip` into Oblivion's `Data` folder (or install it as a mod in Mod Organizer 2).
3. Start the game through xOBSE as always. There is nothing to set up. When you update from 0.1.3, only
   `OBNG.dll` has changed.

For VR you need OBVR 0.3 or newer, which is not released yet; it will come with OBNG. On a normal screen OBNG works
today, without OBVR.

**Good to know**

- Every part has its own line in `OBNG.ini`. Set a line to 0 to switch that part off.
- The normal-screen numbers are from Linux with DXVK. Windows without DXVK is not measured yet.
- In VR an object can blink for a moment right after you enter a new area. `OcclusionCull=0` turns that part off.

Found a bug? Open an issue here and attach `OBNG.log` from the Oblivion folder.

The full description, the numbers and the videos are on the Nexus page: https://www.nexusmods.com/oblivion/mods/56922
