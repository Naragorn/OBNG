# Depth-separated grass groups in Viblivion, 2027-01-01

[Pass profile](viblivion-gpu-paired-2027-01-01.md) · [Alpha bounds and control](viblivion-opaque-2027-01-01.md)

**Read.** Class B, independent switch `[Display] bBenchOrderGrass`
in the private `--opaque` build. The blend-suppression trial is off.
The loader requires byte-identical attributes except the selector,
the exact selector sequence, repeated relative index sequences and
complete buffer uploads. It computes the maximum horizontal radius
and absolute height once per upload. The draw must first pass all the
opacity gates and require standard depth range, LESSEQUAL and zero
bias. A worker with an active game query keeps the original draw.

**Derived.** The stock vertex shader selects a placement through
the integer at offset 48. The slot determines no other shader input.
Leave the first three slots untouched, including the c22 collision.
For the remaining slots, infer a conservative interval of clip W from
the up vector encoded by the fractional position, the orthogonal
horizontal basis and its scale, mesh radius, height, wind and rounding
allowance. Check each eye separately. Model clip Z as `a W - b + e`
from rows 11 and 12. Require positive b between 8 and 12. Bound
the residual by B from coefficient differences over the world box
and one additional unit for both float dots. Reject B above 1.5.

A group can move ahead of its predecessor only if its upper W bound
is positive and below both 2,400 and
`0.98 (b - B) / (b + B)` times the predecessor's lower bound.
This leaves a gap after dividing Z by positive W. At most sixteen
predecessors are crossed in one insertion. Any intervening overlap
blocks the move. An ordering comparator based on pairwise disjointness
alone would not be a strict weak ordering. No new GPU draw or mesh data.

**Read.** The queue copies the changed subrange of indices. The worker
temporarily permutes those constants, draws once and restores them
before the next command. Diagnostics compare both sets of worker bytes,
check the selected pipeline and hash the ordered permutation into the
matched trace. Stock geometry, materials, alpha, blending, animation,
eye projection and view distance are unchanged. The switch is off by
default. No output byte tolerance on the tested device.

## Results

**Measured.** Revision `f11370b`, private x64 executable
`6f7d62969b654518d53e0283420579a627c4f581b13a940f9cbd4abfa7b74373`.
The private build used the pinned renderer thread merge from the
[placement experiment](viblivion-grass-placement-2027-01-01.md).
The randomized unit test compared bytes with the original order in
32-bit and 64-bit builds, also under ASan and UBSan on the 64-bit host.
277 suite tests passed. Seven desktop and eight XR replays
(`or1dp`, `or1xp`) included six and five with visible writes respectively.
All 15 matched colour and depth exactly. Each mode also repeated
one visible reference and one reordered draw, both stable.

**Measured.** [Pixel shader counters](viblivion-order-2027-01-01-counts.csv),
separate from timestamps. In 24 matched four-frame groups on the XR
road the mean went from 238,944,994 invocations per frame to 238,997,241,
up 0.022%. Five groups improved. Desktop went from 12,463,327 to
12,457,255 in 341 groups, down 0.049%. 316 groups improved.
Groups match the logged draw signatures and proposed permutations.
The signature is not a hash of the full scene. Wind and GPU load can
still vary over time.

**Measured.** [GPU timestamps](viblivion-order-2027-01-01-within.csv),
A original, B ordered. Road, matched grass draw signatures only.
The extremes are individual frames in these matched groups. Milliseconds.

| Run | Order | Blocks | A grass mean / max | B grass mean / max | A GPU mean / max | B GPU mean / max | Faster B, grass / GPU |
|---|---|---:|---:|---:|---:|---:|---:|
| or1ax XR | ABBA | 25 | 38.824 / 44.218 | 38.669 / 38.862 | 117.482 / 127.895 | 117.271 / 119.862 | 22 / 13 |
| or1bx XR | BAAB | 24 | 41.383 / 41.427 | 41.424 / 43.296 | 119.146 / 120.492 | 119.233 / 124.584 | 14 / 10 |
| or1ad Desktop | ABBA | 345 | 2.400 / 3.510 | 2.400 / 3.194 | 8.375 / 11.962 | 8.383 / 10.950 | 169 / 162 |
| or1bd Desktop | BAAB | 357 | 2.238 / 2.632 | 2.240 / 2.642 | 7.993 / 9.105 | 8.007 / 9.067 | 170 / 164 |

**Derived.** The first XR launch has a long reference frame. Its
median grass change was only −0.023 ms, followed by −0.005 ms.
The median GPU change switched from −0.015 to +0.051 ms.
Both desktop median GPU changes were positive. This conservative
reordering does not establish a frame-time benefit. Keep off.

## Cross-engine check

**Measured.** [Frame windows](viblivion-order-2027-01-01.csv) and
[conditions](viblivion-order-2027-01-01-conditions.csv). Same installed
input snapshot, settings, route and player anchors as the four controls
in the [placement runs](viblivion-grass-placement-2027-01-01.md).
Fresh isolated launches of this build with the switch off and on.
No GPU profiling or readback. Desktop 1280×800. Simulated XR
4036×3376 per eye, 90 Hz, 63 mm. No SteamVR.
OBNG used dual stereo, Viblivion drew both eyes separately.
Intervals in ms.

| Run | Renderer | Market FPS / mean / worst | Road FPS / mean / worst |
|---|---|---:|---:|
| pc1cd | OBNG desktop | 103.999 / 9.616 / 13.769 | 92.249 / 10.840 / 23.248 |
| pc1pd | Previous desktop | 156.857 / 6.375 / 14.923 | 122.427 / 8.168 / 16.258 |
| or1od | Off desktop | 152.666 / 6.550 / 17.073 | 125.485 / 7.969 / 19.291 |
| or1nd | Order desktop | 152.524 / 6.556 / 15.461 | 121.510 / 8.230 / 18.540 |
| pc1cx | OBNG XR | 27.556 / 36.290 / 47.396 | 14.373 / 69.574 / 74.983 |
| pc1px | Previous XR | 17.288 / 57.842 / 64.946 | 7.856 / 127.287 / 132.839 |
| or1ox | Off XR | 17.602 / 56.811 / 64.935 | 8.737 / 114.454 / 115.196 |
| or1nx | Order XR | 17.446 / 57.319 / 63.761 | 8.445 / 118.416 / 120.593 |

**Measured.** The XR candidate emitted 11,675 worker draws with
849,874 moved placements over the launch. All eligible draws were
submitted without fallback. Desktop OBNG used the previously documented
runner exception for the three headset-only fields with VR disabled.
All other schedule and device checks passed.

**Derived.** Native grass layouts can vary between launches. The
absolute difference from the previous renderer cannot be credited
to the switch. No improvement is established by the cross-process data
or the matched GPU frames.

**Measured.** The desktop core validation run `or1vd` recorded 8,898
ordered commands and reported zero errors and ten
`WARNING-Shader-OutputNotConsumed` warnings. The printed examples
are unused vertex inputs at locations 3 and 7. The XR synchronization
run `or1vx` recorded 4,621 ordered commands, zero errors and zero
warnings. These are separate diagnostic launches.

**Unverified.** Full-image equivalence outside the sampled contexts,
other hardware and modified grass are untested. No deployment.

## Reproduction

**Read.** Start with the [placement setup](viblivion-grass-placement-2027-01-01.md#reproduction).
Reserve new run names, and use matching unprofiled OBNG and previous
controls from that setup.

```sh
bash tools/viblivion/bench_build_placement.sh --opaque --no-observer
python3 -B tools/viblivion/paired_run.py --exclusive or1dp:native:desktop:order-proof or1xp:native:xr:order-proof
python3 -B tools/viblivion/opaque_report.py or1dp or1xp
python3 -B tools/viblivion/paired_run.py --exclusive --shader-pairs 1 or1cx:native:xr:order-count or1cd:native:desktop:order-count
python3 -B tools/viblivion/order_counts.py or1cx or1cd
python3 -B tools/viblivion/paired_run.py --exclusive --shader-pairs 1 or1ax:native:xr:order
python3 -B tools/viblivion/paired_run.py --exclusive --shader-pairs 1 or1ad:native:desktop:order
python3 -B tools/viblivion/paired_run.py --exclusive --shader-pairs 2 or1bd:native:desktop:order or1bx:native:xr:order
python3 -B tools/viblivion/opaque_report.py --pairs or1ax or1ad or1bd or1bx
python3 -B tools/viblivion/paired_run.py --exclusive or1nx:native:xr:order or1ox:native:xr or1od:native:desktop or1nd:native:desktop:order
python3 -B tools/viblivion/trial_matrix.py order pc1cd pc1pd or1od or1nd pc1cx pc1px or1ox or1nx
python3 -B tools/viblivion/paired_run.py --exclusive --shader-validation core or1vd:native:desktop:order
python3 -B tools/viblivion/paired_run.py --exclusive --shader-validation sync or1vx:native:xr:order
```
