# Water reflections

Status: knowledge, written 2026-11-02 from OBVR's water work (the stable
capture, render/WaterReflectionHook.cpp; the reflection map's size,
render/WaterReflectionMap.h). Read in the decompile export
(`re/export/rea-all/functions/0x49bef0.c`, `0x49cbf0.c`, `0x49d7b0.c`,
`0x7c0d10.c`, `0x7c23c0.c`, `0x7c2420.c`) and in the EXE's bytes; the names
are proposals.

Marks: **read** = seen in Oblivion.exe 1.2.0.416, **measured** = seen in the
running game, **derived** = follows from those, **unverified** = not checked.

## The reflection map is 256 x 256 (read)

`WaterManager::RenderReflections` 0x0049BEF0 (`__thiscall(WaterManager*,
NiCamera*, ShadowSceneNode*)`; the name from OBVR's GameAddresses.h and TES
Reloaded) runs only with `bUseWaterReflections` (0x00B07050) and the byte
0x00B42F3E set. On its first run it makes the manager's camera (slot +0x00,
through 0x00401F00 / 0x0070D590) and, when slot +0x04 (the reflection map) is
empty, calls the renderer's create-by-size routine:

    0x0049BFA8  6A 00            push 0
    0x0049BFAA  6A 00            push 0
    0x0049BFAC  6A 00            push 0
    0x0049BFAE  68 00 01 00 00   push 0x100        ; the size
    0x0049BFB3  50               push eax          ; the renderer 0x00B43104
    0x0049BFB4  E8 ..            call 0x007C2420

0x007C2420 `(renderer, size, format, usage, x)` is `0x007C1B50(renderer,
size, size, format, usage, x)` - a square rendered texture, width = height =
256. TES Reloaded writes its `ReflectionMapSize` setting to 0x0049BFAF
(Hooks.cpp, "Constructor") - the second source for the site. It also writes
0x007C1045, 0x007C104F, 0x007C10F9 and 0x007C1103 ("RenderedSurface"): the
entries 7 and 0xE of the size table 0x007C0D10 (kind -> width, height,
format, usage; the create-by-kind 0x007C23C0 uses it), both 256 x 256 - kind
7 is made by 0x007DE8A0 into slots +0x100/+0x104/+0x10C of its object, kind
0xE by 0x004826F0 into +0x24; what those textures are is **unverified**.

The map is small for a reason of 2006: it is sampled through the water's
projective matrix with the waves' per-pixel offset, so it is blurred on the
water anyway. What it costs today (derived): at 1920 pixels over 75 degrees
of view a texel of it is six screen pixels, in a headset (2568 across 105
degrees, the capture 1.1 times the eyes' width) ten. The map is rendered
anew every frame from the mirrored camera, so each movement of the camera
re-quantises the reflected edges to the map's grid - a jump of up to a texel
on every move and none at rest. OBVR measures this as the water's reflections
"resetting" under a turning head (OBVR docs/controls-spec.md, "Open bug,
2026-11-01"), and the Nexus threads on reflections that change as the player
moves have the same shape. OBVR's `[Render] WaterReflectionMapSize` replaces
the immediate; TES Reloaded has done the same for years.

## What the reflection pass does (read)

In order, 0x0049BEF0:

- The water height from slot +0x44, or from 0x004CACE0 when 0x0065E5E0 says
  so (a cell's own water height); the camera mirrored about the plane z =
  height (the rotation built with 0x00716E00 / 0x0070FCC0 / 0x00710250 from
  the camera's rows at +0x64..+0x94, the position at +0x88 reflected) and
  written into the manager's camera at +0x30 (rotation) and +0x54 (position),
  the camera's +0x60 taken from |+0x94|.
- 0x007D6FE0 / 0x007D7280(7, ...) - a shader pass selection (name
  unverified); the sky (0x00B3F928) told to update when its bytes +0x200 or
  +0x204 are 1 and +0x20C is 1 (vtable +0x144).
- Nodes hidden for the pass by setting bit 0 of their flags at +0x18 (NiAVObject
  APP_CULLED): the two at 0x00B35230 and 0x00B35234, the one 0x00660110
  returns (the player's first-person node, derived from OBVR's use of that
  getter), 0x00B36094, and the node of every loaded cell in the outer ring
  of the grid - cells with x or y below `n` or at or past `uGridsToLoad - n`,
  with n = ceil(uGridsToLoad / the setting at 0x00B070E0) (0x00B06A2C is
  uGridsToLoad; the divisor's INI name is unverified; the cell from
  0x00482150(x, y), its node from 0x004CA790). All of them restored after
  the pass. TES Reloaded skips both ring loops for speed.
- The view-projection of the mirrored camera (the matrices at renderer
  +0x980 and +0x9C0 multiplied, inverted, transposed) carries the clip plane
  (0, 0, 1, -height) into clip space (D3DXPlaneTransform), render state 0x98
  (D3DRS_CLIPPLANEENABLE) set to 1 for the pass and 0 after; 0x004EA010(0,
  0.6) before and 0x004EA010(previous) after - a global flag byte 0x00B09AE5
  with two floats 0x00B2C718/0x00B2C71C swapped between 1 and 0 (what it
  gates is unverified; the 0.6 is dropped by the callee as decompiled).
- The scene rendered into the map through the renderer (vtable +0x4C of the
  object 0x007B7650 returns, the camera at +0xDC) with 0x00483CD0(0)
  before and 0x00483CD0() after.
- At the end the map is handed to the water shader singleton 0x00B45DCC at
  +0x108 (an NiPointer assign).

How the mirrored camera keeps its triangles' winding (read 2026-11-28 in the
pseudocode, for OBVR's mirror, docs/mirror-spec.md 12.2): `0x0070FCC0` builds
the matrix with the columns (1,0,0), (0,1,0), (0,0,-1) - the reflection about
z - and `0x00710250` applies it to the camera's column 0 (+0x64, +0x70, +0x7C,
the view direction) and to its column 2 with z negated (+0x6C, +0x78, -+0x84);
column 1 is not reflected but made again as the cross product of the two
reflected columns, and `0x0070FCC0` assembles the three. So the camera stays a
proper rotation (determinant +1) and its picture comes out flipped left to
right, which the water's projective lookup absorbs. The function sets no cull
mode: its only render state is 0x98, the clip plane (the pseudocode searched;
the instructions not checked). Derived: a mirror built this way needs no
change of D3DRS_CULLMODE, and the flip goes where the picture is shown.
**Modern engine:** the same for planar reflections, or a reflected view with
the cull mode flipped for the pass (a determinant -1 view matrix).

What the pass leaves out, per form type, is `TESWaterCullingProcess`
0x0049CBF0 (`__thiscall(process, NiAVObject*)`): for an object whose
extra-data list carries the marker 0x00B35ACC, the referenced form's type
(vtable +0x170, byte +0x04) is looked up: ACTI, CONT, DOOR, STAT (0x12, 0x17,
0x18, 0x1C) are dropped unless the byte 0x00B07078 is set
(bUseWaterReflectionsStatics - derived from the type set); APPA, ARMO, BOOK,
CLOT, INGR, MISC, WEAP, AMMO, SLGM, KEYM, ALCH, SGST unless 0x00B07080
(Misc); TREE, FLOR unless 0x00B07070 (Trees); NPC_, CREA unless 0x00B07068
(Actors). Everything else goes on to NiCullingProcess::Cull 0x0070DFB0
(knowledge/culling-and-draw-setup.md) unless 0x00B3521C is clear and the
plane test 0x0047DA70 on the process +0x90 says 2.

## The surface pass (read, in part)

`WaterSurfacePass` 0x0049D7B0 (`__thiscall(WaterManager*, NiCamera*)`)
builds the manager's other textures on demand: the height map at slot +0x08
256 or 128 a side by `bUseWaterHiRes` (0x00B07058; format 6, usage 0x72),
the displacement maps (+0x0C, +0x10) 256 a side, through the same
0x007C2420; the wave frames are rendered by 0x007B4900 with the shader of
kind 0x13/0x14 (0x007B4290). The reflection's share is only the final hand-over
through 0x004992C0 when the shader singleton exists. Not read further.

## Measured (OBVR, 2026-11-02)

OBVR's harness scenarios `water-turn-jitter.txt` (the map at 1024) and
`water-turn-jitter-engine.txt` (the engine's 256) took the right eye at
every frame while a synthetic head turned a tenth of a degree a frame at
the rocky north shore of Lake Rumare, and read the far shore's reflection
frame against frame (OBVR docs/controls-spec.md, "Measured and fixed,
2026-11-02"):

- The map's size did not change the reflection's behaviour under the turn:
  with 256 and with 1024 the reflection stood for four frames and jumped on
  the fifth, at the same frames. The jumps went with the player's position:
  OBVR's room follow moved the player 0.05 units every four to five frames,
  and at each such `Actor::Move` with a step (0x005EFAE0, from the walk
  update 0x0063C730 at 0x0063CB42, `dt` 0.03-0.07 s a frame, flags 2048) the
  engine re-grounded the player on that shore 0.6 to 1.0 units lower
  (measured: the feet -6.28, -6.82, -7.52, -8.17, -8.80, -9.44, -10.48 over
  thirty frames; with a zero step the feet never moved). The water's eye
  position constant (c9 of the water vertex shader, the camera's position)
  and the tile translations (c4-c6, the tile's place less the eye's) moved
  with the feet.
- **Read with it:** the engine calls the player's Move every frame from the
  walk update with the animation's step (zero while standing); a non-zero
  step on that rocky shore ends 0.6 to 1.0 units lower each time, which
  names the character controller's ground handling after a move
  (unverified which part: the proxy's ground probe, or a slide down the
  rocks).
- What the bigger map buys is the reflection's sharpness, not stability.

The water vertex shader's constants as uploaded there (read in the
running game): c0-c3 the view-projection, c4-c7 the tile's world matrix
with the translation relative to the eye, c8 = (3, 0, 0, 0), c9 = the eye's
position, c10 = (2 or 1, 1 or 0, 0, 57344) - names unverified.

## A modern engine

Planar reflections at the output's resolution or half of it, with temporal
accumulation, or screen-space reflections with a planar fallback for the
far shore; a 256 x 256 map re-rendered per frame is the 2006 trade of fill
rate for blur.

## Distant water flickers through the reflection (measured, OBVR 2026-11-06)

Nadi: far-off water reflections flicker, as the foliage did. OBVR's
harness scenarios `water-far-flicker-{capture,vanilla,noreflect}.txt` (Lake
Rumare north shore, the game's clock at its normal pace, the right eye at
every frame, thirty frames with the head still and thirty turning 0.02
degrees a frame), read by OBVR `tools/water-far-flicker.py`: per band of
screen rows the mean frame-to-frame change and the mean second difference
(|f[i+1] - 2 f[i] + f[i-1]|, grey 0..255: drift cancels in it, flicker does
not). Runs 20261106-093958, -094257, -094548.

| WaterReflectionMode | land (still) | far water | mid water | near water |
|---|---|---|---|---|
| 2 OBVR's stable capture | 0.24 | 3.49 | 2.45 | 2.21 |
| 0 the engine's own reflection | 0.23 | 3.61 | 2.53 | 1.71 |
| 1 nothing mirrored | 0.23 | 0.67 | 0.60 | 1.33 |

(the second difference, head still; turning gave the same water values.)

- **Measured:** the far water's flicker is the reflection's - five times
  more with it than without, the same with the engine's reflection and with
  OBVR's capture, and the same with the head still. The second difference
  is larger than the first there (3.5 against 2.6), so the far pixels jump
  back and forth rather than drift.
- **Measured since (the same day, runs 20261106-103505 to -111004, the game's
  clock at 0.0837 so a written frame is 13.9 ms of game time - the numbers
  came out the same as at the full clock, so the waves step once a rendered
  frame):**
  - The water's normal map flat (a copy filled with 0x8080FF bound in its
    place): the second difference 0.07 in every band. All of the flicker is
    the normal's shift of the reflection lookup.
  - The normal map is a render target of 128 x 128 with one level (sampler
    s1 of WATER000/001/006/007; format 21, min/mag linear, mip none). A copy
    with a full chain of levels, read trilinear, anisotropic 8 and 16, and
    with point minification and a level bias of 2: 3.5 became 3.1 to 3.4.
    Levels do not help.
  - Why (read in WATER000.pso, the same in 001, 007, 015): the lookup's
    world position is shifted by `nrm(normal.xy * fade^2, normal.z).xy *
    (4 + 2496 * saturate(distance * 0.0002))`, `fade = saturate(1 -
    distance / 8192)`. The shift is half the distance out to 5000 units, so
    its size on the screen does not fall with the distance (some hundred
    pixels per unit of normal), while a wave shrinks to under a pixel row
    from a few hundred units on. Even a normal averaged over many texels
    still moves the reflection by several pixels, row by row.
  - The two numbers rewritten to `4 + 0.4992 * min(distance, D)` (the
    WaterAA plugin, github.com/Naragorn/WaterAA): far water 3.5 -> 2.6 (D
    600), 1.4 (D 200), 1.1 (D 100); the engine's own reflection the same
    (3.6 -> 1.4 at D 200). Of the 10978 shaders in the packages only
    WATER000, 001, 007 and 015.pso define the pair 0.0002 and 2496.0.
- **Withdrawn:** the guess above this section's first version made - that
  missing mip levels of the wave texture are the cause - is measured false.

## The reflection under a camera that is not the player's (read 2026-11-28, OBVR's mirror)

Source: the decompile `0x49bef0.c`, OBVR `src/render/WaterReflectionHook.cpp` and
`WaterReprojection.cpp`, OBVR `docs/mirror-spec.md` 15.3.

- **Read:** 0x0049BEF0 takes the passed camera's world rotation (+0x64..+0x84) and position (+0x88..
  +0x90) and its world scale (+0x94) into the manager's own camera (slot +0x00: rotation +0x30,
  position +0x54, scale +0x60) mirrored about the water height.
- **Read (2026-11-28, second look) and measured:** it copies the passed camera's frustum unchanged into
  its own: `0x0070C190` (a frustum setter: copies l, r, t, b, far and the ortho flag into +0xEC.. and
  derives the near; the decompile lost its argument) is called at 0x0049C27A with ECX = the manager's
  camera (`MOV ECX,[ESI]`) and the argument EBX + 0xEC (`ADD EBX,0xEC; PUSH EBX`), EBX = the passed
  camera ([EBP+8] at 0x0049BF4B). OBVR's log inside its mirror render (2026-11-28 20:17, four lines)
  shows the manager's camera with exactly the scene camera's off-axis frustum (-0.416 0.102 0.049
  -0.506). The earlier version of this note ("no frustum write found") was wrong.
- **Read:** the stock water vertex shader hands the pixel shader the rows of c0-c3 (the scene camera's
  view-projection) in oT2-oT5 (OBVR WaterReprojection.h, the patterns its stable shader patches): the
  map is read at the scene camera's own clip coordinates.
- **Derived:** the reflection camera's up is the remade cross product R(right) x R(view) = -R(up): the
  true mirror's up turned over, the map the true reflection upside down. A water point at the scene
  camera's tangents (X, Y) stands in it at (X, -Y). The lookup (u, v) = (0.5 + 0.5 x, 0.5 + 0.5 y) of
  the scene's clip coordinates - v read upward, which undoes the flip - meets the map exactly when the
  frustum is symmetric top to bottom (t = -b), which the flat game's always is (and OBVR's eyes', -1.402
  1.402 1.091 -1.091 measured). For an off-axis frustum it misses by -(t + b) / (t - b) of the map's
  height (0.82 for OBVR's hand mirror), and the map covers the tangents [-t, -b] of the true reflection
  instead of [b, t]: most of the water seen is not in it. Handing the engine the frustum with top and
  bottom mirrored (t' = -b, b' = -t) makes the map and the lookup agree for any frustum (OBVR
  `EngineReflectionFrustumFor`, mirror_water_test, docs/mirror-spec.md 16). The pixel shader's own
  bytecode is not read; the lookup's form is derived from the vertex shader and from the flat game
  being right. Unverified: that the scene camera's projection ignores its port (OBVR's mirror renders
  into a corner) as the water camera's full-target one does.
- **For a modern engine:** a planar reflection per view, keyed on the view's camera and frustum, not
  on a global "player camera"; any replacement that rebuilds the reflection from one tracked camera
  (as OBVR's head-independent capture does for the two eyes) must be bypassed for other views. A
  planar reflection's camera is best the true mirror image (determinant -1, the cull mode flipped for
  the pass) with the lookup through its own view-projection: then no symmetry of the frustum is
  assumed. Oblivion's proper-rotation trick with a screen-space lookup is only right for frustums
  symmetric top to bottom - stereo eyes with off-axis frustums, or any off-axis view, break it.

## What a bigger reflection map costs (measured, OBVR 2026-12-02)

OBVR's `[Render] WaterReflectionMapSize` writes the map's side at 0x0049BFAF. In the headset 2048 a side
stopped the reflected walls' edges from crawling under a head turn, where 1024 still showed it (Nadi,
Pimax Dream Air, 4028x3380 an eye; the capture is rendered anew from the head's rotation every frame).

Measured at Anvil's harbour before The Flowing Bowl, noon, clear weather, RTX 4090, the real SteamVR at
90 Hz, six harness runs (OBVR `tools/hand-scripts/perf-anvil-water-1024.txt` / `-2048.txt`, GPU time a
frame from SteamVR's frame timing, the median facing the water): 8.7 to 9.2 ms at 1024, 9.2 to 12.35 ms
at 2048. The 2048 run against the 1024 run beside it: +0.43, +0.92 and +3.17 ms; the same settings twice
gave 12.35 and 9.17 ms, so the third pair's figure is run-to-run spread as much as cost. The smaller
figures fit the fill: 3.1 million texels more a frame against the two eyes' 27 million pixels.
Source: OBVR docs/performance-spec.md, "The water's reflection map at Anvil's harbour".

Derived, not measured: the reflection pass draws the scene once more for those texels every frame, so its
cost grows with the map's area; a modern engine would filter the reflection read or keep the map's
content steady in world space instead of buying texels.

## The size on the flat screen (measured, OBNG 2026-12-31)

OBNG's `[Fix] WaterReflectionMapSize` (1024, on without a line in the INI) replaces the same immediate before the
first update step, when every plugin has loaded. OBVR loads after OBNG and refuses to write over a size that is not
256, so a write at OBNG's load would have taken OBVR's setting away. **Measured**: with OBVR at 2048 OBNG leaves it.

Oblivion Reloaded E3 writes its `WaterReflectionMapSize` (OblivionReloaded.ini) to 0x0049BFAF without looking at what is
there (**read**, 0x100280DD in the DLL of 3.6.0mc). **Measured** on the Deck, flat, 2026-12-31, OBNG.dll 5742cfc7, one run
each, no crash, from OBNG.log: beside E3 3.6.0mc OBNG leaves its 512, beside E3 Extended 1.0.0-beta its 1024. An E3 set
to 256 looks like the game's own size, and OBNG makes it 1024. The log shows the value in the code; the size on the
graphics card was not read in these runs. Engine Refinements 1.1.0-beta does not hold the address (**read**).

**Read** (the target's constructor 0x007D6BD0, the EXE and tes4decomp-public): it compares the shared depth buffer's
width (0x007D6CB7) and height (0x007D6CC7) with the target's and makes a buffer of its own through 0x0070BE00 when the
shared one is smaller, so a map larger than the screen is fine (**measured** at 1280x800 with 1024 to 4096). In
tes4decomp-public the loss of the device releases those buffers and makes them again
(NiDX9AdditionalDepthStencilBufferData::ShutdownAll, RecreateAll); **unverified** in the EXE and in the game.

**Measured** on the Steam Deck, flat, 1280x800, HDR, all four bUseWaterReflections* options on, Lake Rumare
(`tools/hand-scripts/obng-water-map-cost.txt`), exclusive, two runs a size in mixed order, `[Probe] GpuPasses`:

| size | reflection, GPU ms | frame, ms (water in view) | frame, ms (sky only) | GPU load |
|---:|---:|---:|---:|---:|
| 256 | 0.28 | 7.31 | 7.35 | 55 % |
| 512 | 0.30 | 7.32 | 7.29 | 56 % |
| 1024 | 0.40 | 7.39 | 7.38 | 59 % |
| 2048 | 0.98 | 7.56 | 7.55 | 72 % |
| 4096 | 2.49 | 10.70 | 10.56 | 89 % |

Up to 2048 the processor sets the frame time there; the GPU clock moved between 860 and 1010 MHz (1400 at 4096). The
map is rendered outdoors whether water is in view or not, hence the same cost for the sky.
These are runs of the 0.1.6 build (OBNG.dll 5742cfc7), which has no `[Route] WaterReflectionEvery`; where that is on, the
reflection rests while no water is in the picture. The cost with it was not measured.

The pictures (`obng-water-map-size.txt`, looked at, one run a size): at 1280x800 the mirrored city wall is a blur with
stairs at 256, better at 512 and clear at 1024; 2048 adds little, and 4096 makes the water at the shore grainy (more
texels than pixels, and the map has no mipmaps - derived). At 3840x2160 256 is worse, 1024 still shows small stairs,
2048 is clean and 4096 adds little. So 1024 for everybody, 2048 for a 4K screen. Sizes between were not looked at.

## The reflection map has one sample a texel (OBVR 2026-12-02)

Read: the map is a rendered texture (0x007C2420 from 0x0049BFAE), and a Direct3D 9 texture cannot be
multisampled - so every reflected edge is a staircase of whole texels, rendered anew each frame. That is
the crawl under a head turn that a bigger map only shrinks.

Built in OBVR (`[Render] WaterReflectionSamples`, render/WaterReflectionStandIn.cpp): while
RenderReflections 0x0049BEF0 runs, the map's surface is answered at SetRenderTarget with a multisampled
surface and a depth buffer of the same samples, and resolved into the map with StretchRect when the
engine binds its next target. Tested on a device outside the game (Windows' d3d9 and DXVK 3.1.1, RTX
4090): a slanted edge has no texel between its two colours with one sample and 122 of 1521 with four.
Not measured then: the cost and the picture in the game.

Measured in the game the same evening (OBVR main ee42e991, docs/controls-spec.md and
docs/performance-spec.md there; Windows, DXVK 3.1.1, RTX 4090, SteamVR, 4028x3380 an eye):

- The engine's render takes the stand-in: one candidate target a render, no refusal in six runs.
- The map at Anvil's harbour, texels on a hard edge that hold a value between its two sides: 72 of
  6131 at 1024 (1.2 %), 207 of 12830 at 2048 (1.6 %), 1659 of 6129 at 1024 with four samples
  (27.1 %). A bigger map halves the step and does not soften it; the samples soften it at the smaller
  map's sharpness.
- The cost on the harbour, SteamVR's GPU time a frame at the median, two runs each: 8.41/8.68 ms at
  1024, 8.95/9.44 ms at 2048, 9.16/9.34 ms at 1024 with four samples. Four samples at 1024 cost what
  2048 costs (the same number of samples to fill, plus the resolve) - about 0.65 ms here.
- Not measured: whether the softened edge crawls less under a turning head than 2048's finer
  staircase (the waves' own change from frame to frame hides it in the eye's picture; the headset
  decides), two samples, and samples on top of 2048.

What a modern engine does instead: render the reflection into a multisampled target (or resolve it
temporally in world space) and keep alpha-tested foliage out of the staircase with alpha to coverage -
multisampling alone does nothing for edges cut by an alpha test.

## Missing reflected terrain at A Strange Door (2026-12-20, 543d0d5)

**Read** in PC 1.2.0.416, checked against tes4decomp's names and the second reader of the flag below.

- TESWaterSystem::RenderWaterGroupStencil 0x0049BEF0 sets the reflection byte 0x00B42CE8 at
  0x0049C4CC and clears it at 0x0049C809. It sets clip plane zero at 0x0049C70E, enables mask 1
  at 0x0049C723, finishes drawing at 0x0049C778 and disables clipping at 0x0049C794.
- BSShaderAccumulator::RegisterObject 0x007AD270 tests that byte at 0x007ADA04. The main view
  jumps to 0x007ADA44. In the reflection, 0x007ADA11..0x007ADA31 skips passes 0x168..0x17B
  except 0x16E and 0x16F. That excludes the usual actor shadows 0x177..0x17A. RenderPassList
  0x007AC9A0 also checks the byte and remaps the land passes 0x49 and 0x16F to 0x48 and 0x16E.
- OBNG's builder hook at 0x00864078 adds the corresponding Lighting30 shadows 0x14E..0x151
  (Lighting30ShadowLogic.h). These get past the game's filter. Lighting30Shader::SetupTransformations
  0x007FB6F0 selects those four IDs at 0x007FC536 and writes the shadow frustum into clip planes
  zero through five on both paths (0x007FC752 and 0x007FC7A2).

**Derived** from those writes and the comparisons below. Plane zero can then clip later reflected
terrain to a shadow boundary that moves across the water as the camera turns. Filter at submission
because the builder's cached records serve both views. The 33-byte replacement at 0x007ADA11 adds
only the four Lighting30 shadows to the reflection exclusions. The main view keeps its original
jump. If the code or either exit fails the byte check or the write fails, OBNG leaves the added
shadow records off and logs why. The existing Lighting30Kinds and Lighting30Shadows switches apply.

**Measured** with Lighting30ReflectionTest on Linux x86. The game's filter failed the new expectation
first at 0x14E. The replacement agreed exactly with the corrected rule on all 65,536 IDs in both
views. Only four reflection decisions changed. The test also covers both byte check failures and
a refused write.

**Measured** with `tools/hand-scripts/obng-lighting-bawn.txt` on Steam, xOBSE 22.13, Proton/DXVK.
Each run used `--headless --parallel --exclusive --no-steamvr` with the Dream Air stand-in at 72 Hz,
the 0.1.4 player INI, HDR, no bloom or MSAA, WaterAA off and water reflections enabled for statics,
trees, actors and misc. The script uses the game's reflection camera and captures the back buffer.
A harness PASS checks capture and completion. Compare the pictures separately.

At `right` (215 degrees), sample the water below the wall, free of foreground actors, in
`OBVR-Eye-Right-right-f00.png` (2018 x 1688). The rectangle from (1820, 915) inclusive to
(2000, 995) exclusive has 14,400 pixels. Dark means all three channels below 40. Compare mean
absolute error per channel on the 0..255 scale against 0.1.4 with Lighting30Kinds off.
Allow 15 per channel for ripples and the small differences in arrival position. The 0.1.4
test DLL landed at X 88960, the other three runs at X 88984. The near view alone is unreliable.
In an earlier capture at X 88943 (20261220-193020-slot1) a blue wedge cut through the bank
there. At X 88984 the wedge was gone, but turning right still lost the reflection.

| Run under obng-lighting-bawn | DLL | Lighting30Kinds | Dark | Mean absolute error R / G / B | Shadow records added |
| --- | --- | ---: | ---: | --- | ---: |
| 20261220-193806-slot2 | 0.1.4 (4ad7183) | 0 | 0.01% | reference | off |
| 20261220-194421-slot2 | 0.1.4 (4ad7183) | 1 | 99.99% | 47.15 / 51.22 / 47.55 | 94 |
| 20261220-195019-slot2 | 0.1.4 + 543d0d5 plugin changes | 1 | 0.01% | 2.68 / 2.90 / 3.01 | 128 |
| 20261220-201311-slot2 | 543d0d5 | 1 | 0.08% | 4.31 / 4.98 / 5.15 | 156 |

All four runs completed. Both patched builds logged the filter at 0x007ADA11 and showed the
reflected bank while turning and moving. Each stayed inside the per-channel tolerance.

**Unverified** on the reporter's GOG / MO2 / xOBSE 22.15 setup and on native Windows D3D9.
The measurements are of the game image. Earlier flat pilots lacked the expected eye captures
and the two obng-bawn-map pilots failed their raw map expectation. The game's camera produced
back buffers in those two runs but no internal reflection texture dump.

### The same fault at the Waterfront (2026-12-22)

A second report (Nexus, 2026-12-21, version not named) had reflections cut off and flickering along the Waterfront's
arc, gone with Lighting30Kinds=0. **Measured** with `tools/hand-scripts/obng-lighting-waterfront.txt`, set up as the
Bawn runs, the packaged DLLs and player INIs, one run each. The figure is the share of pixels in rows 45 to 85 % of the
blurred picture that differ by more than 20 of 255 from 0.1.5 with Lighting30Kinds=0:

| Run | DLL | Lighting30Kinds | heading 0 | 30 | 60 |
| --- | --- | ---: | ---: | ---: | ---: |
| 20261222-075302-slot1 | 0.1.5 | 0 | reference | | |
| 20261222-075305-slot2 | 0.1.4 | 1 | 5.0 % | 6.3 % | 6.2 % |
| 20261222-074920-slot1 | 0.1.5 | 1 | 0.0 % | 0.0 % | 1.7 % |

With 0.1.4 the far shore's reflection is missing and the water shows the sky there. With 0.1.5 it is whole. The 1.7 %
includes an actor at the picture's edge; at 90 and 120 degrees an actor stands in front, so those were compared by eye
and are whole too. At the Imperial Prison Sewer 0.1.4 and 0.1.5 look the same: that view did not show the fault.
OBNG 0.1.5 does not change the map's size (0x0049BFAF); only OBVR did then. **Unverified**: the reporter's version and setup.
