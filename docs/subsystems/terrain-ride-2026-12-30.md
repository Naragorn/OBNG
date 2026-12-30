# Terrain layers and exterior cell changes on Deck

## Route and controls

**Measured.** 20261230-HHMMSS-slot1 throughout. The isolated OBVR
Deck runner, --parallel --exclusive --headless --no-steamvr, save
OBVRHarness, 15 W on AC. No --light because this measures rendering
at full settings. No deployment. Use the same [display and LOD settings
as the forest](gpu-passes-2026-12-29.md#question-and-controls), stock
19-program-package inventory in a private folder, clear noon, HDR,
no MSAA, grass shadows, full mip levels and grass 7000–8000. Desktop
1280×800 with VSync off. Stand-in Dream Air 4036×3376 **per eye**,
90 Hz, dual passes and 63 mm IPD. No real headset, SteamVR
composition, dropped frames or reprojection measured.

**Read.** The [desktop](../../tools/hand-scripts/obng-terrain-flat.txt)
and [dual](../../tools/hand-scripts/obng-terrain-vr.txt) trips use
the Kvatch to Anvil flight's forward input at speed 200 for 60 s,
without collision to avoid blockage and route divergence. Start at
(−135042, −12592, 11114), heading 258, pitch 0. Go west and slightly
south from the hilltop above the coast. The same game movement
and streaming code advances the player. This is a level flight.
It does not test a horse, a road path or terrain collision.

## CPU and GPU diagnosis

**Measured.** Previous OBNG fcfdbc0, DLL 5c8c1f6619c15be1. Probe
INI 1428a5cd2e4f0717 adds the 22 functions in the existing
[ride timers](../../tools/hand-scripts/obng-priory-gallop-timed.ini)
with an 11 ms UpdateStep spike threshold, GpuPasses=1, stride 5,
four-second summaries. Stereo profiler GPU timing disabled while
the pass timers run. Initial probes also marked every six seconds,
including the harness screenshot overhead. Desktop 102636 and VR
102858 covered 14 complete summary windows each inside ride to finish.
The desktop main-loop observer refused to load with the entry timer
on RenderFrame 0x0040D4D0, which it verifies before loading.
Only plugin function and pass timers are used in these profiles.
Separate frame runs omit entry probes and intermediate marks.

**Measured.** Elapsed inclusive wall time on the main thread.
RenderFrame includes possible GPU or driver waits. The functions
overlap and their totals must not be added. Times are milliseconds.

| Function | Desktop calls / total | VR calls / total |
|---|---:|---:|
| UpdateStep 0x0040D800 | 11,402 / 55,614.16 | 1,998 / 55,778.13 |
| RenderFrame 0x0040D4D0 | 11,402 / 32,032.04 | 1,998 / 48,814.41 |
| GrassForCell 0x004EB3F0 | 4,149 / 344.12 | 3,771 / 553.44 |
| IO pump 0x00433590 | 11,401 / 190.79 | 1,998 / 209.04 |
| Exterior buffer 0x0043FED0 | 390 / 59.41 | 390 / 84.70 |
| GridArrayLoad 0x00444340 | 7 / 29.04 | 7 / 43.76 |
| LoadGridCell 0x004441A0 | 175 / 7.92 | 175 / 12.42 |
| AttachModels 0x004D5BD0 | 39 / 8.73 | 39 / 12.78 |
| DistantUpdate 0x00483D60 | 7 / 8.84 | 7 / 13.17 |

**Measured.** At 35.3 s the grid load took 8.117 ms in a 25.951 ms
desktop update and 11.850 ms in a 49.434 ms VR update at 35.4 s.
A separate 85.727 ms desktop render at 34.21 s did not recur in
the second desktop probe 103329 (private bc259608388cb8a4,
12 ms spike threshold). There the grid load at 35.30 s took
7.730 ms in 21.073 ms. Its task-end probe counted 40 completed
exterior cell tasks (vtable 0x00A45BE8) taking 78.95 ms in all,
135 distant LOD completions taking 35.05 ms, in 14 full windows.
It also inspected the active draw states. The first attempt at
program fingerprints used the output buffer capacity and gave
inconsistent hashes. Those fingerprints were discarded.

**Read.** The [pass name table](../../tools/re/pass-names.py)
at 0x007B69D8 identifies the land lists in the slot's Steam
1.2.0416 EXE (MD5 cdd2f0c5eff198d4f26b7b5b54ce4930).

**Measured.** D3D9 timestamp time in ms per ready scene sample,
including possible idle time. GPU summary windows above, 2,280
desktop and 799 stereo samples, zero lost, disjoint or omitted spans.
A stereo sample is one scene pass. The three land lists were
reported in all windows. Other listed costs are context.

| GPU pass | Desktop | VR |
|---|---:|---:|
| 367 BSSM_LANDAD_AShp | 0.063 | 0.662 |
| 73 BSSM_LANDAD_Shp | 0.042 | 0.463 |
| 374 BSSM_LANDLO_A | 0.018 | 0.205 |
| 381 sky | 0.205 | 1.753 |
| Image space | 0.530 | 2.645 |
| Whole measured span | 2.059 | 11.095 |

**Derived.** Pass 367 was the costliest terrain list in both
modes. At a fixed mean its entire removal would cover about
3% of the desktop and 6% of the VR GPU span. That is a scale
estimate, not an achievable saving. Image processing and sky
cost more in VR. Separate the layer experiment from cell
scheduling so delays to world updates cannot count as a win.

## Why a triangle can be absent

**Measured.** The draw probe 103329 sampled 6,287 indexed draws
in 367. All used 1,019 strip primitives on 289 vertices with
zero base, minimum and start, depth writes off, source alpha
and inverse source alpha blending, RGB writes only. A second
private desktop probe 104759 (DLL 380b403ab1a75432) at the direct
record port of 0x00769700 queried the actual program length
before reading its bytes. All 1,793 samples in 367 matched
SLS2043.vso (828 bytes, FNV-1a BA551322) and SLS2049.pso
(844 bytes, 8E8634E2) in stock package 017. All eight one-hot
selectors occurred. The first five draws had a managed, write-only
30,056 byte vertex buffer with a 104 byte stride, two float4
attributes at 72 and 88 and a readable 2,042 byte managed
index buffer. Each strip had 512 faces with distinct indices.

**Read.** The EXE allocates 0x2420 bytes at 0x004C274F–0x004C275C.
0x007D7FF3–0x007D80D9 consumes the parent extra data, and
0x007D80E9–0x007D8126 uses 0x007260B0 and 0x007262A0 to attach
the two streams with stride 32 and offsets 0 and 16. The parent
entry is cleared at 0x007D8131. In 104759 the live NiGeometryData
at geometry +0xB4 had an extra stream table at +0x34 with these
attributes in entries 2 and 3, pointing at block 3. The vertex
program (words 106, 109, 200, 203) forwards those two texture
coordinates to colors. The pixel program takes their dot products
with c3 and c4, adds them and outputs the result as alpha
(words 191, 195, 203 and 207, zero-based DWORD indices).

**Derived.** Class A. For one-hot c3/c4 and a finite weight
in [0,1] at each vertex, three exact zeroes imply zero alpha
throughout the triangle. With source-alpha blending and no depth
or stencil writes the layer has no intended effect on those pixels.
The route keeps the base, the distant pass and every triangle with
even one nonzero corner. Convert the original strip, including
parity through degenerates, once per eligible managed buffer.
Preserve the order of the remaining faces. One packed index buffer
holds up to eight ranges. The live path uses zero or one draw per
input draw. No texture changes or shader substitutions.

**Unverified.** Mods rewriting static vertex or index contents in
place without changing their identities, wrapper shaders that
present the original bytecode, third-party visibility queries and
other driver implementations are outside the evidence. The
route assumes the managed block is immutable while bound to
that geometry and those streams. A changed binding, declaration,
program, stream layout or unsupported state uses the original
draw. Keep the route opt-in.

**Measured.** The first replay prototype (79201fe120827540,
105234 desktop and 105633 VR) prepared only 36 of 177 and 39
of 218 blocks. Its 77 and 48 HDR pairs had no differing pixels.
Discarded as a performance candidate. The VR replay ended 191
units short in x. GPU readbacks make this an unsuitable time trial.

**Read.** The array allocation at 0x00726BDA passes 0x0053D910
as the constructor for 28 byte records. Instruction 0x0053D926
stores 2 in a **byte** at offset 0. The next store location
in the record is +4. The getter at 0x00726320 uses +4 through
+24. In 104759 the upper bytes varied even for stock geometry.

**Derived.** The initial four-byte comparison rejected valid land
streams on the basis of padding. Check just the byte and six words.
Regression test with nonzero padding. GrassTrim has a similar
four-byte comparison. Changing it would confound this experiment
and needs its own evidence on grass.
