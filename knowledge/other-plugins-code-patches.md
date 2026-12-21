# Other plugins' code patches in Oblivion.exe: what already stands at an address

Status: knowledge, started 2026-12-03 from Oblivion Walkers' grip hook
(`~/Projects/OblivionWalkers`, spec 4.26, commit 783e136). A place for what
other OBSE plugins write into the EXE's code, found when a new hook met it.
One row per patch; add to it.

Marks: **read** = read in the running game or in the plugin's DLL (source
given), **derived** = follows from what was read, **unverified** = not
checked.

## Why this matters

A hook that checks "the EXE's bytes are here" before it writes refuses in a
modded game, because another plugin was there first. A hook that writes
without checking breaks the other plugin. Both happened to nobody here only
because Walkers' hook refused and logged the bytes (runs 2026-12-03 10:33,
10:39, 10:43, harness slot, the player's plugin folder mirrored).

Two rules followed from it (**derived**):

- At a call site, read what is there and chain to it. A thunk that keeps
  every register, the flags and the stack (pushad, pushfd, call, popfd,
  popad, jmp old target) stands before a `call rel32` and before a
  `jmp rel32` alike.
- Write the hook late (first use in the game), not at the plugin's load.
  Plugins load in the folder's order; one that loads later and writes the
  same five bytes with a hard-coded target drops the earlier hook without a
  word.

## Patches found

| Address | The EXE has | In the game | Who | Source |
| --- | --- | --- | --- | --- |
| 0x0040D658 (the ordinary world pass's call of `kRenderScene` 0x0040C830, in 0x0040D4D0) | `E8 D3 F1 FF FF` | `E9 A3 6B 96 79` - a jump to Blockhead.dll + 0x44200 | Blockhead (sha1 5c54c29eeb07...) | **read**: the slot's game, and the DLL: `pusha; call +0x1A (its handler); popa; call [ptr]; jmp [ptr -> 0x0040D65D]`; the DLL holds the literals 0x0040D658 and 0x0040D65D |
| 0x00707370 (the node update: thiscall, a float and an int) | `D9 44 24 04 56 8B F1 8B 4C 24 0C ...` | `E9 FB D0 A0 78 90 90`, then the EXE's `8B 4C 24 0C ...` - a jump and two nops over `fld [esp+4]; push esi; mov esi,ecx` | OBNG (OBVR's `TorchFire.cpp` and `OwnedNode.cpp` name it) | **read**: the slot's game, Walkers' log |

Blockhead's handler runs once per ordinary world pass, before the render it
then calls itself (**read** in the DLL). What the handler does was not read
(**unverified**).

## Oblivion Reloaded beside OBNG (source read 2026-12-19; run together the same evening, below)

Asked by a player on the release page. **Read**: every engine address in Oblivion Reloaded's source
(github.com/llde/TESReloaded10, c98401c) and E3's (github.com/mcstfuerson/TES-Reloaded) against the addresses in OBNG's
source, 6 bytes apart or less. Where both write:

| Address | Oblivion Reloaded | OBNG |
| --- | --- | --- |
| 0x0040C919 (both forks) | jump: its own shadow maps in place of the game's step | `ActorShadowEvery`: the call at 0x0040C91B in the same bytes |
| 0x0077ACBF, 0x0077AD08 (TESReloaded10) | jumps past the texture manager's lock | `TextureLockSkip`: 0x0077ACB8, the same lock |

**Derived**: OBNG's two routes check the game's bytes and stay off with a line in OBNG.log when the other was there
first; when OBNG is first, the other overwrites it unasked. **Derived**, not seen: `[Probe] Lighting30Kinds=1` draws
many objects with the game's Lighting30 shader, so Reloaded's replaced SLS programs do not reach them. **Unverified**:
the picture with any of the three together, and Oblivion Reloaded Combined's hooks (no source).
Oblivion Display Tweaks is in the load order of every measurement and of both games: no conflict seen.

**Measured, Windows Steam, 2026-12-20.** The two menu runs of 19a47bd in
`menu-open.md` passed. The second run's xOBSE log (lines 26, 28, 56, 163, 174,
176 and 178) reports AveSithisEngineFixes, BA_EngineFixes, EngineBugFixes,
Modern Engine Fixes, OblivionPerformanceRuntime, oblivion_display_tweaks and
OBNG loaded correctly. **Unverified.** Other mod versions, the exact INI tweaks
in the Nexus question and play beyond this scenario.

### Run together: Oblivion Reloaded E3 3.6.0mc beside OBNG 0.1.2 (2026-12-19 evening, measured and read)

A player's report for 0.1.x (Reloaded E3 and ENB/SweetFX): "randomly a weird texture/artifact, which may come from
my character and disappears when I move/change direction". Reloaded's archive (Nexus 51032) laid over the Linux
game's Data for a parallel slot with `tools/slot-overlay.py` and the runner's `--data-from` / `--plugin`, the flat
game (OBVR drawing nothing), HDR on and bloom off as its readme asks, the players' OBNG.ini
(`artifacts/reports/2026-12-19-bevilex/run.sh`, scenarios tools/hand-scripts/obng-reloaded-flat.txt and
-still.txt; runs in OBVR artifacts/hand-script/obng-reloaded-flat/ and -still/).

- **No crash** in eight runs through Weynon Priory outside, its house, the Market District and Talos Plaza
  (20261219-200722-slot1, -201159-slot1/2, -201954-slot1..4, the fix's run).
- **Measured, OBNG.log**: "actor shadows at rest - ... at 0040C91B reads A5 65 79 FF FF A1 CC 33, not the game's own
  bytes; nothing installed" - Reloaded is loaded first (its name sorts before OBNG's) and `ActorShadowEvery` stays
  off by itself. `TextureLockSkip` installs (E3 has no patch there). A first guess given to the player, a kept
  shadow map, is therefore wrong.
- **Measured, OblivionReloaded.log**: it loads 245 programs of its own, the multi-pass path's (SLS, SKIN, PAR) and
  the one-pass path's (SM3000 .. , SM3LL...) among them.
- **Read** (vkd3d-compiler on its compiled programs, its .hlsl beside them): its SLS2003.pso reads TEXCOORD0, 1, 4,
  6, 7, 8, 9, colour and specular and samples its sun shadow maps at s8 .. s10 (the game's: t0, t1, t7, v0, v1); its
  SM3000.pso reads TEXCOORD8 more than the game's and samples twelve cube maps (point light shadows) and no sun
  shadow map. So with OBNG 0.1.0 .. 0.1.2 beside it: `DrawInstancing` draws a group with OBNG's own vertex program,
  which writes the game's interpolators only - Reloaded's pixel program reads four (or one) nobody wrote, for every
  object that has copies in view; and `Lighting30Kinds` moves geometry from Reloaded's multi-pass programs to its
  one-pass ones, which have no sun shadows.
- **Not shown in a picture**: the harness's gamescope pictures of the flat game ran up to a place behind their marks
  and the weather differed between runs side by side (rain in one of four), so no pair of pictures of the same view
  with and without a route came out of these runs. The fault is read, not seen. Also in every run, OBNG idle
  included: the player's body pale pink outdoors (Reloaded's skin programs with this body mod, or DXVK) - not OBNG's.
- **The fix** (release-0.1.3 8f2941e, main 0296698; plugin/src/ShaderReplacer.{h,cpp}): with OblivionReloaded.dll
  loaded both routes stay off, asked at their install and once more at their first work (a plugin loaded after
  OBNG); a line each in OBNG.log. Run obng-reloaded-still/20261219-202750-slot2 beside Reloaded: both "off: OblivionReloaded.dll is loaded";
  a run without it (idle-play): both on as before. What a Reloaded player loses is these two routes' gain; no
  number of OBNG's was ever measured beside Reloaded.
- **The player's own OBNG.log** (artifacts/reports/2026-12-19-bevilex/log/paste.txt, 0.1.2, 64 plugin DLLs, NorthernUI):
  the draw instancing and the one-pass lighting both on, "actor shadows at rest ... not the game's own bytes; nothing
  installed" as in the runs here, and `Menu::GetXML` left alone (its entry reads E9 .. CC E9 ..: two jumps of other
  plugins). The title music there: built in 66.2 ms, given 77.2 ms after its RenderFile - 0.1.2's music fix measured
  on a player's Windows (0.1.1 on another player's: 3.0 s).
- **Read, follow-up on 2026-12-20.** The [screenshot](https://www.pasteboard.co/cclyaCymxK1b.jpg)
  shows broad diagonal brown bands across the view with fine bright streaks still visible.
  The player [reported the artifact again](https://www.nexusmods.com/oblivion/mods/56922?tab=posts&BH=0#comment-182077206)
  after being asked to switch both routes off. The [available log](https://pastebin.com/Lg7xp1NS)
  shows both on (lines 25 and 84) and predates that reply. A second player reports the same
  picture with ENB and Reloaded. **Unverified.** Which settings were active for the screenshot
  and what drew it. The two shader conflicts
  above do not establish its cause. A separate report of red and white flashing rectangles
  has no picture or log yet. Keep the two reports separate.
- **Unverified player report, Nexus 2026-12-20 10:31.** The first player could not
  reproduce the intermittent streaks with OBNG disabled. They appeared in both views
  and seemed to originate at the player's or an NPC's head. A nearby save and a log
  from an affected session would help isolate the responsible route.
- **Open**: ENB, Oblivion Reloaded Combined (same DLL name assumed, not checked), and a
  general test instead of a name (compare the bound pixel program's inputs with the vertex outputs).

### Stretched faces at the Vilverin fire with Reloaded E3 (2026-12-20)

**Read, Oblivion.esm.** The player described the fire before Vilverin Canosel.
Door 00049424 in Vilverin (0001663A) links to 00049B4A in Vilverin02 (000463F5,
Vilverin Canosel). Flame 00049253 and light 00066E50 are on the Vilverin side.

**Measured.** `tools/hand-scripts/obng-vilverin-faces.txt` on OBVRHarness, Linux
Proton, OBVR runner 63dc7d72, OBVR.dll 8bc039e9cb9f4050. With AI stopped, the
player stood at (-3260, -5710, about -2026) facing 190 degrees. R switched to third
person. The game's own vanity camera circled the player with the fire in front
of the player and a bandit nearby. Large dark and orange triangles crossed the
screen on the turn and cleared on the way round. The HUD remained intact.

| OBNG | E3 | Run under `artifacts/reports/vilverin/` | Orbit pictures with stretching |
|---|---|---|---|
| 0.1.3 b39f234 | Off | plain/obng-vilverin-faces/20261220-174321-slot1 | 0 of 26 |
| DLL absent | On | e3only/obng-vilverin-faces/20261220-175019-slot1 | 0 of 26 |
| 0.1.3 b39f234 | On | pilot/scout/20261220-173412-slot4 | 11 of 26 (02–04, 10–13, 18–21) |
| 0.1.4 4ad7183 | On | current-on/obng-vilverin-faces/20261220-180756-slot2 | 14 of 26 (02–05, 10–14, 18–22) |
| 0.1.4 VolatilePack off | On | current-off/obng-vilverin-faces/20261220-180913-slot1 | 0 of 26 |
| 0.1.4 VolatilePack shadow | On | current-shadow/obng-vilverin-faces/20261220-181149-slot3 | 0 of 26 |
| cb56145 VolatilePack shadow | On | fixed-shadow/obng-vilverin-faces/20261220-185817-slot1 | 0 of 26 |
| cb56145 VolatilePack on | On | fixed-route/obng-vilverin-faces/20261220-190044-slot1 | 0 of 26 |

**Measured, controls.** The script was the same throughout (SHA-256 prefix
055ffac1e30953ee). The E3-only and 0.1.3 + E3 slots matched on save, game INI,
load order and every OBSE DLL except OBNG.dll. Both E3 logs show VolumetricLight.fx
and 21 SkinVanilla programs loaded. With E3, OBNG.log shows draw instancing and
Lighting30 kinds off, the actor shadow patch refused at 0x0040C91B and
VolatilePack on. Local film `Vilverin-OBNG-comparison.mp4` pairs the E3-only
and 0.1.3 + E3 captures by scene, with an approximate 3.5 s offset.

**Measured, 0.1.4.** Both slots loaded the Windows release (4ad7183, DLL
SHA-256 prefix cd20d1d6ca7edde5). The plugin DLLs, save, game INI, load order,
E3 INI and Skin.ini matched. Only line 100 of OBNG.ini differed, via
`--plugin-set OBNG.ini:Route:VolatilePack=0` on the second run. OBNG.log
confirmed the hook at 0x00763130 on the first run only. The local side-by-side
film `Vilverin-0.1.4-VolatilePack.mp4` shows the distortion appearing and
clearing on the left while the same turn stays clean on the right.

**Measured, 0.1.4 shadow.** Starting from the off run, add `--exclusive` and
three `--plugin-set` overrides, `OBNG.ini:Shadow:VolatilePack=1`,
`OBNG.ini:Log:SummaryTimer=1` and `OBNG.ini:Log:SummaryEverySeconds=10`.
Between the first and last summaries inside the turn (ticks 114771226407 to
115271748125, between marks third and orbit-26), the cumulative counts rose
from 5,142 checks and 10 mismatches to 97,608 and 17,591. Of 92,466 packs
that OBNG would have skipped, **17,581 differed** outside the unwritten
colour entry. In OBNG.log the same record 5B0AC0A0, data 1D1B2F60, 3,515
vertices, appears with declaration 11001038 (stride 72), then 110007E0
(stride 88), then 11001038 again. These handles belong to this run only.

**Read.** E3's [actor shadow draw](https://github.com/mcstfuerson/TES-Reloaded/blob/09af875ec77a8a3f64fc46faa44efe10bfe0c589/TESReloaded/Core/ShadowManager.cpp#L567-L586)
packs each skin partition before binding its streams. Its [Oblivion wrapper](https://github.com/mcstfuerson/TES-Reloaded/blob/09af875ec77a8a3f64fc46faa44efe10bfe0c589/TESReloaded/Framework/GameNi.h#L3053)
calls NiDX9Renderer::PackSkinnedGeometryBuffer (0x00763130) with force off.
OBNG's `plugin/src/FastVolatilePack.cpp` hooks that same entry. Both modes
move volatile records to unshared buffers. Shadow always repacks and checks
the staging bytes on a proposed skip. Route takes the static early return
on a skip. In 0.1.4 the decision in `src/engine/render/VolatilePackLogic.h`
checked the source, allocation and last buffer writer but omitted the vertex
declaration. The early return at 0x0076317C bypasses both the stream pack
and the stride store at 0x0076FEB8 (see `re/functions/0x0076FE20.md`).
See `knowledge/skinned-vertex-streams.md` for the original test without E3.

**Derived.** The same positions and normals can require a different byte
layout on the next draw. Each record holds only its most recent pack, so
switching back to the first declaration must also repack.

**Fixed, class A, cb56145.** Reuse requires the same nonzero declaration
as the last successful pack for the record. A failed pack (AL zero), missing
declaration or unreadable source invalidates that layout. A change of
declaration alone leaves the saved positions and normals intact.

**Measured, cb56145.** Both reruns used `--exclusive`, the 0.1.4 player INI
with `[Route] VolatilePack=1` and the two log overrides above. Only the
diagnostic added `[Shadow] VolatilePack=1`, which takes precedence. The save,
game INI, load order, E3 settings, script and other OBSE DLLs matched the
0.1.4 on run. The two fixed DLLs (SHA-256 prefixes f5e0b58e47033870 and
583e15b7156fbc39) differed only in the PE timestamp.

- Shadow compared **90,478 proposed skips with zero mismatches** by the
  last summary. Between the first and last summaries inside the turn
  (ticks 139437915350–139838317115), 42,816 comparisons, zero mismatches.
- Route at 0x00763130 skipped **22,236** packs and repacked **33,110**
  for declaration changes between ticks 140915131941 and 141315533616
  inside the turn. No stretching in 26 pictures, down from 14 in 0.1.4.
  The local film `Vilverin-VolatilePack-fix.mp4` pairs those two runs
  with the optimization enabled on both sides.

**Unverified.** Which actor's geometry stretched, whether an NPC alone
would reproduce it and the reporter's exact OBNG version.

**Replay.** Use `../OBVR/tools/hand-script-run.py` with the scenario above and
`--headless --no-steamvr --parallel --shot-width 1920 --run-timeout 240`. Leave out `--light` to
preserve the game's lighting. Use the release DLL and INI via `--plugin`.
For E3, unpack the [3.6.0mc Volume Light Preset](https://github.com/mcstfuerson/TES-Reloaded/releases/tag/v3.6.0mc)
into a private folder and change only `Shaders/OblivionReloaded/Skin/Skin.ini`
to `UseVanillaShaders = 1`. Pass the `--data-from` arguments printed by
`tools/slot-overlay.py` and the three OblivionReloaded files (.dll, .ini, .Weather.ini) via
`--plugin`. To omit OBNG, use `--data-from OBSE=...` with a private copy of
OBSE containing the E3 files and no OBNG.dll. Keep the same game settings on
every side (one `--game-ini` per entry).

```text
BlurShaderHDR:bDoHighDynamicRange=1   BlurShader:bUseBlurShader=0
Display:iMultiSample=0               Display:bShadowsOnGrass=1
Display:bDoCanopyShadowPass=1        Display:bDynamicWindowReflections=1
Water:bUseWaterReflections=1         Water:bUseWaterDisplacements=1
```

**Measured, verdicts.** The flat runs completed the script, including the
third-person and orbit checks, with 0.0 units moved. The runner reports FAIL
for missing eye textures and IPD with headset rendering disabled. Read the
Problems section for any further failures. Inspect the `*-orbit-*-game.png`
pictures in sequence. Gamescope captures can lag the marks and the orbit
continues while the queue drains, so picture numbers do not identify angles.

### Intermittent startup crash while loading ENB with Reloaded E3 (2026-12-21, open)

**Measured, player report.** Nexus post 182180454 supplied Crash Logger Improved 1.8.0
and OBNG logs for a failed Windows start and an OBNG log for a start without the local
wrapper. At 4.52 s, exception C0000005 at 0x08872227 in the game folder's D3D9.DLL
(0x08800000–0x08C64000, end exclusive). The fault is at offset 0x72227. The second
start reached the title music. Both logs show Reloaded detected, draw instancing and
Lighting30 kinds off. Only the second logs GrassFade installing its device hooks.
Local evidence under `artifacts/reports/2026-12-21-bevilex/player/`.

**Read.** The author's [mod list](https://www.nexusmods.com/oblivion/mods/47591)
links to [the ENB and SweetFX preset](https://www.nexusmods.com/oblivion/mods/49560).
The [download](https://www.nexusmods.com/oblivion/mods/49560?tab=files) is
Bevilex' ENB v1.2, file 1000036554. Its instructions specify 0.181 and Reloaded
Combined 1922. The report names Reloaded E3. These are the official WrapperVersion
DLLs' PE image sizes and export addresses relative to the module base.

| Source | Image size | Direct3DCreate9 | Detoured | _TwInit@8 |
|---|---:|---:|---:|---:|
| [0.181](http://enbdev.com/mod_tesoblivion_v0181.htm), SHA-256 prefix 7d6c902811ce | 0x18F000 | 0x6A70 | 0x6E3B0 | 0x4C430 |
| [0.500](http://enbdev.com/mod_tesoblivion_v0500.htm), e746f6b2e083 | 0x464000 | 0x6950 | 0x73680 | 0x50EF0 |
| Derived from the crash report | 0x464000 | 0x6950 | 0x73680 | 0x50EF0 |

**Derived.** Subtract the named export displacement from each normalized frame
offset, e.g. 0x72227 − 0x21337 = 0x50EF0. All four values match 0.500. A nearest
export name does not identify the function that faulted. OBNG's mapped size
0x6EB000 also matches the published 0.1.5 (62f3728), unlike 0.1.4 (0x6EE000).
Neither comparison establishes file identity or which preset was active.

**Read.** In both the reference EXE (MD5 cdd2f0c5eff198d4f26b7b5b54ce4930)
and the slot EXE (12ce4840e11c64820943925f932d488f), NiDX9Renderer::GetSystemDesc
at 0x00763DE0 calls LoadLibraryA at 0x00763DFB with D3D9.DLL at 0x00A885B4.
The return address is 0x00763E01, the game frame in the report. Resolution of
Direct3DCreate9 follows at 0x00763E10 and the call at 0x00763E22. Checked against
tes4decomp and the game instructions.

**Derived.** This failure is during DLL loading, before this path creates the D3D
device. The stack does not show the earlier face-stretching path at 0x00763130.
**Unverified.** Whether any earlier OBNG work contributes to the fault.

**Replay.** Use the E3 setup above, changing Water:bUseWaterDisplacements to 0.
Use a private OBSE copy per trial. Keep every other DLL fixed and add or omit
the 0.1.5 release pair. Run `tools/hand-scripts/obng-enb-start.txt` with
`--save continue --parallel --headless --no-steamvr --exclusive`. Leave out
`--light` to preserve the renderer settings. Pass each WrapperVersion runtime file
(`d3d9.dll`, `enbseries.ini`, three FX files, the TGA) via `--game-file` with
`--env 'WINEDLLOVERRIDES=version=n,b;d3d9=n,b'` and `--env WINEDEBUG=+loaddll`.
Verify the game-folder D3D9.DLL in proton.log, the plugin set in obse.log and the
menu mark in OBVR.log. Use the same scene without the wrapper as a control.
For the reported crash look for C0000005 at D3D9.DLL+0x72227 with the game return
at 0x00763E01. Count later errors separately.

**Measured, main menu only.** Linux Proton, the published OBNG 0.1.5 pair
(62f3728) where present, E3 3.6.0mc and ENB's default files without SweetFX.
The loader trace confirms the local wrapper in each run. All four menu captures
show the expected ENB version. All four scripts finished. The runner reports
FAIL in each case solely for the headset texture and IPD checks in flat mode.

| Wrapper | OBNG | Menu runs (slot 4, 2026-12-21) |
|---|---|---|
| 0.500 | on | 111718, 112122 |
| 0.500 | absent | 112020 |
| 0.181 | on | 112051 |

**Measured.** No matching startup fault in these runs. **Unverified.** The
cause on Windows remains open. Get the active enbseries.ini including
the proxy section, any enblocal.ini and the SweetFX setup. Compare repeated
starts on the affected machine with the wrapper present, changing only
whether OBNG.dll is loaded. Preserve the crash log from each failed start.

**Measured, separate OBVR finding.** Three Linux Proton runs with an earlier
scenario (SHA-256 prefix c5a8f4cb599d) requested OBVRHarness from the menu.
OBVR hand-script-run.py ebce1416, OBVR.dll aedd031bae54, Reloaded E3 d312e404f763,
OBNG 0.1.5 75457489b06c where present. The wrapper used the vendor preset
without SweetFX. Every run reached the main menu. Only OBNG.dll differed
between the two ENB runs' plugin DLL lists. The reporter's module list
does not contain OBVR.dll.

| Wrapper | OBNG | Run | Result after the menu |
|---|---|---|---|
| 0.500 | on | 20261221-111021-slot4 | C0000409 at 0x7818CF7B, OBVR base 0x77F10000 |
| 0.500 | absent | 20261221-111148-slot4 | C0000409 at 0x7888CF7B, OBVR base 0x78610000 |
| none | on | 20261221-111639-slot4 | Loaded, Vulkan handles logged and script finished. Runner FAIL for missing eye textures and IPD in flat mode. |

**Read.** Both exception addresses land on the same fast-fail instruction
at OBVR.dll+0x27CF7B. Both OBVR logs end after identifying the device as DXVK
on the first camera pass. In OBVR's CameraHook.cpp, GetVulkanContext is the
next query on that path. **Derived.** The later failure reproduces without
OBNG. It is a different signature from the Windows report. **Unverified.**
What triggered that fast fail. Check the first camera pass and DXVK interop
with the wrapper in OBVR before treating a save-load run as a startup test.

### Replaying the RBS ENB preset with SweetFX (2026-12-21)

**Read.** In Nexus post 182183565 the player calls his setup very similar to
[RBS ENB](https://www.nexusmods.com/oblivion/mods/48865). The main archive
has SHA-256 prefix `36f52f298a9f`. The two Cyrodiil `ENB Priset` trees differ
only in two interior night values under `[FIRE]`. Both enable the proxy and
its functions, naming `d3d9_SFX.dll` (`db54714aa742`). Neither provides ENB's
`d3d9.dll`. The player's crash module list shows neither `d3d9_SFX.dll` nor
`dxgi.dll`. **Unverified.** His actual INI and proxy chain.

**Replay.** Use the menu test above at 80b0573, E3 3.6.0mc, the 0.500
wrapper DLL only and the complete Cyrodiil OR v6.5.0 **ENB** folder
(`enbseries.ini` prefix `98a81afbc575`). Keep E3's own settings. Pass each
top-level file via `--game-file`. In a local subclass of the runner, after
`super().build_mirror()`, copy the preset's `SweetFX` tree to
`self.game_dir / "SweetFX"` in the locked parallel slot. Preserve
`plugin-logs/log.log`, SweetFX's diagnostics. Check the actual DLL loads
in `proton.log` as well as the script and the menu capture.

**Measured, Proton.** Slot 2, same plugin DLLs apart from the OBNG 0.1.5
pair. Both ENB and the local SweetFX proxy loaded in every trial. The
two Wine-only trials have byte-identical SweetFX logs. The shader files
named in the four E4002 diagnostics exist in the slot. None of the four
early exits produced an exception record in Crash Logger. Run IDs below
are the times the runner assigned before waiting for its exclusive lock.

| D3DX9_43 | D3DCompiler_43 | OBNG on | OBNG absent | Outcome |
|---|---|---|---|---|
| Wine | Wine | 121447 | 121715 | Exited during CreateDevice. SweetFX failed to open four nested includes in Main.h (E4002). |
| Microsoft | Wine | 122117 | — | Exited during CreateDevice. Compiler rejected `__fx_2_0__` (E5033). |
| Wine | Microsoft | 122159 | — | Exited during CreateDevice. Failed to open LumaSharpen.h from Main.h (X1507). |
| Microsoft | Microsoft | 121811 | 122042 | Menu visible, script finished. Only the flat headset check failed. |

**Measured.** Two more slot 2 starts with both Microsoft DLLs and OBNG
gave the same menu result and headset warning. Run 123441 used the optional
no-letterbox enbeffect.fx (archive `f5ff26984729`, shader `3d37af1da87d`).
Run 123800 used the Cyrodiil OR v4.1.0 ENB files (`enbseries.ini`
`0e839d2e8b4a`). E3 remained installed for both.

**Measured.** The working pair comes from Steamworks Shared's DirectX
Jun2010 x86 CABs. SHA-256 prefixes `0b28546be22c` for `d3dx9_43.dll` and
`2f23182ec6f4` for `d3dcompiler_43.dll`. Supply them via `--game-file`
and use `--env 'WINEDLLOVERRIDES=version=n,b;d3d9=n,b;d3dx9_43=n;d3dcompiler_43=n'`
only for the test process. No changes to the game, shared prefix or system DLLs.
**Read.** Both Microsoft files report version 9.29.952.3111. The Windows
report already lists that version of d3dx9_43.dll with the same mapped size
(0x1FF000). Its module list has no D3DCompiler_43 entry at the time of the fault.

**Measured, without OBVR.** A second local runner used the same exclusive
slot mechanism, Proton, game settings, RBS, Microsoft pair and E3. It omitted
OBVR.dll, added Pluggy and ProtoEngineRefinements, and removed nine local
DLLs absent from the player's list. With OBNG, xOBSE reported 24 plugins
loaded correctly. All 24 DLL names occur in the player's longer list. Stop
six seconds after E3 logs weather, with a gamescope capture. Check the
menu visually, both proxy loads in the loader trace, and the absence of
OBVR.dll. No hand script or headset check runs inside this game.

| Slot 3 | OBNG on | OBNG absent | Captures |
|---|---|---|---|
| Local files | 122030 | 122221 | Both at the main menu |
| Additional directory entries and empty preload lists | 122507, 122635, 123513 | 122539 | All four at the main menu |

**Measured.** The four larger trials had empty OBNG menu texture, play texture and
equip model lists. An extra directory under Data with 188 subdirectories
and 188,082 empty files brought OBNG's count from 32,538 to the reported
220,809. The three listing times were 1,363, 1,333 and 1,320 ms in order.
The Windows log reports 711 ms. Of 135 Settings, Route, Shadow and Fix
lines before `Probes: off`, 131 match exactly in 122507. Differences are
the INI path, two thunk addresses and the bytes at 0x0040C91B, where
both runs declined the actor shadow hook.
**Unverified.** Matching the count does not recreate the assets or the
timing of Windows startup.

**Measured.** Across both sets, all ten starts with both Microsoft DLLs
reached the menu (seven with OBNG and three without). No match to the
Windows exception in any of the 14 starts. Local logs and captures are
under `artifacts/reports/2026-12-21-bevilex/rbs/`.

**Derived.** The local shader failure occurs after loading the proxy and
entering CreateDevice. It also happens without OBNG. The Windows fault
above is earlier, while loading the wrapper in the adapter query. The
Proton result gives no basis for changing Windows DLLs or OBNG's hooks.

## Mod Organizer 2's virtual folders beside OBNG 0.1.0 (2026-12-19)

A player's report (Windows 10, GOG, MO2, about 45 plugin DLLs): crash at 0x00575BA9 at the first loading screen.

- **Read**: 0x00575BA9 is `fld [eax+0x850]` in Font::PrepText 0x00575B40 with EAX = the font's data (+0x38) = 0; Font::Load
  leaves it 0 when FileFinder does not find the .fnt.
- **Measured** (harness slot started through MO2's own usvfs 0.5.6.2, a font that only a mod's folder holds,
  `artifacts/mo2-test/`): with the player INI the game crashes at that address (one run); with `LooseFileList=0` and
  `ArchiveLooseCheck=0` the scenario passes, with `LooseFileList=1` alone it crashes, with `FileFindCache=0` alone it
  crashes. The check mode (`=2`) has one mismatch: the listing has no `Data\Fonts\MO2Test.fnt`, the original finds it.
- **Measured**: the same listing code in a small program in the same virtual file system lists every file (3,372 of
  3,372, and beside four busy threads).
- **Measured**, the cause (a build that listed `Data` twelve times, run 20261219-152911): the first listing, made as the
  plugin loads, has no `Fonts` and the font's attributes cannot be read; 20 ms later both are there. usvfs reaches the
  process after OBSE's plugins do, here where the plugins lie in the real `Data`. **Derived**: with OBNG itself in an MO2
  mod, as the player has it, usvfs is there before OBNG is, so this is not their crash.
- **Fixed** in 0.1.1 (branch `release-0.1.1`, 3b5e5f3): the listing starts at the game's first file question; FileFinder is
  made in WinMain. **Measured**: the font scenario passes with the player INI and in check mode (no mismatch), and
  without MO2 in check mode (no mismatch); one run each. The listing took 915 ms with usvfs, 531 ms without.
- **Open**: the player's game still crashed at the same address with both lines at 0 (their second log shows the two routes
  off), so their font is lost another way. `FileFindCache` keeps a "not found" for good, but FileFinder
  and the archives exist before the fonts are asked for (read in the decompilation), so it is a weak candidate. 0.1.1
  writes "Font file not found" with the path into OBNG.log.

## What a modern engine does instead

Per-frame extension points are named events with an order (before
animation, after animation, before render), and plugins subscribe to them.
No plugin has to find five bytes in the frame loop, and two plugins on one
event do not have to know of each other.

### The player's crash after 0.1.1 (2026-12-19, open)

The player (GOG, Mod Organizer 2, DarNified UI with three add-ons, MenuQue, about 45 plugin DLLs; `[Fonts]` is the
game's own five fonts) reports for 0.1.1: the crash at the first loading screen is there with `FileFindCache` and
`MenuFileCache` at their defaults and gone with both at 0. They were asked to turn both off together, so which one it
is is not known. Read so far, none of it shown to be the cause:

- MenuQue (Submodule.Game.dll, scanned for game addresses) patches inside Tile::ParseFile right after its call of
  Menu::GetXML (0x0058DC7C, the returned storage in ebp), at 0x00585190 and 0x00585330 beside GetXML, and in the font
  manager (0x00576567 - 0x00576570); its XML insert writes `Data\obse\plugins\MenuQue_Dummy.xml`, has the game parse
  it and deletes it. Nadi's games have MenuQue too, with the game's own menus.
- MenuFileCache takes a loose file as unchanged when its size and write time are the same. A file written twice with
  the same size inside one tick of the file time (MenuQue's dummy file) would be served stale. Derived, not seen.
- FileFindCache does not keep `.xml`; it keeps `.fnt` and `.tex`, and a "not found" stays for the session.

The next step is one run by the player in the check modes (`MenuFileCache=3`, `FileFindCache=2`): the game's own
answers are used, and OBNG.log names every file whose kept answer differs.

**The check run's log (2026-12-19 19:08, artifacts/reports/2026-12-19-falloutnut/third/OBNG.log)**: with
`MenuFileCache=3` and `FileFindCache=2` the game loaded and played (four music tracks, a town) and the log holds no
"MISMATCH" and no "the kept bytes differ" line, and no include disagreement. This covers successful reads only.
The check at that time silently skipped a missing XML result after a hit (fixed in 19a47bd, `menu-open.md`).
One possibility is something that depends on the cached answer being handed out instead of the game's
function running - a plugin's code inside the skipped function (53 plugin DLLs there, SkyBSA and MenuQue among
them), or the block the menu text comes in (the game's is the file's size, OBNG's copy the stripped text's plus
one; MenuQue patches Tile::ParseFile right behind the read - unread whether it writes there). Which of the two
switches it is, is still not known; asked next: each switch alone, and the crash log of the one that crashes.

**Option A's log (2026-12-19 20:33, artifacts/reports/2026-12-19-falloutnut/fourth/OBNG.log)**: `FileFindCache=1`,
`MenuFileCache=0`, 0.1.1 - the session runs through the title, a dungeon, the open world and a town (five music
tracks) and the log has no fault. This one session suggested `MenuFileCache=2` as a candidate.
The next log below shows why that inference was too strong. Read the same evening and ruled out: MenuQue's
patch behind the read in Tile::ParseFile (0x0058DC7C: a jump to its 0x10010220, which only takes the storage's size
and bytes or, for a null storage, sets the byte 0x00B3B0A0 - it writes nothing into the text); a patch of MenuQue's
inside AddIncludeDirectives (0x005895E0 is Tile::FadeControl::Terminate, another function);
OblivionPerformanceRuntime.dll (it is in Nadi's games too and only sets the low-fragmentation heap). A blind spot of
the check mode, noted: it compares the include function's answer by pointer (a new storage or the input), so a
plugin's change of the input storage in place would not show. Still open, a guess: the block OBNG hands out is
allocated by OBNG through the game's allocator's address and freed by the game's code - a plugin that redirects the
game's allocation at its call sites instead of its entry would free it into another heap; only the served path
allocates.

**Measured, [the player's next OBNG.log](https://pastebin.com/xPi3zGv5) (19 Dec 2026, 21:36).**
Lines 42–43, 117–119 show both routes running, matching the reported `FileFindCache=1` and
`MenuFileCache=2`. This was not B (0/2). Title, dungeon and exploration tracks start (169–172).
The watchdog reports ten seconds without an update at step 256 (173). The session then continues
with dungeon and town music, a menu texture and a grass shader (208–211). No missing-font line,
exception report or indication of how the session ended. **Derived.** Both caches active is
insufficient to reproduce a startup crash. Neither cache has been isolated as the cause.

**Read.** Line 174 places a thread in d3dx9_27.dll. One stack word, 0x007610D8, immediately
follows the call at 0x007610D3 to the texture creation import via 0x009A1AC8 (IAT 0x00A28364).
**Unverified.** A scan can include stale words. It cannot attribute the whole pause to texture
creation or identify the cause of the earlier crash. The next useful evidence is a crash report
paired with OBNG.log from the same failed start. The 0.1.4 player INI ships 1/0.

**Unverified player report, Nexus 2026-12-20 12:37.** The GOG/MO2 player could no
longer reproduce the startup crash with both the 0.1.4 DLL and its default INI.
The cause of the earlier crash remains open.

### A crash at every fast travel, reported for 0.1.1 (2026-12-19, not reproduced)

A second player (no logs yet, setup unknown): "a CTD any time I fast travel". No scenario of OBNG's or OBVR's had
ever fast travelled (498 travel lines, all coc, cow, fw or player.moveto). OBVR has a hand-script line for it since
that day (`console-at <mark> fast-travel <marker>`, PlayerCharacter::FastTravel 0x0066F420 on the game's loop; OBVR
main 227e300b, tools/hand-scripts/fast-travel.txt: Waterfront, Anvil Lighthouse, Castle Skingrad, Weynon Priory).
Run with OBNG 0.1.2 (7a574594), one run each, both PASS, four travels returned, no crash:
- OBVR artifacts/hand-script/fast-travel/20261219-195455-slot1: a parallel slot, the Linux mod list, the as-played
  OBNG.ini (ActorFarWhole on).
- artifacts/shadow/fast-travel/20261219-195820: the Windows mod list, HDR on, `bSaveOnTravel=0`
  (`SCENARIO=<OBVR>/tools/hand-scripts/fast-travel.txt SAVE=OBVRHarness tools/measure-fight.sh`).
Not covered: the map menu itself (opened, clicked, closed), a travel on a horse, the travel's autosave, 0.1.1's
own DLL, Windows, the player's mods.

2026-12-20: a fast travel that hangs in its Loading menu (no crash) is found and fixed - GridMovePauseAhead held the
travel's own grid move when the loader was in a task (`cell-change-hitches.md`, the section of that day). The two
runs above would have passed with the menu up: `fast-travel.txt` asks only that the travel returned.

**Unverified player report, Nexus 2026-12-20 10:46.** After the 0.1.4 retest request
the player reported fast travel working again on the latest release. No crash log
connects the original crash to the loading menu hang.
