# Grass quad voting and early leaf alpha, 2027-01-01

[Previous timing controls](viblivion-vegetation-2027-01-01.md) · [Precise alpha coverage](viblivion-coverage-2027-01-01.md) · [Raw draw comparisons](viblivion-quads-2027-01-01-replays.csv)

## What changes

**Read.** Class A candidate for the private Linux renderer. The premise
was the high rate of [precisely measured alpha rejection](viblivion-coverage-2027-01-01.md)
on the road. It is the fraction of surviving samples rejected by the
cutout test, not the fraction of entire 2×2 pixel groups that can skip
lighting. The candidate in `51f7ed7` moves the unchanged alpha calculation
and comparison immediately after the diffuse fetch in four reviewed
grass programs. A quad vote skips the remaining lighting work only if no
covered lane passes. Otherwise all four lanes reach the dependent texture
reads so their implicit derivatives are still available. Individual failed
lanes discard afterwards. A shader invocation and diffuse read are still
needed. No prepass, extra timed draw, texture, mip, density, distance,
blend or depth-state change.

**Read.** The private Vulkan path checks support for
[shader quad control](https://docs.vulkan.org/refpages/latest/refpages/source/VK_KHR_shader_quad_control.html)
and maximal reconvergence, and declares
[full quads and quad derivatives](https://docs.vulkan.org/features/latest/features/proposals/VK_KHR_shader_quad_control.html).
Unsupported paths or unrecognized source fingerprints retain the original
program. The timing report rejects a missing requested route. The
independent leaf option uses the previous exact alpha test immediately
after the diffuse texture read. No vote on leaves.

## A failed leaf trial

**Measured.** The earlier [fog mismatch](viblivion-coverage-2027-01-01.md)
was on grass. With grass on the new quad path and the fog specialization
only on leaves, `q01dp` passed. In `q01xp`, the third leaf draw differed
in two colour bytes, with zero depth difference. A second submission of
each program against restored targets matched its own output exactly.
The second candidate still differed from the reference in two bytes.
Both fog variants are restricted to diagnostics from `e70092a`. No speed
result for either is used here. The raw export from `b9cd3f1` includes
failures, zero-coverage samples and repeat checks.

**Measured.** The new build pairs grass quads with the early leaf test.
In `q02dp` all nine draw pairs matched (six visible). In `q02xp` all
six matched (five visible). Both launches included visible leaves,
blended grass and alpha-tested grass without blending. The first
visible example of each was checked twice per program. The separate
early-only `e01da` and `e01xa` replays each matched on all six visible
draws. These comparisons cover the sampled draw inputs, not every mod,
weather state or program. Zero touched bytes is never treated as proof
of a visible match. The replay compares whole colour and depth targets
after restoring both, not screenshots captured at different times.

**Measured.** Four compiled grass modules passed SPIR-V validation
against Vulkan 1.2 in both modes. Each contained one diffuse texture
instruction ahead of the vote, one vote and a final kill. The respective
counts of texture instructions following the vote were 0, 2, 2 and 4.
That is a count of static instructions, not a measured saving.

## Within-launch GPU comparison

**Read.** The worker alternates the actual fragment modules in four
consecutive presentations, ABBA then BAAB in separate launches. A is
the original shader in the same executable and B is the candidate.
The two eyes share a selection. The pass recorder checks the selected
handle at each participating draw. Each window keeps complete blocks
only. A second analysis requires the same ordered shader, draw-size
and state signature, matching element and draw counts and no logged
new pipelines, shader compiles, readbacks or ring overflows in the block.
It does not prove that vertex contents, poses, coverage, textures or
clock rates were identical. The unfiltered rows remain available.
Pass times are GPU timestamp spans summed over each presentation. These
diagnostics are separate from regular FPS measurements.

**Measured.** All road blocks below met the recorded work checks. A
minus sign means a lower GPU time for B. Values are milliseconds. Run
prefix `t` denotes ABBA, `s` BAAB. Suffix `x` denotes XR, `d` desktop.
The `q` trials use the grass vote and early leaf test. The `a` trials
use the [previous early-alpha method](viblivion-vegetation-2027-01-01.md)
for both passes. See [both windows and all block counts](viblivion-quads-2027-01-01-within.csv).

| Run | Pass | A mean / max | B mean / max | Mean Δ | Median Δ | B faster / blocks |
|---|---|---:|---:|---:|---:|---:|
| t01qx | Grass | 40.9094 / 40.9581 | 40.9248 / 40.9623 | 0.0154 | 0.0187 | 5 / 24 |
| t01qx | Leaves | 26.9216 / 27.0767 | 26.9269 / 27.1006 | 0.0053 | 0.0051 | 8 / 24 |
| t01qd | Grass | 2.3676 / 4.9152 | 2.3747 / 15.8815 | 0.0071 | -0.0030 | 208 / 354 |
| t01qd | Leaves | 1.7692 / 3.6410 | 1.7924 / 12.8908 | 0.0231 | 0.0022 | 150 / 354 |
| s01qd | Grass | 2.0729 / 2.4526 | 2.0579 / 2.4159 | -0.0149 | -0.0064 | 206 / 365 |
| s01qd | Leaves | 1.7464 / 2.0785 | 1.7448 / 2.1430 | -0.0016 | -0.0003 | 184 / 365 |
| s01qx | Grass | 37.1823 / 37.3076 | 37.2095 / 37.3438 | 0.0272 | 0.0251 | 6 / 25 |
| s01qx | Leaves | 26.7528 / 26.9518 | 26.7567 / 26.9550 | 0.0039 | 0.0032 | 12 / 25 |
| t01ax | Grass | 35.8071 / 35.8994 | 35.8166 / 35.9061 | 0.0096 | 0.0013 | 13 / 26 |
| t01ax | Leaves | 25.9810 / 26.1492 | 25.9901 / 26.1568 | 0.0092 | 0.0044 | 11 / 26 |
| t01ad | Grass | 2.3926 / 2.9328 | 2.3841 / 2.9786 | -0.0085 | -0.0032 | 253 / 356 |
| t01ad | Leaves | 1.7579 / 2.1242 | 1.7605 / 2.1208 | 0.0027 | -0.0010 | 197 / 356 |
| s01ad | Grass | 2.1986 / 6.0076 | 2.1871 / 12.5663 | -0.0115 | -0.0138 | 228 / 348 |
| s01ad | Leaves | 1.8122 / 5.5205 | 1.8229 / 12.7045 | 0.0107 | 0.0005 | 171 / 348 |
| s01ax | Grass | 41.1223 / 41.2293 | 41.1310 / 41.2388 | 0.0087 | 0.0134 | 7 / 24 |
| s01ax | Leaves | 26.3585 / 26.5626 | 26.3549 / 26.5565 | -0.0036 | -0.0041 | 15 / 24 |

**Derived.** The grass vote was faster in 11 of 49 XR road blocks.
Both orders had a positive mean and median delta. The two desktop
means changed sign. The earlier helper-lane approach saved 0.0085
and 0.0115 ms on average on desktop. It also took slightly more time
in both XR trials. The early leaf test did not reduce both XR means.
Separate runs can vary by several milliseconds even on the reference
shader. There is no evidence for enabling either combination by default.

## Direct engine comparison

**Read.** The exclusive [comparison protocol](viblivion-vegetation-2027-01-01.md#conditions)
keeps the same stock inputs, save, weather, scene commands, quality
settings, target poses, field of view, power target and time windows.
Desktop is 1280 × 800. Each simulated 90 Hz Pimax Dream Air eye is
4036 × 3376, IPD 63 mm. Viblivion uses OpenXR and the render thread.
OBNG uses OBVR's OpenVR stand-in. There is no SteamVR compositor or
physical headset. The road test measures the settled view after the
cell change. It is not a continuous traversal. Timings use desktop
game-loop intervals or completed stereo pairs.

**Measured.** The [previous binary](viblivion-vegetation-2027-01-01.md#conditions)
is the pre-counter Viblivion, SHA-256
`6734504634b48a2d0b9d98e7de2ec7edcbe2da50a73fcd3098362b3216e880f3`.
Off, grass, leaves and both use the same test binary
`6b236a4c4756eeb85c04973db7e7df0466b603236d5007ee474eba5f507f1f27`.
Only the off comparison isolates the switches in this binary.

OBNG XR `q01cx` passed. The desktop harness `q01cd` returned exit 1
with exactly its three missing headset fields while VR was disabled.
The script finished, the observer saw a 1280 × 800 back buffer and
the existing narrow desktop exception accepted it. The complete rows
include [interval percentiles](viblivion-quads-2027-01-01.csv) and
[positions, clocks, temperature and memory](viblivion-quads-2027-01-01-conditions.csv).
Both OBNG launches ran with the checked plugin set and terrain mode 2.

**Measured.** All five native runs per mode reported the same road
anchor within that mode. Native desktop was (−108139, −8618, 7110),
XR (−108136, −8619, 7110), OBNG desktop (−108139.4, −8619.0, 7109.9)
and OBNG XR (−108139, −8618, 7109.9). Requested camera coordinates
were identical. Actual camera transforms, time-dependent animation
and pixel identity across engines are unverified. Each launch ran alone
on AC with the existing 15 W target. No swap was observed in the windows.

**Measured.** Each cell is FPS · mean / worst interval in milliseconds.
The two stops were scored over the same 12-second windows.

| Run | Mode | Path | Market | Road |
|---|---|---|---:|---:|
| q01cd | Desktop | OBNG | 103.26 · 9.684 / 23.154 | 91.47 · 10.932 / 17.183 |
| q01rd | Desktop | Previous | 154.24 · 6.484 / 15.288 | 126.42 · 7.910 / 16.027 |
| q01od | Desktop | Off | 158.74 · 6.299 / 15.633 | 121.18 · 8.252 / 18.933 |
| q01gd | Desktop | Grass | 161.48 · 6.193 / 15.517 | 128.47 · 7.784 / 19.440 |
| q01ld | Desktop | Leaves | 154.69 · 6.465 / 15.140 | 129.44 · 7.725 / 18.492 |
| q01bd | Desktop | Both | 154.18 · 6.486 / 14.838 | 128.19 · 7.801 / 16.709 |
| q01cx | XR | OBNG | 28.07 · 35.627 / 46.724 | 14.64 · 68.311 / 70.818 |
| q01rx | XR | Previous | 17.59 · 56.848 / 64.681 | 9.02 · 110.869 / 111.444 |
| q01ox | XR | Off | 17.41 · 57.441 / 69.041 | 8.45 · 118.302 / 118.813 |
| q01gx | XR | Grass | 17.44 · 57.343 / 61.095 | 8.88 · 112.665 / 113.770 |
| q01lx | XR | Leaves | 17.62 · 56.750 / 66.856 | 8.36 · 119.659 / 120.392 |
| q01bx | XR | Both | 17.52 · 57.078 / 64.596 | 8.71 · 114.832 / 121.054 |

**Derived.** The combined road mean was 0.109 ms lower than previous
Viblivion on desktop, with a 0.682 ms higher worst interval. In XR it
was 3.963 ms higher, with a 9.610 ms higher worst. Comparing only the
off launch could have suggested a win on both platforms. On the road
the desktop GPU averaged 1,436.5 MHz off against 1,551.1 MHz with both
switches on. Every recorded XR road interval exceeded 11.11 ms.

## Separate timestamp runs

**Measured.** [Aggregate GPU metrics](viblivion-quads-2027-01-01-gpu.csv)
and [complete pass breakdown](viblivion-quads-2027-01-01-passes.csv).
Road GPU, scene, grass 405 and leaf 14 cells give mean / maximum
milliseconds per presentation. Draw counts cover the full presentation.
The pass intervals reconciled with each recorded scene time within the
reporter's 0.00051 ms rounding tolerance. Maxima may be on different frames.

| Run | Mode | Path | Mean MHz | GPU | Scene | Grass | Leaves | Draws |
|---|---|---|---:|---:|---:|---:|---:|---:|
| n01od | Desktop | Off | 1460.7 | 8.091 / 9.250 | 5.879 / 6.807 | 2.252 / 2.658 | 1.696 / 1.948 | 1578.1 |
| n01bd | Desktop | Both | 1419.1 | 8.047 / 9.225 | 5.883 / 6.888 | 2.373 / 2.868 | 1.624 / 1.959 | 1581.0 |
| n01ox | XR | Off | 1600.0 | 119.049 / 121.023 | 88.403 / 89.348 | 42.755 / 42.802 | 25.755 / 25.881 | 3692.8 |
| n01bx | XR | Both | 1600.0 | 112.748 / 113.497 | 82.095 / 82.601 | 35.353 / 35.425 | 25.455 / 25.698 | 3727.6 |

**Derived.** The apparent 7.402 ms grass difference between separate
XR profiles does not repeat within the same process. Even the reference
in the two XR vote diagnostics ranged from 37.182 to 40.909 ms on
different samples. Their recorded candidate grass draw counts were
221 and 218 per presentation respectively. The road scene is sensitive
to variation across launches. The repeated within-launch evidence
does not support attributing the cross-launch difference to quad voting.
Keep all switches off outside the private experiment.

## Reproduce

**Read.** Use the [prior private build inputs](viblivion-coverage-2027-01-01.md#reproduction).
Keep both installed games untouched. The failed leaf fog diagnostic
and the early-only repeats used the private overlay at `51f7ed7`. The
meaning of `quad` changed in `e70092a`, so use the named revision to
reproduce each trial. Keep separate fresh run directories. The table
uses `b9cd3f1` for the tighter repeat checks. Diagnostic timings are
excluded from the engine table.

```sh
run() { python3 -B tools/viblivion/paired_run.py --exclusive "$@"; }

# At 51f7ed7
bash tools/viblivion/bench_build_vegetation.sh --mixed-proof --repeat-proof
run q01dp:native:desktop:quad-proof q01xp:native:xr:quad-proof \
  e01da:native:desktop:early-proof e01xa:native:xr:early-proof

# At b9cd3f1
bash tools/viblivion/bench_build_vegetation.sh --mixed-proof --repeat-proof
run q02xp:native:xr:quad-proof q02dp:native:desktop:quad-proof
run --shader-pairs 1 t01qx:native:xr:quad t01qd:native:desktop:quad
run --shader-pairs 2 s01qd:native:desktop:quad s01qx:native:xr:quad
run --shader-pairs 1 t01ax:native:xr:early t01ad:native:desktop:early
run --shader-pairs 2 s01ad:native:desktop:early s01ax:native:xr:early
run q01rx:native:xr:previous q01bx:native:xr:quad q01ox:native:xr q01od:native:desktop \
  q01bd:native:desktop:quad q01rd:native:desktop:previous
run q01cd:classic:desktop q01cx:classic:xr
run q01gx:native:xr:quad-grass q01lx:native:xr:early-leaves \
  q01ld:native:desktop:early-leaves q01gd:native:desktop:quad-grass
run n01ox:native:xr:profile
run --gpu-profile n01bx:native:xr:quad n01bd:native:desktop:quad
run n01od:native:desktop:profile
python3 -B tools/viblivion/replay_report.py q01dp q01xp e01da e01xa q02dp q02xp
python3 -B tools/viblivion/shader_pair_report.py t01qx t01qd s01qd s01qx t01ax t01ad s01ad s01ax
python3 -B tools/viblivion/vegetation_report.py --quad \
  q02dp q02xp q01rx q01bx q01ox q01od q01bd q01rd q01gx q01lx q01ld q01gd q01cd q01cx
python3 -B tools/viblivion/vegetation_report.py --quad --gpu-profile n01ox n01bx n01bd n01od
python3 -B tools/viblivion/scene_report.py n01ox n01bx n01bd n01od
```

Add `--conditions` or `--details` to the regular vegetation report to
export camera and host samples or the [replay receipts](viblivion-quads-2027-01-01-proof.json).
