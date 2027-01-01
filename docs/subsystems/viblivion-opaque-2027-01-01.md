# Avoiding redundant grass blending, 2027-01-01

[Pass profile](viblivion-gpu-paired-2027-01-01.md) · [Coverage controls](viblivion-mask-2027-01-01.md)

## Reasoning and limits

**Read.** Class A, `091d61f`. GRASS2030.vso computes the near and far
fade from the four-dimensional clip-vector length. For the stock near
parameters of positive zero, a nonzero length saturates the first
factor. Well inside the start of the far fade, the second factor is
one. GRASS2004.pso multiplies the interpolated result by a binary
texture alpha comparison. The subsequent GREATER test against 10
rejects zero. The surviving near samples have source weight one and
destination weight zero under SRCALPHA / INVSRCALPHA, ADD, RGB only.
No new alpha test, no change to depth or shader arithmetic.

**Derived.** The private `--opaque` build and `bBenchOpaqueGrass=1`
select only these exact bytecodes, vertex layout, complete validated
buffers, blend state, single-sample floating-point HDR target and
scene tag. It calculates conservative group bounds for each view
using mesh extent, instance scale, wind and projection rows. A
nondegenerate Z/W pair protects the near calculation. Both possible
[c22 meanings](viblivion-grass-placement-2027-01-01.md) must pass.
If the draw may contain a partially faded visible group, retain its
original state. Only the worker changes and then restores blending.
The number of GPU draws and the order stay unchanged outside replays.
The API shadow state remains intact. No automatic opt-in for players.

## Output and timing evidence

**Measured.** The first desktop diagnostic `op1dp` exhausted all
14 samples on occluded market grass. It failed the proof check and
is excluded. The initial XR diagnostic `op1xp` had five visible
draws with both vertex-buffer sizes, no byte differences and a stable
repeat. The next build changed the diagnostic selection to sample
the road camera. Its SHA-256 was
`4431db3e47812dbcbf67dc64588772e464d6f30743edf6a52959ff5d6896df2a`.
The camera filter affects readbacks only.

**Measured.** With that build `op2dp` changed colour in six of
seven samples and `op2xp` in three of eight. Each capture included
visible draws using 6,840 and 9,120 vertices. All 15 comparisons
had zero differing colour and depth bytes. Both repeats were stable.
Worker checks confirmed the actual indexed draw and pipeline blend
selection. Zero state fallbacks. The unit tests also covered refusals,
all 14 state fields, corners of 20,000 randomized positions, package
017 program identification and modified inputs on 32/64-bit builds
and under ASan/UBSan.

**Measured.** Matched four-Present blocks on the road. Compare A/B/B/A
and B/A/A/B with the same program, render state, eligibility sequence,
draw and index counts and without compiler activity, readbacks or ring
overflow. Both paths include the CPU eligibility work here. Mean /
worst GPU ms per Present, both eyes in XR. B disables redundant blending.

| Run | Blocks | Candidate draws changed / total | Grass A | Grass B | GPU A | GPU B |
|---|---:|---:|---|---|---|---|
| op2ax XR | 25 | 2500 / 11050 | 41.417 / 46.326 | 41.372 / 43.183 | 118.800 / 129.820 | 118.654 / 122.849 |
| op2bx XR | 23 | 2162 / 10028 | 45.508 / 45.569 | 45.511 / 45.574 | 122.399 / 123.153 | 122.400 / 123.288 |
| op2ad desktop | 357 | 7140 / 68544 | 2.313 / 2.660 | 2.311 / 2.683 | 8.150 / 9.194 | 8.135 / 9.128 |
| op2bd desktop | 340 | 7480 / 63920 | 2.560 / 3.500 | 2.569 / 3.583 | 8.425 / 10.924 | 8.429 / 11.199 |

**Derived.** Grass was faster in 10/25 and 10/23 XR blocks.
Both grass medians were slightly slower and both whole-GPU and
desktop results reversed sign. The isolated first-phase maximum did
not repeat. No reproducible advantage. Keep the switch off.

## Stereo controls

**Read.** In Classic control `pc1cx`, `OBVR-test.ini` lines 14–15
selected `Stereo=dual` and `SinglePassStereo=0`. OBVR.log lines 14
and 24 confirmed the dual world path. The delivery field in
`OBVR-performance-1/frames.csv` had 1,281 `world_dual`, one live
menu and 120 unknown rows over the full capture. The pass count and
capture flags were zero there and cannot be used to count actual
draws. The [separate grass captures](viblivion-raster-2027-01-01.md)
show two distinct views. Native `src/VR/Stereo.cpp` lines 165–169 in
the pinned private tree place two eye cameras and draw the world
once for each.

**Derived.** The observed performance gap in this setup cannot be
ascribed to Classic using single-pass stereo. This comparison does
not measure how either renderer would perform with it enabled.

## Isolated at full settings

**Measured.** The [live runs](viblivion-opaque-2027-01-01.csv) reuse the
[same controls](viblivion-mask-2027-01-01.md#separate-launches),
including the three expected headset diagnostics on the Classic
desktop launcher. The same [scripted camera anchors](viblivion-opaque-2027-01-01-conditions.csv)
were checked across native arms in each mode. See also the
[within-process comparisons](viblivion-opaque-2027-01-01-within.csv).
All times are in milliseconds. One XR frame covers both eyes.

| Run | Renderer | Market FPS / mean / worst | Road FPS / mean / worst |
|---|---|---:|---:|
| pc1cx | OBNG XR | 27.556 / 36.290 / 47.396 | 14.373 / 69.574 / 74.983 |
| pc1px | Previous XR | 17.288 / 57.842 / 64.946 | 7.856 / 127.287 / 132.839 |
| op2ox | Off XR | 17.410 / 57.437 / 66.950 | 8.011 / 124.829 / 126.043 |
| op2nx | Opaque XR | 17.653 / 56.647 / 68.644 | 7.951 / 125.775 / 127.184 |
| pc1cd | OBNG desktop | 103.999 / 9.616 / 13.769 | 92.249 / 10.840 / 23.248 |
| pc1pd | Previous desktop | 156.857 / 6.375 / 14.923 | 122.427 / 8.168 / 16.258 |
| op3od | Off desktop | 155.095 / 6.448 / 15.536 | 123.501 / 8.097 / 16.623 |
| op2nd | Opaque desktop | 154.281 / 6.482 / 14.902 | 121.728 / 8.215 / 17.764 |

**Measured.** The original control `op2od` reached the scripted quit.
The host sampler then raised `KeyError: VmRSS` and wrote no final
receipt. Exclude that launch. The replacement control `op3od` and
the switched run used `17e30d6` in the observer. The binary stayed
unchanged. The host now omits a teardown row when no requested memory
fields are present and both vsize and rss are zero in
[proc_pid_stat(5)](https://man7.org/linux/man-pages/man5/proc_pid_stat.5.html).
A missing metric in a live address space still fails the test.
Eleven observer tests passed.

**Unverified.** The exact kernel state in the failed poll was not
saved. No general equivalence claim for modded shaders, other GPUs,
non-finite framebuffer inputs, SteamVR or physical headset pacing.
No production deployment. Layer validation was not run on this switch.

## Reproduction

**Read.** Use the [private placement setup](viblivion-grass-placement-2027-01-01.md#reproduction).
Fresh names required. Reuse the four unprofiled OBNG and previous
controls only if their plans, assets and environment still match.

```sh
bash tools/viblivion/bench_build_placement.sh --opaque --no-observer
python3 -B tools/viblivion/paired_run.py --exclusive op2dp:native:desktop:opaque-proof op2xp:native:xr:opaque-proof
python3 -B tools/viblivion/opaque_report.py op2dp op2xp
python3 -B tools/viblivion/paired_run.py --exclusive --shader-pairs 1 op2ax:native:xr:opaque
python3 -B tools/viblivion/paired_run.py --exclusive --shader-pairs 1 op2ad:native:desktop:opaque
python3 -B tools/viblivion/paired_run.py --exclusive --shader-pairs 2 op2bd:native:desktop:opaque op2bx:native:xr:opaque
python3 -B tools/viblivion/opaque_report.py --pairs op2ax op2ad op2bd op2bx
python3 -B tools/viblivion/paired_run.py --exclusive op2nx:native:xr:opaque op2ox:native:xr op3od:native:desktop op2nd:native:desktop:opaque
python3 -B tools/viblivion/trial_matrix.py opaque pc1cd pc1pd op3od op2nd pc1cx pc1px op2ox op2nx
```
