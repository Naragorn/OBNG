# Vegetation depth tests on the Deck, 2027-01-01

[Grass quad comparison](viblivion-quads-2027-01-01.md) · [All replay results](viblivion-depth-2027-01-01-replays.csv)

## Why the first version failed

**Read.** Class A experiment, private Linux renderer. The device advertises
[VK_AMD_shader_early_and_late_fragment_tests](https://docs.vulkan.org/refpages/latest/refpages/source/VK_AMD_shader_early_and_late_fragment_tests.html).
Both the extension and the device feature must be available. The switch
is off by default. Only the same six reviewed source programs can change.
The goal was to reject occluded fragments before the diffuse read while
keeping the original alpha test and all surviving samples.

**Measured.** The first overlay (`5f4c121`, `d01dp` and `d01xp`) added
the AMD mode to the original shader without a depth output. The first
desktop leaf draw changed 1,040 colour bytes and 2,457 depth bytes.
One XR grass draw matched in colour and differed in 58,936 depth bytes.
Another XR grass draw had zero original colour contribution but 564
different depth bytes. Repeating the same module against restored
attachments was stable. Both trials failed. The timing gate refused
them. The raw CSV retains all their samples.

**Derived.** The [Vulkan fragment operation order](https://docs.vulkan.org/spec/latest/chapters/fragops.html)
explains the failure. With the AMD mode and neither depth nor stencil
replacement, shading moves after sample counting. An alpha discard
in that shader can occur too late to prevent the depth update.
A colour-only check would have missed some incorrect draws.

## Preserve depth on surviving samples

**Read.** The replacement in `833edca` declares unchanged depth and
writes the interpolated depth after the original alpha test. With
`DepthReplacing` and `DepthUnchanged`, an additional early test is
permitted. Whether the driver uses it is implementation-dependent.
Multisampled pipelines retain the reference module. The replay and
phase diagnostics refuse to count such a fallback as proof. The
translation test removes the declared changes and requires the complete
remaining source to match. The cache audit checks the compiled modes
and a single depth output store following the alpha kill in the module.
The original material parameters, filtering, geometry and submission
order are unchanged. No draw is added to a normal frame.

**Measured.** Both modes passed the [mixed replay check](viblivion-depth-2027-01-01-proof.json).
`d02dp` produced seven comparisons, six with visible reference colour.
`d02xp` produced six, all visible. The thirteen colour and depth
comparisons were clean, including the independent repeats on the first
visible leaves, blended grass and alpha-tested grass without blending.
All six candidate modules per mode passed SPIR-V validation and the
depth-output audit. A clean sample does not establish equivalence for
other inputs or every recognized program.

## Comparison

**Read.** Use the [same two stops and scoring protocol](viblivion-quads-2027-01-01.md#direct-engine-comparison).
The checks compare the recorded asset inventory, quality preset, script,
runner, headset, runtime, render-thread option, overlap and host limits.
All four controls `q01cd`, `q01rd`, `q01cx`, `q01rx` are the same
measurements reported there. OBNG desktop carries the documented
missing-headset exception. OBNG XR passed. The added off and dual
launches use the same new executable with SHA-256
`536930b05e3d3227add4b81dacf6dcef8f243b4bc413607b2a4d657e767315be`.
A switch-off comparison isolates the shader experiment better than
comparing executable revisions. Both VR systems are stand-ins without
SteamVR. A hardware headset and compositor were not tested.

**Measured.** FPS · mean / worst interval in milliseconds. See
[all window metrics](viblivion-depth-2027-01-01.csv) and
[coordinates and clock readings](viblivion-depth-2027-01-01-conditions.csv).

| Run | Mode | Path | Market | Road |
|---|---|---|---:|---:|
| q01cd | Desktop | OBNG | 103.26 · 9.684 / 23.154 | 91.47 · 10.932 / 17.183 |
| q01rd | Desktop | Previous | 154.24 · 6.484 / 15.288 | 126.42 · 7.910 / 16.027 |
| d01od | Desktop | Off | 160.22 · 6.241 / 14.951 | 128.81 · 7.764 / 15.643 |
| d01bd | Desktop | Dual | 158.30 · 6.317 / 15.424 | 95.56 · 10.465 / 18.897 |
| q01cx | XR | OBNG | 28.07 · 35.627 / 46.724 | 14.64 · 68.311 / 70.818 |
| q01rx | XR | Previous | 17.59 · 56.848 / 64.681 | 9.02 · 110.869 / 111.444 |
| d01ox | XR | Off | 17.70 · 56.495 / 63.676 | 8.90 · 112.382 / 114.340 |
| d01bx | XR | Dual | 17.24 · 58.019 / 64.735 | 5.75 · 173.912 / 174.376 |

**Measured.** The Viblivion road camera marks agreed within each mode.
Desktop reported (−108139, −8618, 7110), XR (−108136, −8619, 7110).
The OBNG anchors differ slightly as detailed in the previous report.
The XR switch-off and dual timing windows both averaged 1,600 MHz.
Desktop averaged 1,430.3 MHz off and 1,539.7 MHz on.

**Derived.** Compared with the same executable off, the candidate added
2.701 ms to the mean and 3.254 ms to the worst desktop road interval.
In XR it added 61.530 ms to the mean and 60.036 ms to the worst.

## Alternate the two shaders on the same road

**Measured.** [Four-presentation blocks](viblivion-depth-2027-01-01-within.csv),
using the [same A/B procedure](viblivion-quads-2027-01-01.md#within-launch-gpu-comparison).
A is original, B is dual. Prefix `t` denotes ABBA, `s` BAAB. Suffix
`x` indicates XR, `d` desktop. Every complete road block passed the
ordered draw and state checks. GPU times are milliseconds per presentation.

| Run | Pass | A mean / max | B mean / max | Mean Δ | Median Δ | B faster / blocks |
|---|---|---:|---:|---:|---:|---:|
| t01ux | Grass | 39.8741 / 39.9157 | 89.8675 / 89.9405 | 49.9934 | 50.0193 | 0 / 20 |
| t01ux | Leaves | 26.3030 / 26.4304 | 28.8098 / 28.9652 | 2.5067 | 2.5053 | 0 / 20 |
| t01ud | Grass | 2.4271 / 2.7102 | 4.9425 / 5.4488 | 2.5154 | 2.5048 | 0 / 310 |
| t01ud | Leaves | 1.7158 / 1.9076 | 1.8699 / 2.0821 | 0.1540 | 0.1528 | 0 / 310 |
| s01ud | Grass | 2.2649 / 2.7018 | 4.9768 / 5.6161 | 2.7119 | 2.6991 | 0 / 310 |
| s01ud | Leaves | 1.7659 / 2.0546 | 1.8728 / 2.1186 | 0.1069 | 0.1109 | 0 / 310 |
| s01ux | Grass | 37.4744 / 37.5522 | 83.8402 / 84.3246 | 46.3658 | 46.3745 | 0 / 20 |
| s01ux | Leaves | 26.1400 / 26.3498 | 28.8066 / 29.0128 | 2.6666 | 2.6647 | 0 / 20 |

**Derived.** The new shader was slower on both passes in every road
block, 620 on desktop and 40 in XR. The repeated time penalty
rules out enabling this path even on the sampled image-clean draws.

## Fragment invocations and the depth control

**Read.** The [invocation probes](viblivion-fragments-2026-12-31.md#what-the-counters-measure)
record the live shader, the same indexed draw with ALWAYS, and a
NEVER control against the restored targets. The latter must produce
zero invocations. Avoided is 100 × (1 − sum live / sum ALWAYS) on the
paired sample. It estimates invocations avoided by the depth function.
It is neither the precise alpha rejection rate nor a hardware Early-Z
counter. The driver exposed no direct counter in the tested set.
No FPS from these diagnostic runs enters the timing comparison.

**Read.** Both [quad](viblivion-depth-2027-01-01-quad.csv) and
[dual](viblivion-depth-2027-01-01-dual.csv) counter exports use the
same new build. They share the same two off runs. Each export records
the actual draw-state counts for depth testing and writing, alpha
testing and blending, including calls with no invocations. The two
tables include the market. Road figures below are per completed
presentation, both eyes together in XR. Counts are millions of
invocations. The paired columns are totals across sampled draws.

| Run | Pass | Draws / frame | Invocations, M mean / max | Live / ALWAYS, M | Covered / pairs | Avoided |
|---|---|---:|---:|---:|---:|---:|
| z01bd | Leaves | 220.0 | 7.886 / 8.221 | 3.131 / 3.250 | 59 / 61 | 3.669% |
| z01od | Leaves | 220.0 | 8.164 / 8.415 | 0.839 / 0.860 | 57 / 60 | 2.499% |
| z01ud | Leaves | 220.0 | 9.243 / 9.287 | 2.003 / 2.003 | 44 / 46 | 0.0% |
| z01bd | Grass | 96.0 | 10.724 / 11.853 | 13.839 / 22.145 | 57 / 61 | 37.508% |
| z01od | Grass | 96.0 | 11.295 / 12.401 | 12.235 / 15.912 | 54 / 60 | 23.111% |
| z01ud | Grass | 98.0 | 25.615 / 25.615 | 29.329 / 29.329 | 39 / 46 | 0.0% |
| z01bx | Leaves | 546.0 | 141.336 / 142.966 | 2.827 / 3.064 | 23 / 23 | 7.735% |
| z01ox | Leaves | 554.0 | 142.626 / 144.094 | 3.394 / 3.993 | 24 / 24 | 14.989% |
| z01ux | Leaves | 554.0 | 158.971 / 159.502 | 0.447 / 0.447 | 17 / 17 | 0.0% |
| z01bx | Grass | 218.0 | 251.127 / 257.203 | 33.035 / 60.896 | 21 / 23 | 45.752% |
| z01ox | Grass | 214.0 | 204.189 / 210.244 | 72.872 / 98.032 | 20 / 25 | 25.665% |
| z01ux | Grass | 219.0 | 535.970 / 535.970 | 26.774 / 26.774 | 14 / 16 | 0.0% |

**Measured.** Suffix `od/ox` means off, `bd/bx` the grass vote and early
leaf test, `ud/ux` the corrected dual test. In the two windows together
the six runs contained 1,644,373 live vegetation calls. All had depth
testing, depth writes and alpha testing active. That includes all
248,639 blended calls. There were 991 complete control triplets,
908 with nonzero ALWAYS counts. NEVER produced zero invocations.
In the dual runs the live and ALWAYS sums agreed in each of the
eight pass/window groups. On the road, the XR grass probes recorded
214, 218 and 219 draws per presentation for off, quad and dual. The
first two locations were (−108136, −8619, 7110) and the last was
(−108136, −8620, 7110). All three desktop road probes recorded
(−108139, −8618, 7110).

**Derived.** The unmodified shader already avoided work through the
live depth function in both views. The dual controls showed no such
saving in the sample. In particular, turning on depth writes before
the discard would affect blended grass as well. A higher rejection
estimate for the quad sample does not show lower total work, since
the sampled draws varied. The XR quad run recorded more invocations
per presentation and showed no reliable gain in the paired trials.

**Decision.** Leave all experimental paths disabled. The useful result
is a reproducible rejection of two depth strategies and a regression
test for writing depth through cutouts. A future alternative must
preserve depth on discarded samples and reduce work before the diffuse
read. No production installation or game assets were changed.

## Cache audit and safety checks

**Measured.** The strict `shader_modes.py bare` check on the rejected
experiment failed. Removing only its extension and execution-mode
declarations did not recover an identical compiled module. The
[renderer keys](viblivion-depth-2027-01-01-keys.txt) identify the
reference, rejected and corrected programs by applying the private
compiler's cache naming routine to the three source strings. A
[desktop comparison](viblivion-depth-2027-01-01-modules.csv) and
[XR comparison](viblivion-depth-2027-01-01-modules-xr.csv) checked
the actual modules using those keys. Reference files matched between
the two builds. All six rejected binaries differed beyond just the
new mode. The table counts static SPIR-V stores. It does not measure
GPU memory traffic or establish the cost of an individual instruction.

**Measured.** The 12 cached comparisons were identical across desktop
and XR in byte lengths and store counts. The reference programs had
three static stores each. Rejected programs had 40 to 82 and corrected
programs 41 to 83. The extra instructions are an additional reason
not to attribute the whole timing change to one pipeline mode.

**Measured.** Core validation `y01ud` on desktop reported zero errors
and ten warnings. Its logged examples are unconsumed vertex attributes,
also present in the earlier [core control](viblivion-paired-2026-12-30.md#device-loss-and-diagnostics).
XR synchronization validation `y01ux` reported zero errors and zero
warnings. Both used the corrected option and captured both stops.
Neither launch was scored. The two validation modes cover different
checks. There was no GPU-assisted validation run.

**Measured.** The isolated fork suite passed 235 Python tests. All 170
native CTest targets passed. The optional byte comparison inside
`TimeInfo_TimeInfoTest` did not run because the local export at
`re/export/time-info/0x0047D150/bytes.bin` was absent. The device
negotiation and worker selection tests passed in 32 and 64 bits and
under AddressSanitizer and UndefinedBehaviorSanitizer. These include
missing features, an existing feature chain, duplicate extension names,
multisample fallback and refusal to count an unsupported proof.
The six shader translations passed their native and sanitizer checks.
No deployment or change to a player configuration was made.

## Reproduce

**Read.** Start from the [paired private build](viblivion-quads-2027-01-01.md#reproduce).
Keep the OBNG and previous native controls from that matrix. The first
two proof IDs are the diagnostic-only failure, excluded from every
performance result. Check both new replays before measuring the candidate.

```sh
set -e
run() { python3 -B tools/viblivion/paired_run.py --exclusive "$@"; }

# Historical failure at 5f4c121, proof only
bash tools/viblivion/bench_build_vegetation.sh --mixed-proof --repeat-proof
run d01dp:native:desktop:dual-proof d01xp:native:xr:dual-proof

# Corrected shader at 833edca
bash tools/viblivion/bench_build_vegetation.sh --mixed-proof --repeat-proof
run d02dp:native:desktop:dual-proof d02xp:native:xr:dual-proof
PYTHONPATH=tools/viblivion python3 -B -c 'import sys,json;from vegetation_report import proof, ROOT
for name in sys.argv[1:]:
 p=ROOT/"runs"/name;print(name,proof(p,json.loads((p/"meta.json").read_text())))' d02dp d02xp
python3 -B tools/viblivion/shader_modes.py dual d02dp d02xp
run d01ox:native:xr d01bx:native:xr:dual d01bd:native:desktop:dual d01od:native:desktop
run --shader-pairs 1 t01ux:native:xr:dual t01ud:native:desktop:dual
run --shader-pairs 2 s01ud:native:desktop:dual s01ux:native:xr:dual
run --fragment-probe z01ox:native:xr z01bx:native:xr:quad z01ux:native:xr:dual \
  z01ud:native:desktop:dual z01bd:native:desktop:quad z01od:native:desktop
python3 -B tools/viblivion/vegetation_report.py --dual \
  d02dp d02xp d01ox d01bx d01bd d01od q01rd q01rx q01cd q01cx
python3 -B tools/viblivion/shader_pair_report.py t01ux t01ud s01ud s01ux
python3 -B tools/viblivion/replay_report.py d01dp d01xp d02dp d02xp
python3 -B tools/viblivion/fragment_report.py --states --compare z01ox z01bx z01bd z01od
python3 -B tools/viblivion/fragment_report.py --states --compare z01ox z01ux z01ud z01od
```

For the cache audit and validation runs use the additional tests
from `64eeb61` and `3c167b8`. The two validation commands are exclusive.

```sh
run --shader-validation core y01ud:native:desktop:dual
run --shader-validation sync y01ux:native:xr:dual
q="$PWD/build-engine/xr31"
clang++ -O1 -std=c++17 -DBENCH_SHADER_KEYS -I"$q/fork/src/RHI/Vulkan" \
    -I"$q/fork/src/ThirdParty/shaderc/include" tools/viblivion/test_vegetation.cpp \
    "$q/build/CMakeFiles/RHI.dir/src/RHI/Vulkan/DxsoTranslator.cpp.o" -ldl -o "$q/cache_key_test"
"$q/cache_key_test" "$q/input/Data/Shaders/shaderpackage017.sdp" > "$q/dual-module-keys.txt"
python3 -B tools/viblivion/shader_delta_report.py "$q/dual-module-keys.txt" d01dp d02dp
python3 -B tools/viblivion/shader_delta_report.py "$q/dual-module-keys.txt" d01xp d02xp
bash tools/viblivion/bench_test_with_fork.sh
ctest --test-dir build-tests --output-on-failure
```
