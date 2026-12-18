# Viblivion (the 64-bit port built from tes4decomp) against OBNG

Status: measured 2026-12-16, upstream 30628bd6 (2026-12-14), built on Linux with clang from the local clone
`../viblivion`. Asked by Nadi: is it a base for OBNG and OBVR? `tools/viblivion-run.sh` runs it by itself, shut off from
the network and the home folder, with its own INI and saves.

## Every Viblivion number from before 2026-12-16 17:22 was of a paused game

A mod's script opens a message box after the load (0x3E9; later 0x3F3, the generic menu), and an open menu stops the
world: no people, no animation, no scripts. The 32-bit scenarios close it (`CloseAllMenus` at their marks), the Viblivion
runs did not, with the official add-ons neither. Found at Anvil's harbour: both engines stood on the same spot and showed
different pictures - the camera and the sky had stayed where they were at the box. Seen in the phase log as well: "ai"
0.045 ms, "anim" 0.0 in the paused run, 1.9 and 0.06 when it runs. **Withdrawn**: 464 fps with the official add-ons,
160 / 168 and 138 with the mods, 540 - 609 with the heads changed, 233 - 242 in VR. The runs now say `KeepRunning 1`
(the fork's harness closes every menu a script opens) and `stats.py` prints PAUSED. The boxes come back two to five times a
second with the mods (339 - 756 closed a run), which costs the Viblivion side a little.

## Flat, the game running (2026-12-16, 17:26 - 17:46)

2560x1440, uncapped, the Windows view distances, noon, where `coc ICMarketDistrict01` puts the player, standing, 38 s,
power profile performance, the Walkers DLL held out. Viblivion with the local fixes below and the heads' own buffers.

| | the game without OBNG | with OBNG 0.1.0 (21498992) | Viblivion |
|---|---|---|---|
| official add-ons only | 266 fps (median 3.81 ms) | 369 (2.58) | 583 (1.69) |
| Nadi's mods, with Better Cities | 158 (6.33) | 206 and 215 (4.95, 4.66) | 281 and 278 (3.52, 3.53) |

- Nadi's mods: the Windows list without Basic Primary Needs and Maskar's Oblivion Overhaul, as in the release's flat runs.
- Both modded runs with OBNG had other programs beside them (evince, soffice), which can only have cost them frames.
- The 32-bit runs carry the OBSE plugins, OBVR without drawing and MangoHud, under Proton; Viblivion none of them.
- Viblivion's frame in the modded market, means: update 1.93 ms, drawing 1.52.

## The VR prototype (private fork Naragorn/viblivion, branch vr-prototype, `[VR] bEnabled`, off)

`src/VR/`: the world drawn once for each eye into a texture of its own, by the game's DrawWorld with the camera and the
lens of the eye; the game camera's pitch taken off, the head's put on; shadow maps, water ripples and fades once a frame.
A stand-in headset (OBVR's Dream Air: 4036x3376 an eye, its raw projection, 63 mm), still or swinging. No real headset, no
hands, no menus in the headset. Checked on pictures: 164 and 239 patches matched between the eyes, every one shifted
by more than the lenses' own 291 px (nothing behind infinity), far things by 3 - 10 px more, a head close by 330; seven
each 2 - 6 px off in height, where the match is loose.

The same two places, the same mods, the game running, both with the stand-in headset:

| work in a frame | OBVR with OBNG, one pass | Viblivion, two passes |
|---|---|---|
| Market District, noon | 5.2 ms (frame 8.13 less 2.91 waiting) | 5.35 and 5.0 ms (187 and 200 fps) |
| Anvil's harbour with Better Cities, 22:00 | 7.1 ms (8.55 less 1.46) | 6.1 ms (164 fps) |

- OBVR's frames end on a beat of the stand-in (240 Hz, its most), so its work is the frame less the pose wait, from its
  own capture (`tools/viblivion/vr32.sh`); Viblivion runs free (`mods.sh`, `harbour.sh`). One run each but for Viblivion's
  market. OBVR's hands were off; its body and its own frame work are in its number, Viblivion has none of that.
- Viblivion's frame in the market, means: update 1.95 ms, drawing 3.15 for both eyes (1.52 flat). The GPU took 3.1 ms for both
  eyes (a paused run with the GPU's clock on). One pass for both eyes could save at most the second eye's 1.6 ms.

So in VR Viblivion gives no gain in the market and about 1 ms in the harbour.

## Upstream's open pull requests 113 and 115 (2026-12-18, measured)

`tools/viblivion/prs.sh`: the modded market and wild of `mods.sh`, flat 2560x1440, performance profile, the game running
(`KeepRunning 1`), one run each, runs in `artifacts/viblivion/pr-*`. Local merge branches on top of `vr-prototype`
(230a1f4, VR off): `../viblivion-pr113` branch `pr113-run` (4e67e06 = upstream perf60-main c1ae0e3) and
`../viblivion-pr115` branch `pr115-local` (dbea207 = pull/115 head 00ae070). Not comparable with the numbers of
2026-12-16: the Linux game's Data has JALOD's files since 2026-12-17.

| build | market fps (median ms) | wild fps (median ms) | frames >= 33.3 ms market / wild |
|---|---|---|---|
| base, first run | 311 (3.14) | 573 (1.70) | 1 / 1 |
| base, last run | 289 (3.38) | 567 (1.72) | 1 / 1 |
| 113, all switches on | 392 (2.51) | 961 (1.02) | 3 / 1 |
| 113, `VIBLIVION_OPT=RenderThread=0` | 278 (3.54) | 649 (1.48) | 1 / 1 |
| 115 | 20 (51.3) | 370 (2.59) | 740 / 1 |

- **113 (render thread, LandFuse, PassCache, SndPf, FaceMut):** +26 to +36 % in the market, +68 % in the wild
  (a second run with the picture taken from the presented image: wild 822). The gain is the render thread: without it
  the market is no faster than the base (the base has the head fix already, which is 113's FaceMut) and the wild +14 %.
  With the render thread the game's own .bmp screenshot is wrong (a plain blue picture, a picture without sky);
  `iHarnessShotMethod=1` shows the market drawn as in the base. In the wild 113 stood in first person where the other
  builds showed the player from behind - cause not looked for, the player's body is missing from its wild number.
  Not measured: VR (two eyes), stutters on a flight, the official add-ons.
- **115 (the whole game stepped at 60 Hz, poses interpolated):** broken with this mod list in this state - 12 to 25 fps
  in the market, paused or running, and 35 % slower than the base in the wild. perf (run `pr-pr115-perf`): 72 % of
  the market's CPU time is `SimInterp::ScopedPresentation::SaveNode`, 36 % in the wild. Derived: the per-frame save of
  every node's transform for the interpolation is far too expensive with many actors; nothing about the idea's worth
  follows from this run. Not sent upstream.

### The VR prototype on pull request 113 (2026-12-18, measured)

`artifacts/viblivion/vr113.sh`, runs `v113-*` and `vbase-*`: the stand-in Dream Air (4036x3376 an eye), the same mods,
the game running, one run each (113's market twice). The eye pictures of both builds show the same scene.

| place | vr-prototype | with 113's render thread |
|---|---|---|
| market | 198 fps (median 4.83 ms) | 210 and 207 fps (4.55, 4.68 ms) |
| wild | 336 fps (2.74 ms) | 386 and 375 fps (2.53, 2.60 ms) |
| Anvil harbour, 22:00 | 163 fps (6.05 ms) | 169 fps (5.90 ms) |

+5 % in the market, +3 % in the harbour, +13 % in the wild, against +26 to +68 % flat. The VR frame is drawn from
`Main::Swap`, which 113 moves to the render thread, so the thread is in use (read). Unverified why so little arrives:
a guess is that at this resolution the frame waits for the GPU (3.1 ms for both eyes on 2026-12-16), which a second
CPU thread does not shorten; a run with `bVkProfile` would say.

## Open faults with the mods

- **The skin of some people is pink** (neck, hands) in Viblivion's pictures with the mods. Cause not looked into.
- Scripts of mods fail (Enhanced Grabbing.esp's arrays, "Unknown variable or function 'ini_...'"), and one keeps opening
  a menu. Not looked into.

## Three faults fixed in the private fork (not sent upstream)

1. **The Linux build reads no plugin from a Plugins.txt with Windows line ends** (Main::LoadPluginsFromFile,
   src/Oblivion/Misc/Main.cpp): the line keeps its CR, no file has that name, and with none found the game loads
   Oblivion.esm alone and says nothing. Measured: 3 682 "Plugin ... does not exist" warnings for the save, 5 without.
2. **An endless loop in loading a save** (TESSpellList::InitItem 0x0046FC10): the spell list of a character the save
   made, whose last spell comes from a mod that is gone. The spell's number converts to 0, Remove looks for 0 instead
   of the entry, finds nothing, and the loop goes round for ever. Read in the shipped game too (0x0046FC94 -
   0x0046FCA0: the removal takes the converted number). Engine Bug Fixes has a `LoadCreatedBaseObjectsFix` that may be
   the same fault; not checked, and the 32-bit game was not run without it. The same removal stands in PackageList,
   TESTopicInfo, TESLandTexture and TESObjectDOOR.

3. **A crash when an item is taken off** (OBSE's events, src/OBSE/EventManager.cpp TryGetReference): the event takes the
   item's extra data for a reference's and asks its type through a vtable that is not there. Windows catches it, Linux
   does not. The form's number is asked first now.

With them the save loads and the market runs. OBSE plugin DLLs do not load there. On quitting it crashes in
~TESObjectREFR under TESDataHandler::CleanUpBadForms (seen three times).

## Found beside it: the crash at 0x007D22D5

The harbour's save without Maskar's Oblivion Overhaul crashes the 32-bit game in ShadowSceneLight::ComputeWeightedShadowLight
(reading 0000001C, eax 0). Read in the source: an actor picked for a shadow has no bounding box record (BSBound extra
data) and the function reads its centre without asking. Derived, not checked in the shipped bytes: that record is the null
pointer. A candidate for Engine Crash Fixes.
