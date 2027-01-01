# Is stereo mode responsible for the road gap? 2027-01-01

[Roadmap](engine-presentation.md) · [Paired harness](viblivion-paired-2026-12-30.md) · [Earlier eye costs](viblivion-wave-2027-01-01.md)

## Two world views on both sides

**Measured.** The OBNG run `xr3cx` used OBVR with `Stereo=dual`,
`SinglePassStereo=0`. The headset log and delivered `world_dual`
records agree. The harness requires two world passes per stereo interval.
The observed grass commands in the new `sg3cx` and `sg3nx` runs form two
separate views per frame on both engines. **Read.** The x64 renderer's
`VR/Stereo.cpp` calls `DrawWorld` for left and right in sequence.

**Derived.** Single-pass stereo cannot explain the earlier timing gap.
Two passes do not imply identical projection or identical draw inputs.
The stand-ins supply the same headset parameters. They do not measure
the SteamVR compositor, tracking, reprojection or headset latency.

## Which grass reaches the rasterizer?

**Read.** Observer `2f2be5e` and its material-aware successor use private
builds only. The D3D9 observer extends the isolated frame DLL. It reads
the renderer device through the same address and offset as OBNG's GPU
timer (see [renderer evidence](../../re/functions/0x007C78D0.md) and
[device access](../../re/functions/0x00762640.md)). The Vulkan adapter
runs at indexed submission. Both match the two reviewed full-size
GRASS2030 / GRASS2004 layouts, including trimmed groups, and retain the
original draws. This is the blended grass path, not all of pass 405.

**Read.** Roughly every two seconds, precise occlusion queries count
samples for the same draw with colour and depth writes disabled, first
without tests, then alpha only, then depth only, then both. A fifth
query wraps the actual draw with writes restored. The live count may
include occlusion inside the draw. All counts include overdraw. None
measure unique pixels, shader invocations, Early-Z rate or time.

**Measured.** The fixed save, scripted noon, weather, camera commands,
asset manifest, quality settings and `--exclusive` isolation are the
[paired controls](viblivion-paired-2026-12-30.md#controls-and-exclusions).
Desktop is 1280 × 800. The Dream Air stand-ins request 4036 × 3376
per eye, 90 Hz, 63 mm. No SteamVR, resolution scaling or deployment.
The Classic desktop runner reports the three expected missing headset
fields with VR off. Its scenario and frame checks passed. The x64
build uses the render thread and no optional geometry or shader trial.
All survey and replay runs are excluded from FPS comparisons.

**Measured.** First settled road frame counts and mean samples in
millions across six observations per view in the 12-second window.

| Run | View | Draws | Triangles | Groups | Raw | Alpha only | Live |
|---|---|---:|---:|---:|---:|---:|---:|
| sg3cd OBNG | Desktop | 32 | 66,360 | 4,212 | 23.959 | 6.755 | 0.821 |
| sg3nd Viblivion | Desktop | 34 | 84,090 | 5,362 | 24.398 | 6.977 | 0.886 |
| sg3cx OBNG | Left | 43 | 107,620 | 6,848 | 243.846 | 63.692 | 10.092 |
| sg3cx OBNG | Right | 43 | 107,620 | 6,848 | 244.923 | 63.898 | 10.105 |
| sg3nx Viblivion | Left | 46 | 149,620 | 9,324 | 238.912 | 60.392 | 11.968 |
| sg3nx Viblivion | Right | 46 | 151,900 | 9,324 | 255.460 | 66.023 | 12.470 |

**Derived.** Multiset intersection of the submitted 16-byte placement
records keyed by vertex buffer fingerprint gives 6,848 shared groups on
Classic and 9,096 on native. These are submitted slots, including
possible inactive records. They are not a count of distinct plants.
OBNG uses its existing range trim. In the first survey pair `sg1cx`
and `sg1nx` the summed raw means were 531.817 M and 460.333 M. In
the repeat above they were 488.769 M and 494.372 M. The order flipped.
Counting submitted triangles alone cannot establish extra pixel cost.

**Derived.** Solving the eye origin from VS rows 9, 10 and 12 and the
near plane from row 11 yields horizontal tangents ±1.4019, near 4
for both Classic eyes. Native uses −1.4019 to +1.2131 on the left,
−1.2131 to +1.4019 on the right, near 10. Both have vertical tangents
±1.0913. Eye separation is about 4.40 world units on each path.
The left eyes were (−108141.20, −8828.00, 7241.45) and
(−108138.54, −8829.35, 7241.90). Both desktop projections give
horizontal tangents ±0.9208, near 10. A common scripted player
position does not fix the exact view matrix.

## Replaying both layouts with both views

**Read.** Replay `95b9d45` freezes the first complete source frame in
each road window. It copies register bytes (VS c0–247, PS c0–13),
the indexed range, and state. Only VS c9–12 come from the selected
view within each eye. Layout and view can thus vary independently.
It binds the matching live resources by full vertex and index buffer
fingerprints, declaration shape, diffuse top-level content and sampler
settings. It restores and checks the state and constants. It never writes
to the scene in the extra draws. With depth ALWAYS it counts raw and
alpha-only samples, verifies two zero NEVER controls, then repeats
alpha-only. The report rejects incomplete sets, unstable repeats, changed
packets and failure to reproduce the original source counts.

**Measured.** The first replay attempt `sg2cx` / `sg2nx` reproduced raw
counts but missed the original alpha counts on 76/82 Classic and 19/92
native draws. One vertex buffer served three different diffuse textures.
The earlier alpha comparison is invalid. The second version also checks
the texture content. Each command ran three times per backend. The two
own-view, own-distribution controls reproduced every original raw and
alpha-only count on 86 and 92 XR draws, 32 and 34 desktop draws.

**Measured.** Raw counts in samples, summed over the stereo pair in XR.
C denotes Classic with OBNG and N denotes native Viblivion. Layout
includes placement, wind, material, constants outside c9–12 and range.

| Replay | Layout | View | OBNG raw | Viblivion raw | N − C |
|---|---|---|---:|---:|---:|
| sg4cx / sg4nx | C | C | 488,768,609 | 481,520,613 | −7,247,996 |
| XR | C | N | 479,534,610 | 472,560,446 | −6,974,164 |
| XR | N | C | 504,430,788 | 501,530,421 | −2,900,367 |
| XR | N | N | 497,408,550 | 494,372,033 | −3,036,517 |
| sg4cd / sg4nd | C | C | 23,959,170 | 23,468,762 | −490,408 |
| Desktop | C | N | 23,949,769 | 23,462,699 | −487,070 |
| Desktop | N | C | 24,641,019 | 24,391,596 | −249,423 |
| Desktop | N | N | 24,645,791 | 24,397,662 | −248,129 |

**Derived.** On these XR inputs the native view changed raw coverage
by −1.4% to −1.9% within a backend. Holding layout and view fixed, native
rasterized 0.57–1.48% fewer raw samples. Neither magnitude establishes
a timing effect. The controls measure these grass commands only, without
scene occlusion. No FOV change, near-plane shift or grass reduction is
proposed.

## Texture controls

**Measured.** The four 512 × 256 BC2 textures have nine levels in
the staged archive. They are wwsagegrass01, wwsagegrassred01,
wwsagegrasspurple01 and groundcoverlonggrass01su. Version two reads
the bound levels with read-only locks, ignoring row padding. Fingerprints
of level 0, levels 1–7 together, level 8 and the optional level 9 agree
with the archive on native in both modes. Classic returned ten levels.
All four base levels matched. Both groups of lower levels differed.
**Unverified.** This does not identify which step produced the Classic
mips. Cross-engine alpha-only differences cannot be attributed solely to
the rasterizer or shader. The raw controls have alpha testing disabled.

**Read.** SHA-256 prefixes of the observation DLL, replay DLL and common
native observer are `82cee2022b026378`, `cbf60725d8b49c8f` and
`154349e842aade94`. Only the isolated run folders hold request packets,
resource tags and private binaries. Reproduce in a staged paired tree
using unused output names.

```sh
bash tools/viblivion/bench_build_survey.sh
bash tools/viblivion/bench_build_survey.sh --fixed
cd tools/viblivion
python3 -B paired_run.py --exclusive sg3nx:native:xr:grass-survey sg3cx:classic:xr:grass-survey
python3 -B paired_run.py --exclusive sg3cd:classic:desktop:grass-survey sg3nd:native:desktop:grass-survey
python3 -B survey_report.py sg3cx sg3nx sg3cd sg3nd
python3 -B survey_materials.py sg3cx sg3nx sg3cd sg3nd
python3 -B fixed_run.py --exclusive sg3cx sg3nx sg4cx:classic sg4nx:native
python3 -B fixed_run.py --exclusive sg3cd sg3nd sg4nd:native sg4cd:classic
python3 -B fixed_report.py sg3cx,sg3nx,sg4cx,sg4nx sg3cd,sg3nd,sg4cd,sg4nd
```
