# Viblivion (the 64-bit port built from tes4decomp) against OBNG

Status: measured 2026-12-16, upstream 30628bd6 (2026-12-14), built on Linux with clang from the local clone
`../viblivion`. Asked by Nadi: is it a base for OBNG? `tools/viblivion-run.sh` runs it by itself, shut off from the
network and the home folder, with its own INI and saves.

Both engines flat at 2560x1440, uncapped, the Windows view distances, the official add-ons only
(`tools/with-plugin-list.sh`), save OBVRHarnessTall, standing in the Market District at noon where `coc` puts the
player, 38 s, power profile performance, the Walkers DLL held out (`artifacts/viblivion/flat32.sh`, `vib.sh`):

| | fps | median frame | p99 |
|---|---|---|---|
| the game without OBNG | 266 | 3.81 ms | 4.63 ms |
| with OBNG 0.1.0 (21498992) | 369 (358 in a disturbed run) | 2.58 | 3.40 |
| Viblivion | 405 and 444 | 2.54 and 2.31 | 2.85 and 2.74 |

- Not the same picture to the pixel: other people stood there, the 32-bit game drew its HUD, Viblivion's shots show
  none. The 32-bit runs also carried the OBSE plugins, OBVR without drawing, and MangoHud. The two Viblivion runs
  differ by 9 %, so the gap to OBNG is 10 to 20 % at this one spot.
- The second place (cow Tamriel 15 2) does not count: the camera looked another way in Viblivion.
- OBNG had one frame of 157 - 163 ms in the stretch in both runs, the game without it none over 17 ms, Viblivion one
  of 64 ms. Not looked into.
- With Nadi's mod list Viblivion reaches the main menu and then hangs in loading the save OBVRHarnessMOO
  (three tries; with and without the .obse file). Why: not looked into.
- OBSE plugin DLLs do not load there, so no OBVR, no Walkers. Its pull request 113 (a render thread; its authors say
  445 to 630 fps in Bravil) was not built or measured.
