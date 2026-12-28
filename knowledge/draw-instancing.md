# Draw instancing: what Oblivion's draws share and what an instanced path would carry

Measured 2026-11-12 on Linux (DXVK, the Windows mod list, single pass, the culler off) with OBNG's instance
count (`[Route] StereoDrawTimer`; `plugin/src/InstanceGroupLogic.h`, `plugin/src/StereoDrawTimer.{h,cpp}`);
the numbers per run in `docs/performance-backlog.md` ("U1", "V1", "W1").

## How many draws could be one

Per eye pass, keyed by the geometry's model data (+0xB4) and the pass object (shader+0x3C): 34-39 % fewer draws at
Anvil's docks (1 078-1 113 pass setups a pass), 39-44 % in the Imperial City's Market District (758-979); groups up
to 12 and 25-30. (measured)

## What differs between copies of a mesh

Within a group of one mesh and pass (measured; property slots by type as knowledge/shadow-light-list-remove.md
names them, layouts from xOBSE's NiProperties.h / NiNodes.h):

- the same: textures (texturing property, 98-100 %), the shader property's class and flags (100 %), the programs
  (100 %), mostly the lights (89-100 %);
- an object of its own each, mostly equal in value: the material (values differ in 16-35 %) and the shader property
  (its alpha differs in 16-35 %) - the alpha of objects fading in and out (derived);
- per object anyway: the world transform, and with it everything the engine uploads in model space
  (ShadowLightShader::SetupTransformations 0x007C9230, knowledge/culling-and-draw-setup.md: the inverse world, the
  lights' model-space positions 0x007C9140, the shadow projection, the packed world).

## Which programs

The grouped draws' pass objects: 2-4 cover 80 %, 3-6 cover 90 %. Their programs, by the bytecode the device holds
(IDirect3DVertexShader9 / IDirect3DPixelShader9::GetFunction, FNV-1a) matched against the entries of
`Data/Shaders/shaderpackage0NN.sdp` (format: three dwords - 100, the count, the data size - then per entry a
0x100-byte name, a dword size and the bytecode); disassembled with vkd3d-compiler (`-x d3dbc -b d3d-asm`):

| share of the grouped draws | vertex program | pixel program | vertex constants read | pixel constants read |
|---|---|---|---|---|
| 56-81 % | SLS2003.vso (vs_2_0, 33 instructions) | SLS2003.pso (ps_2_1, 22, 4 samplers) | c0-c3, c13, c23, c24, c28, c29, c31-c33 | c1, c2, c7 |
| 9-30 % | SLS2073.vso / SLS2075.vso (22) | SLS2080.pso (88, 1 sampler) | c0-c3, c8-c11, c16, c23 | c0-c6 |
| 4-6 % | SLS2013.vso (43) | SLS2018.pso (32) | c0-c3, c13, c23-c25, c28, c29, c31-c33 | c1-c3, c7 |
| 3-6 % | PAR2002.vso (41) | PAR2002.pso (28) | as SLS2013 | c1, c2, c7 |
| up to 4 % (town) | SM3004.vso (33) | SM3LL011.pso (185) | c0-c3, c15, c16, c21, c22, c24-c26 | c0-c18 |

Read in SLS2003.vso's instructions (the meaning derived from the use, not from the constant map's ids): c0-c3 the
model-view-projection rows (oPos), c13 a direction dotted with the tangent, binormal and normal (a light direction in
model space), c23.xy the fog's start and range (`(c23.x - |pos|) / c23.y` into oD1.w), c24 the fog colour (oD1.xyz),
c28/c29/c31 three rows of a matrix on the model position and c32/c33 scale and offset - texture coordinates oT7 the
pixel program samples s6/s7 with (a projected shadow or canopy map). The pixel program: c1.w scales the alpha, c1.xyz
and c2 colours, c7 two switches.

## What an instanced path would take (derived)

Per instance the world transform (from which the vertex program derives model-view-projection, the model-space light
direction and the oT7 matrix, with the view-projection, the world-space light direction and the shadow matrix given
once) and an alpha; the fog and the light colours once. That means instanced versions of the vertex programs above
and pixel programs that take the alpha from an input instead of c1.w - for SLS2003 alone a 33- and a 22-instruction
program, covering most of the gain - plus a draw path that collects a pass list's draws of one mesh and pass into
one call with a per-instance stream (SetStreamSourceFreq). Not read yet: where c28-c33 are computed (0x007C9230's
step 7 names the shadow projection 0x00B45498 and the packed world 0x00B45560) and whether the material and shader
property's alpha are the only per-instance values the pixel side reads.

## The constant tables, and what the order of draws allows (2026-11-12)

The programs keep their D3DX constant tables (CTAB, read with a small parser over the bytecode): SLS2003.vso -
ModelViewProj c0x4, LightDirection c13, FogParam c23, FogColor c24, ShadowProj c28x4, ShadowProjData c32,
ShadowProjTransform c33; SLS2003.pso - AmbientColor c1, PSLightColor c2, Toggles c7, BaseMap s0, NormalMap s1,
ShadowMap s6, ShadowMaskMap s7 (and ps_2_b, not ps_2_1 as vkd3d prints it); SLS2073.vso - ModelViewProj c0x4,
ObjToCubeSpace c8x4, LightPosition c16, FogParam c23; SLS2080.pso - PSLightColor c2, ShadowMap s6. The pixel
program's alpha is `BaseMap.a x AmbientColor.w` (read).

Hardware instancing in D3D9 needs a vs_3_0 vertex program (Microsoft Learn, "Efficiently Drawing Multiple Instances
of Geometry (Direct3D 9)": "This technique requires a device that supports the 3_0 vertex shader model"; the DirectX 9
SDK's "Vertex Stream Frequency": stream frequency "is ignored ... if the current vertex shader set is less than version
3_0"), and a hardware vs_3_0 pairs only with a ps_3_0 (the shader model 3 rules as quoted on Stack Overflow
13913691, not read in Microsoft's own page) - so both programs are rewritten, not patched.
`plugin/shaders/SLS2003Instanced.hlsl` is that pair, translated from the disassembly line by line, the model-space
constants rebuilt from a per-instance world transform; vkd3d-compiler builds it (vs_3_0: 153 instructions against the
original's 33 - vkd3d does not fold the matrix products; fxc would, not available on Linux).

Order (measured, runs `obng-profile-anvil-docks/20261112-162150`, `obng-profile-market/20261112-162422`): in draw
order a pass has 134-182 (docks) and 281-298 (town) runs of consecutive draws with one pass object, the longest
118-160 draws; grouping only inside a run leaves exactly as many groups as grouping over the whole pass (39-40 %
fewer draws at the docks, 50-51 % in the town). So an instanced path that only reorders inside a run - which keeps
every additive pass after the pass it adds to - loses nothing. (Skinned and direct draws between two whole draws are
not in the count: an upper bound.)

## The instanced path as built (2026-11-12, `[Route] DrawInstancing`, off by default)

`plugin/src/DrawInstancing{,Logic,Device}.{h,cpp}`, `plugin/src/RoutedDrawDevice.h`,
`plugin/shaders/SLS2003Instanced.hlsl` (bytecode by `tools/build-shaders.sh`). Two patches: the entry of
BSShaderAccumulator::RenderPassList 0x007AC9A0 (the list's begin and end) and DrawRenderPass 0x007A9820's step
0x007A983B (`mov [0x00B42EB8],esi`: after it published its pass id and record, before the record's light constants
and draw). A record waits when it is the walk's item but not the list's first, not skinned, opaque (shader property
and material alpha 1, no blending alpha property), writes depth, has one render pass, and its shader, pass id and
shader flags drew with SLS2003 before (learned per key from the records drawn at once; a key seen with two pass
objects or programs is never predicted again). At the list's end each group of two or more is drawn once: the
leader goes through DrawRenderPass's own body again (a trampoline of its original entry bytes, past the culler's
detour) and the whole draw's device call becomes one instanced draw; singles go through DrawRenderPass again as
they were. Mode 1 draws every record itself in the new order and compares the constants.

What the copies of a group must share (the group key), read and measured:

- the pass id, the mesh, the shader; the fog, renderer-specific, texturing and wireframe properties by pointer;
  alpha, stencil, vertex colour and z-buffer properties **by value** (each copy may own an equal object - by pointer
  they split 16 % of the records, measured in the splits line);
- the shader property's class, flags and light scale (+0x94), the material's values, the effect state's words;
- the record's lights (2 all, 1 the first: `DrawInstancingLights`; with the first only nothing in mode 1 came out
  apart - the SLS2003 pass reads no point light);
- **the record's dword at +0x04**: its byte +0x07 at 0 turns the pixel program's fog off - `Toggles` (c7) is the
  global 0x00B46688 (registered by name in 0x007CC280), and 0x007C9F30's end writes `Toggles.y = 0` when
  `[current record]+7 == 0` (read in the pseudocode; measured: 734 members of one key apart in c7.y alone until the
  dword went into the key).

What the instanced draw rebuilds (measured in mode 1, runs below; class C):

- ModelViewProj: the leader's c0..c3 times the inverse of its packed world (0x00761AE0: rotation times scale,
  translation minus the origin 0x00B3F92C, read) on each copy's packed world: largest row error 3e-6 to 9e-6 over
  103 000 to 181 000 copies a window; once in a run 2e-4 (a rock 13 000 units off, scale 1.12 against 0.92).
- LightDirection c13: taken back by the leader's rotation and scale, normalised in the program: 1 - cos <= 3e-14.
- **c28..c31 ("ShadowProj") are the draw's own world rows** in the pass these draws are in (pass id 132): the
  rotation without the scale, the absolute translation, last row (0, 0, 0, scale) - 0x00B45560 of 0x007C9230's B40,
  while its shadow projection 0x00B45498 was not computed (the descriptor 0x00B4501C's byte +8 at 0). Exactly equal
  for every copy checked (largest error 0); not one affine map of the packed world for copies of other scale (22 %
  of the copies 2e-3 to 0.59 apart when derived from the leader). The instanced program computes them per copy from
  a fourth instance row (absolute translation, scale) when the leader's registers have that form (ShadowMode c34).
- fog and shadow data, pixel constants c1, c2, c7, textures of stages 0, 1, 6, 7, programs and declaration: equal
  for every copy.

**Geometries with more render passes cannot wait** (measured): their later passes, in other lists, test against the
depth this pass writes, and the instanced positions are not the engine's bit for bit - Anvil's barrels lost the
highlight on their iron bands in the instanced frames (run `obng-anvil-bc-eyedump/20261112-173950`, frames alternating
on and off: the bands apart only across the two kinds of frame); with those geometries drawn at once the difference
was gone (`20261112-174831`: in the barrels' region the instanced-against-plain difference no larger than between two
frames of one kind; the pixels left apart across the kinds sit on animated people, leaves and clouds). Allowing them
needs clip positions bit-identical to the engine's (the ModelViewProj per copy and eye computed as the engine does).

## The one pass (Lighting30Shader): what an instanced draw of it would carry (read 2026-11-30)

Since `[Probe] Lighting30Kinds=1` (as played) nine in ten lit still draws are the one pass's (knowledge/culling-and-draw-setup.md,
"The census"), and the route above groups nothing: it only knows SLS2003's programs. Read in tes4decomp-public (names from its
PDBs) against the addresses OBNG had; the programs in shaderpackage004.sdp with tools/re/sdp-shader.py.

**How a record's lights reach the program (read).**

1. DrawPass 0x007A9820 clears the light slots (0x007ECB20) and hands each of the record's lights to 0x007EE390, which for a
   geometry of shader type 0x1B calls 0x007EDCD0: light slot i into the pixel constants - c(10 + 2i) the world direction of the
   directional light (w 1) or a point light's world position with its radius (the light's specular red) in w, c(9 + 2i) its
   colour times its dimmer, the property's darkness scale and the shadow LOD dimmer; the first light's ambient goes to c0.
2. UpdatePipeline 0x007FF4A0: the material's emittance added to c0 (or into c4 with a glow map), c3.r the material's alpha, c5
   the pass mask (specular from the property's flag bit 0), c6 = (1, lights - 1 capped by the program level, the material's
   shininess, 1 when the mesh has vertex colours), the fog property into the vertex constants c15 / c16, the program chosen by
   pass id and specular (UpdatePass 0x00862B40), the diffuse and normal map from the shader property into stages 0 and 1, a
   depth bias for flag 0x80000.
3. SetupTransformations 0x007FB6F0: the model transform (ModelViewProj c0 - c3), and once per rendering pass (the property's
   byte +0x100, cleared by SetupRenderingPass 0x007FB400) the inverse world applied **in place** to the light constants:
   directions into model space and normalised, positions into model space, every radius divided by the world scale; the eye
   position into model space (vertex c14, pixel c1, the specular). With the projected shadow's vertex program the world rows
   into c21 - c24 (rotation without scale, the absolute translation, last row (0, 0, 0, scale)) and ShadowProjData c25 / c26.

**What the programs read (read).** SM3000.vso (plain; SM3002.vso the same with the vertex colour): c0 - c3, FogParam c15,
FogColor c16; it hands on the tangent, binormal and normal (oT3 - oT5) and the position (oT6) in model space, the fog from the
length of the clip position. SM3004.vso (with the projected shadow) adds c21 - c26. SM3000.pso: AmbientColor c0, MatAlpha c3,
ToggleADTS c5, ToggleNumLights c6, LightData c9 ..; it normalises t3 - t5 (`nrm_pp`), takes LightData - t6 as the light vector
and |d| / radius for the falloff.

**What follows (derived).** Everything per object - the lights too - is in model space: two copies of one mesh under the same
lights get different light constants. An instanced draw can still keep every pixel constant as the engine uploaded it for the
group's first copy (the leader): each copy's vertices are moved into the leader's model space by M = W_leader^-1 x W_copy (rotation
times scale and translation, three float4 rows a copy), the instanced vertex program puts out M v as oT6 and through c0 - c3 as
the clip position (per eye the device's own c0 - c3, no derived matrix), and M's rotation and scale on the tangent frame, which
the pixel program normalises. Under the same lights the leader's model-space lights are those lights for every copy; distances
and radii scale together. The same lighting with other float rounding: class C. With the projected shadow c21 - c24 have no
form that M can carry (they leave the scale out of the rotation), so those copies need their own world rows as a fourth and fifth
instance row, as SLS2003's ShadowProj above - a second step.

**The game's pixel programs can stay (read and derived, not tried in the game).** DXVK applies a stream's frequency whatever the
shader model of the vertex program (DeepWiki on doitsujin/dxvk: D3D9DeviceEx::SetStreamSourceFreq and BindInputLayout set the
input rate and divisor from the stream frequency "with no shader-model-version check"). Both games draw through DXVK (the Windows
game has its d3d9.dll and dxvk.conf; knowledge/culling-and-draw-setup.md, DXVK v3.1.1). So one new vs_2_0 program a vertex program
(SM3000 and SM3002 first) is the whole shader work, and the game's ps_2_x programs - with `[Probe] Lighting30Clip`'s change -
draw unchanged. On native Direct3D 9 the vs_3_0 rule above holds; the route has to check that it runs on DXVK and stay off
otherwise. Packages 009, 018 and 019 hold ps_3_0 builds of the same programs (LightData x30) - not checked further.

**What the copies of a group must share** (derived from the three steps): the mesh, the pass id (one render pass only: no
environment map, decal or texture-effect record on the geometry - the multi-pass rule above), the shader property's flags and
its diffuse and normal maps, the material's values (alpha, emittance, shininess), the record's light set (its members; the order
matters only beyond the program's light count), the property's darkness scale, the fog property, the alpha and stencil
properties by value; unskinned.

**Lights of their own for each copy are not possible with the game's pixel programs** (derived): they read the lights from
constants, and only t1 and t2 of the interpolators are free. That needs new ps_3_0 programs that index a light table by light
numbers each copy brings - a rewrite of every lighting pixel program (twenty, with the clip). So the census's "instancing as good
as the light-keeping precombine if each instance carries its own lights" (culling-and-draw-setup.md) is the large version; the
version with the game's pixel programs groups only copies of one mesh under one light set.

**What the route above gives to it** (read in plugin/src/DrawInstancing*): the wait at the record step, the flush at the list's end,
the leader's replay through DrawRenderPass's body, the instance buffer with its device Reset hook, the instanced draw with
everything put back, the stereo draw's two device draws, mode 1's comparison, the summary. New: the prediction (SM3000.vso /
SM3002.vso by bytecode instead of SLS2003), the key above, the instance rows (M instead of the derived ModelViewProj and light
direction) and the vertex programs.

**How many groups that leaves (measured 2026-11-30, `[Probe] DrawKindCensus`, build aa38d283, run
obng-profile-anvil-harbour/20261130-210138, as played, steady windows).** The census counts still draws by mesh, shader class,
diffuse texture and an order-free hash of the shader property's lights ("by mesh under one light set"):

| an eye pass | Anvil's harbour at night | Market District at noon (obng-profile-market/20261201-092532) |
|---|---:|---:|
| still draws | 1 604 - 1 621 | 847 - 883 |
| distinct meshes (grouping by mesh alone) | 816 - 825 | 373 - 393 |
| by mesh under one light set | 1 011 - 1 021 | 374 - 394 |

Derived: grouping with the game's pixel programs leaves about 1 015 draws of 1 615 in the harbour, 37 % fewer (by mesh alone
49 %); in the market at noon the lights split nothing (about 380 of 870, 56 % fewer). At the 2.6 us
a draw of the census section that is about 1.6 ms a frame at most; the SLS2003 route above saved about 1 us a copy net of its
waiting (0.25 ms for 250 copies), so 0.6 - 1.6 ms is the range, nearer the low end until measured. The census's light hash is the property's list, not the record's array
(the sun first, no shadow lights): an estimate of the key, not the key.

## The one pass instanced (built 2026-12-01, `[Route] DrawInstancing=2`, on in both games since 2026-12-01)

`plugin/src/Lighting30InstancingLogic.h` (+ test), `DrawInstancingOnePass.{h,cpp}`, `DrawInstancingLearnLogic.h` (+ test),
`plugin/shaders/Lighting30Instanced.hlsl` (vs_2_0, four entries), the device side in `DrawInstancingDevice.cpp`. Class C. The
route as above; new: the kinds of programs (SLS2003, and on DXVK the one pass's SM3000 / SM3002 / SM3004 / SM3006 by their
bytecode), the instance rows M = W_leader^-1 x W_copy with the copy's absolute translation and scale as the fourth row (the
projected shadow's form), the game's pixel programs and constants left as the leader's draw set them.

**Measured on the way (Anvil's harbour at night, mode 1 unless said):**

- The one pass's lighting records outside draw with **SM3004 / SM3006** (the projected shadow), hardly with SM3000 / SM3002
  (the learning line, run 20261201-100018: 916-byte SM3006 the commonest program noted, no SM3000). Its other programs -
  SM3013 / SM3014 (636 bytes, the cube-map pass), SM3018 (368) and others - are not instanced.
- **The dynamic effect state splits copies for nothing** in the one pass (it takes its lights from the record): with it in the
  key 13 290 records a window in groups of two or more, without it 224 447 (runs -100607, -100936). Left out for
  Lighting30ShaderProperty's records since.
- **The specular fade splits copies on purpose**: `[Probe] Lighting30SpecularFade` writes each copy's fade by distance into
  ToggleADTS.w (c5), so copies between fSpecularLOD1 and 2 differ there (900 of 143 450 apart in c5 alone, run -101333). The
  fade, computed with the probe's own logic, is a key word now (10 281 records a window kept apart by it).
- **Mode 1 clean** (run -101756): 138 107 copies; ModelViewProj largest 3.7e-6, light direction 1.3e-14, eye 5.9e-5 (relative),
  shadow rows 0, every other register, map and program equal. The point lights were 657 copies over a relative 1e-4
  (largest 1.7e-4) - the engine's own float rounding at |x| near 2e5 (a step of 0.016) - and are judged in units since
  (tolerance 0.1).

**Mode 2 against off, by frame (run obng-profile-anvil-harbour/20261201-102144, build 21d9d460, as played):** about 175 instanced
device draws a frame (both eyes) over about 245 records, 0 fallbacks; the pass lists' draws **0.17 - 0.22 ms a frame less**
(3.27 - 3.35 against 3.46 - 3.55 ms, five steady windows; 5 - 6 %). An instanced device draw costs 0.42 us. Derived: about 155
draws a frame saved at about 1.3 us each - far below the census's ceiling (1 015 groups of 1 615), because the groups are
formed per pass list and flush (six a frame) and by the record's ordered light array; what splits them is the next question.
(Correction, see below: the route counts records only in the frames it is on, so with `DrawInstancingAlternate=2` its
"a frame" numbers are half the real ones - about 310 draws a frame saved, about 0.65 us each.)

**What keeps the groups small (measured 2026-12-01, run obng-profile-anvil-harbour/20261201-110352, the splits line with the
frame's counts, `DrawInstancing=2` without alternation, four steady windows).** A frame: about 1 330 records in the pass lists,
1 050 of them waited, 6 flushes (4 list ends, 2 order flushes). The waited records make

| grouped | groups a frame |
|---|---:|
| per flush, by the whole key (the draws made) | ~740 |
| per flush, by pass and mesh | ~685 |
| over the frame, by the whole key (no flushes) | ~650 |
| over the frame, by pass and mesh | ~600 |
| over the frame, by mesh alone | ~600 (equal: each mesh draws with one pass id) |

Derived: the flushes cost about 90 draws a frame, the key's words (the lights 19 000 records a window, the specular fade
10 300) about 50 more, the pass ids nothing. At about 0.65 us a saved draw that is at most about 0.09 ms a frame for both
together - and the order flushes cannot go (a blended record must draw after the opaque ones before it), the list ends only by
reordering across the game's lists. **The route is near its ceiling in the harbour; not worth widening.** The census's
larger counts are both eyes' draws of every kind, not the route's records. What does not wait at all: more render passes
about 115 a frame, pass not predicted about 65, skinned about 55, first of list about 30, blended about 18.
**Market District at noon** (run obng-profile-market/20261201-103314, the same build): about 92 instanced device draws a frame,
0 fallbacks; the pass lists' draws **0.42 - 0.48 ms a frame less** (2.60 - 2.89 against 3.04 - 3.35 ms, five windows; 14 %).

**The picture gate** (runs obng-profile-anvil-harbour/20261201-103626 off and -104004 on, `RECORD=3`, the last frame of each
mark's film, eight headings): mean difference 0.73 - 1.31 grey levels, pixels over 24 apart 0 - 0.12 %; the largest (heading
45) is a guard walking through the frame, the rest the film's compression noise - every still object the same. No second
run of the game as a noise reference. Strips: https://claude.ai/artifact/FBkeHqq88xHbmmRzhxzxYf. Not done: Windows.

**The key's hash (2026-12-03, build fd980ed7).** The record step hashes the key words with MurmurHash3 x86_32 a word at a
time (plugin/src/WordHash.h) instead of FNV-1a a byte at a time. Measured in Anvil's harbour sweep, two pairs of runs
(docs/decomp-audit-2026-12-03.md block 4): the record step 0.165 and 0.170 ms a frame before, 0.094 and 0.096 after;
the grouping the same within the runs' spread (2.67 - 2.68 records a group in both builds).

**The second eye through the twin (2026-12-03, build 1418fccf).** An instanced draw binds a program of OBNG's own inside
the eye's device draw and takes the leader's ModelViewProj from the device (SLS2003's derived ViewProj from c0 - c3, the one
pass's programs c0 - c3 as they are). With `[Route] StereoTwin=2` the second eye's draw keeps the first eye's registers
and adds D in its twin program (docs/subsystems/single-pass-stereo.md, stage 1), so the instanced programs, which have no
twin, add D to the four .w of their matrix themselves while the switch marks the second eye (`StereoTwinSecondEye`,
plugin/src/StereoTwin.h; `stereo_twin::AddShift`, tested against the engine's second-eye matrix to 4.8e-7). Without that
the copies lost their parallax (measured, Anvil's harbour eye dumps obng-profile-anvil-harbour-eyedump/20261203-183444
today's switch, -183841 the twin before the fix, -184243 after): the ship's ratlines, a yard and a crate differed in the
right eye, pixels more than 8 grey levels apart 0.92 / 0.94 / 0.18 % at three marks before the fix and 0.05 / 0.07 /
0.002 % after, the untouched left eye's difference between the same runs 0.08 / 0.12 / 0.002 %; the disparity per band
of rows the same as today's at every mark after the fix (73 - 74 px against 75 in two bands before it). The instancing
drew 11 000 - 30 000 groups a 5 s window in these runs.

## The direct entries: what the trees' draws share (measured 2026-12-27, Steam Deck)

`[Probe] DirectDrawCensus=1` (`plugin/src/DirectDrawCensus*`, off by default) counts, for the direct draws of an eye pass that
the culler lets through, how many share model data, vertex and pixel program and the textures of all stages, and which
constant registers differ within such a group. The woods at -27 -3 (`tools/hand-scripts/obng-deck-woods-steps.txt`), run
`wood2/20261227` tag ca-1, all on, a pass:

| shader, entry | draws | groups | groups with the alpha reference too | registers that differ within a group |
|---|---:|---:|---:|---|
| ShadowLightShader 0x00A90634, shapes | 114 | 9 | 31 | c0-3 |
| SpeedTreeBranchShader 0x00A9459C, strips | 68 | 15 | 15 | c0-3, c28-30, c31 in 79 % |
| SpeedTreeLeafShader 0x00A92844, shapes | 91 | 27 | 60 | c0-3, c13, c11 in 41 % |
| TallGrassShader 0x00A9202C | 34 | 5 | 5 | the game batches it already (c20-95) |
| DistantLODShader 0x00A946B4 | 52 | 25 | 25 | the game batches it already |
| land, 0x00A90634, strips | 198 | 198 | 198 | nothing shared |

So 273 tree draws are 106 groups when the alpha reference has to be the same (**measured**), and 167 draws at most could go.
Pixel constants never differ. **Read** (the programs' bytecode, `tools/re/sdp-shader.py`, package 013): STLEAF001.vso and
SLS2000.vso transform the position by c0-3 only; STB2005.vso also by c28-31 (the canopy shadow's projection), and the leaves
take c11 (the light in the model's space) from the tree's own turn. An instanced draw would need these three programs rebuilt.

**A program bound by someone else than the engine (2026-12-03).** The learner and the emission check decide by the code of
the vertex program the device holds (`ProgramKindOf`: size and FNV-1a). Anything that leaves another program bound where
the engine bound one of SLS2003's or the one pass's switches the instancing off without an error line: with the stereo
twin kept bound after the second eye (`[Route] StereoTwin=2`, stage 1b, commit 403f8e2) every pass was "not predicted"
(743 - 785 records a frame against 51) and no group was drawn in 20 windows of two runs (measured,
obng-profile-anvil-harbour-sweep/20261203-191744 and -192328); the engine then drew 17 - 20 % more whole draws, and the
render cost more than the twin saved (docs/decomp-audit-2026-12-03.md, block 5). The classifier now takes a twin by its
original's code (`ProgramKindMemoLogic.h`, `StereoTwinOriginalOf`); a new program-swapping route has to do the same. The
summary line's "groups of two or more drawn instanced" is the first number to look at after such a change.

## Cost of ungroupable records, 2026-12-29

**Measured.** Exclusive parallel slots, no SteamVR. All desktop
runs below reached finish with a 1280x800 back buffer. The only
harness failure was the absent headset check with Render disabled.
OBNGFrames ea3a743c68de1b75 in both arms. Full-rate checked INI
9c49edddf44c41ad, same grass distances and presentation interval
as [the animation test](cell-script-pass.md). No gameplay or
simulation rate change.

**Measured.** 4ee22ba b1e9f0df4362a550 in woods-flat,
DrawInstancing 2 / 0 / 0 / 2. Pooled whole intervals after three
seconds at forest, through finish. Enabled in 001243 and 001929,
disabled in 001458 and 001713. Each enabled run had five complete
summary periods, about 180 records per frame and zero groups of two
or more. The record step took 0.031 / 0.032 ms per frame.

| Route | Intervals | Mean ms | p95 | p99 | Worst | Above 16.67 ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 2 | 17,871 | 7.496 | 8.451 | 10.566 | 32.287 | 7 |
| 0 | 18,005 | 7.441 | 8.414 | 10.628 | 16.358 | 0 |

**Derived.** The active route did not save work in this forest.
Avoid generalizing to passes which do group objects, including
the earlier harbour results. In the 232001 battle of 2026-12-28,
two full summary windows instead averaged 1,196 records and
0.506 ms for the record step, also with no groups.

**Read.** Class A, 098b3cf, DLL af01d2454b0ed388. DrawReject
uses the existing 0x007A983B record step in DrawRenderPass
0x007A9820, inside RenderPassList 0x007AC9A0. The current program
key still comes from the live geometry, shader and pass. Only an
empty queue and a finished negative prediction (unstable or
unsupported after learning) can skip the material, alpha, depth
and device learning checks. The engine draws immediately with the
original cursor advance. Unknown, supported and pending cases
go through the full path. In mode 1 the normal path runs, including
a second lookup. Count a mismatch for a queue, a deferred draw or
a remaining device learning opportunity. No pixel test is implied.

**Measured.** 002655-slot1, obng-fifty-loop, DrawReject=1.
4,336,323 decisions checked, zero mismatches. In the four guarded
late views all 50 fought and all 50 targeted the player. 1,891
intervals in 61.815 s, mean 32.689 ms, p95 38.060, p99 40.764,
worst 45.428. All exceeded 16.67 ms. The two native forest pairs
in [the hardware profile](render-thread-hardware-profile.md) checked
2,572,012 / 1,313,877 / 2,524,094 / 1,307,781 decisions with
zero mismatches.

**Measured.** DrawReject=2 and DrawRejectAlternate=1, INI
325085636209fae9, summary every second. Reader pairs.py with
DrawReject, no other timers, --exclude-delays, three seconds
clear of each view change. Whole pairs only. Record times below
are means across all complete summaries, not paired estimates.

- 004535-slot1 woods-flat. 33 off / 32 on summaries, the record
  step 0.034 to 0.019 ms per frame, 178 of 180 records excluded
  early. In 29 pairs (one delayed pair and a trailing period
  excluded) equal-period frame means 7.5155 to 7.5571 ms, delta
  +0.0416, paired SE 0.0324. Worst intervals 14.350 and 51.729 ms.
  No frame benefit.
- 004750-slot1 obng-fifty-loop. 49–51 fighting, 47–49 targeting.
  29 off / 29 on summaries, mean records 1,091 / 1,080, the record
  step 0.514 to 0.422 ms per frame, 463 excluded early. In 27 pairs
  across the four views (four trailing periods excluded) equal-period
  means 33.5120 to 33.6596 ms, delta +0.1476, paired SE 0.2615.
  Pooled p95 39.671 to 40.173, worst 75.113 to 48.673. All
  737 / 735 intervals missed the budget.

**Derived.** The check justified a shorter decision path. Neither
alternating test established faster frames. Leave the switch off.
**Unverified.** Benefit with a different mod mix, a different
shader package or a scene with large instanced groups.
