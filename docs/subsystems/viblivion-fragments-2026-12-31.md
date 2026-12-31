# Vegetation fragment invocations and depth rejection, 2026-12-31

[GPU scene split](viblivion-scene-2026-12-31.md) · [Raw window totals](viblivion-fragments-2026-12-31.csv)

## What the counters measure

**Measured.** The Deck's RADV VANGOGH graphics queue exposes Vulkan
pipeline statistics. Of 17 counters enumerated through
`VK_KHR_performance_query` none was a direct early depth rejection
counter. The private overlay `ba6d01d` collects the Vulkan
[fragment shader invocation and input assembly primitive counts](https://docs.vulkan.org/spec/latest/chapters/queries.html#queries-pipestats)
inside rendering, around each scene draw in passes 405 and 14.
These are invocations, not unique visible pixels. The two eyes share
one XR Present. The counter build SHA-256 was
`9790e26f3ac07a43579760e54a8bf6836dfe907d2dad486d862a0b03c876d650`.

**Read.** The probes use one pool per in-flight slot, reset at the
start of the command buffer. The worker collects results after its
fence and joins each draw to the original Present ID. A bounded trace
stores the pass, depth/alpha/blend state, primitive count, fragment
count and replay ID. The normal timing report refuses counter traces.

**Read.** A subset of indexed draws with depth testing, no stencil,
no other colour target and no active game query supplies the controls.
Choose an ordinal from the previous frame's population and alternate
passes every two API frames in XR or twelve on desktop. Save colour
and depth, draw with ALWAYS, restore the attachments, issue a NEVER
control, then draw with the original depth function. All three use
the same shader, geometry, bindings and inputs. The NEVER control
cannot update colour or depth here. The data checker rejects incomplete
triplets, duplicate modes or changed frame, pass, state or primitive count.

**Derived.** The estimated share avoided by depth testing is
`100 × (1 − sum(live invocations) / sum(ALWAYS invocations))` on
paired draws. NEVER tests whether the implementation can suppress
all invocations in the control. This is a differential estimate,
not a direct count of hierarchical Z or per-sample early rejects.
Changing the comparison and copying attachments can change the
driver's depth optimizations. This deterministic sample is not a
uniform census. Do not extrapolate its percentages to the whole pass.
Only the live rows enter per-Present counts. NEVER and ALWAYS enter
the control columns only. No timings are scored from these launches.

## Results

**Measured.** Mean / maximum live invocations per Present in millions.
The pair counts are covered / total, where covered means a nonzero
ALWAYS count. The NEVER count was zero for all eight groups.

| Run | Window | Pass | Presents | Mean / maximum M | Pairs | Live / ALWAYS in sample | Avoided |
|---|---|---|---:|---:|---:|---:|---:|
| z31x | Road | Grass | 93 | 240.023 / 246.449 | 23 / 23 | 24,221,166 / 52,988,648 | 54.29% |
| z31x | Road | Leaves | 93 | 144.208 / 145.327 | 24 / 24 | 5,430,024 / 5,521,484 | 1.66% |
| z31d | Road | Grass | 1421 | 12.374 / 13.579 | 52 / 59 | 9,869,448 / 15,991,232 | 38.28% |
| z31d | Road | Leaves | 1421 | 8.652 / 8.771 | 60 / 60 | 1,858,095 / 1,890,689 | 1.72% |
| z31x | Market | Grass | 183 | 0.224 / 1.607 | 39 / 46 | 6,190,465 / 7,129,636 | 13.17% |
| z31x | Market | Leaves | 183 | 0.957 / 0.984 | 22 / 22 | 1,242,912 / 1,279,756 | 2.88% |
| z31d | Market | Grass | 1875 | 0.008 / 0.316 | 61 / 78 | 2,011,217 / 2,041,421 | 1.48% |
| z31d | Market | Leaves | 1875 | 0.061 / 0.061 | 37 / 37 | 386,956 / 386,956 | 0.00% |

**Measured.** On the road, alpha blending was enabled for 232.270 M
of 240.023 M grass invocations per XR Present and 11.766 M of 12.374 M
on desktop. The recorded leaves had no blending.

**Derived.** Arbitrarily reordering grass for early depth rejection
would risk changing compositing. Instead the experiment schedules
the existing alpha comparison sooner inside the shader, keeping
the original submissions, depth writes and texture sampling rules.
It targets work after the shader has started. Do not expect fewer
fragment shader invocations from moving that comparison.

## Reproduce

Use the [private alpha build](viblivion-alpha-2026-12-31.md#reproduction)
first. All trials use the [same harness rules](viblivion-paired-2026-12-30.md#controls-and-exclusions).
Run this stage before installing the vegetation overlay. Use fresh IDs.

```sh
q="$PWD/build-engine/xr31"
clang++ -std=c++17 -I"$q/fork/src/ThirdParty/vulkan-headers/include" \
    tools/viblivion/fragment_counters.cpp /usr/lib/libvulkan.so.1 -o "$q/counters"
patchelf --set-interpreter /usr/lib/ld-linux-x86-64.so.2 --remove-rpath "$q/counters"
VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/radeon_icd.x86_64.json "$q/counters"
bash tools/viblivion/bench_build_fragments.sh
python3 -B tools/viblivion/paired_run.py --exclusive z31x:native:xr:profile z31d:native:desktop:profile
python3 -B tools/viblivion/fragment_report.py z31x z31d
```
