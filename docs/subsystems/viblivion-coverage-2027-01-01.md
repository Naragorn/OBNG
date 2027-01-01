# Vegetation coverage and same-draw fog controls, 2027-01-01

[Earlier shader trials](viblivion-vegetation-2027-01-01.md) · [Coverage by blend state](viblivion-coverage-2027-01-01.csv) · [All image comparisons, including failed samples](viblivion-coverage-2027-01-01-replays.csv)

## How much work survives?

**Read.** The private control in `5e51e7f` selects indexed grass (405)
and leaf (14) draws with a GREATER or GREATER_EQUAL alpha test, one
colour target, single sampling, live depth testing, no stencil and no
active game query. It uses the [existing sampler and target backup](viblivion-fragments-2026-12-31.md#what-the-counters-measure).
A separate Vulkan [precise occlusion query](https://docs.vulkan.org/spec/latest/chapters/queries.html#queries-occlusion)
and a fragment invocation query surround each of three submissions.
The first keeps the original depth function and disables only the final
alpha comparison via the existing fragment library key. It is never a
timing or visual candidate. The renderer restores both attachments,
issues the live shader with NEVER, then restores the depth function and
runs the live draw. The control refuses altered pass, frame, shader,
index range, render state, missing or duplicate modes and nonzero NEVER
results. The verifier at `e1c9aaa` retains fully occluded market groups
with a blank percentage. A road window needs covered samples.

**Measured.** The Deck exposed precise occlusion queries. Both launches
used the [same paired settings](viblivion-vegetation-2027-01-01.md#conditions),
render thread on, private binary SHA-256
`e8ebbe6f0be1d22b545eb99e84a6e7e471e56929a32b4bae56fe7db23404fafd`.
No timings enter from these controls. The covered count is the number
of sampled draws with at least one passing sample when the alpha test
is disabled. The last column is 100 × (1 − live / without alpha),
using the two sums of passing samples. NEVER produced zero samples
and zero invocations in every accepted triplet.

| Run | Window | Pass | Covered / sampled | Live invocations | Without alpha, passed | Live, passed | Rejected |
|---|---|---|---:|---:|---:|---:|---:|
| c01x, XR | Road | Grass | 20 / 25 | 37,420,019 | 6,303,883 | 1,247,943 | 80.204% |
| c01x, XR | Road | Leaves | 24 / 24 | 8,479,077 | 2,969,453 | 1,244,042 | 58.105% |
| c01d, desktop | Road | Grass | 41 / 59 | 7,075,195 | 817,022 | 206,810 | 74.687% |
| c01d, desktop | Road | Leaves | 59 / 60 | 1,307,740 | 272,347 | 83,425 | 69.368% |
| c01x, XR | Market | Grass | 0 / 46 | 6,947,551 | 0 | 0 | Undefined |
| c01x, XR | Market | Leaves | 22 / 22 | 1,675,534 | 703,509 | 315,566 | 55.144% |
| c01d, desktop | Market | Grass | 0 / 73 | 2,893,184 | 0 | 0 | Undefined |
| c01d, desktop | Market | Leaves | 34 / 34 | 336,605 | 111,353 | 54,822 | 50.767% |

**Derived.** Alpha rejection is substantial in the sampled road draws.
These are sample counts, distinct from shader invocations, unique pixels
or time. A passing sample may be overwritten later. Enabling discard
also changes how the driver can schedule depth tests, so a change in
invocations between these controls cannot be called a saving from
moving a comparison in the shader. With no passing samples even in
the alpha-disabled market grass controls there is no denominator.
No conclusion about all market grass follows.

## Fog specialization and image rejection

**Read.** Class A trial `728af3d` and `5e51e7f` keeps the low four bits
of the existing alpha specialization key. If the draw already disables
the generic fog helper, bit 4 lets the compiler remove that helper.
For vertex fog with table mode zero, bit 5 selects the same interpolated
factor. Other modes keep the dynamic helper. This does not disable any
scene fog, change the diffuse or shadow samples, or change the submitted
geometry. It is applied only to the six reviewed programs. The repeated
proof at `1b45dfd` restores the attachments for an additional A and B on
the first visible draw of each kind and whenever the first comparison
differs. Its SHA-256 was
`1aec1e40ce55fc2c1e287cc0a62c32a57e297897a3751eddcb3288e2000386d9`.

**Measured.** All four fog diagnostics bound key 1 for the reference
and key 17 for the trial, with the original generic helper already
disabled. The vertex fog case was exercised in unit tests only.
The table reports different bytes in colour / depth. Visible draws
changed the initial colour target. A repeat is a second original and
second candidate on the same saved inputs. All repeated originals
matched themselves and all repeated candidates matched themselves.

| Run | Trial | Visible / pairs | Repeats | Differences | Outcome |
|---|---|---:|---:|---:|---|
| k01dp | Desktop fog | 6 / 7 | 0 | 0 / 0 | Clean sample |
| k01xp | XR fog | 6 / 6 | 0 | 2 / 0 | Blended grass mismatch |
| m01dp | Desktop fog | 6 / 6 | 3 | 1 / 0 | Unblended grass mismatch, repeated |
| m01xp | XR fog | 6 / 6 | 4 | 1 / 0 | Blended grass mismatch, repeated |
| m01da | Desktop earlier alpha | 3 / 10 | 1 | 0 / 0 | Inconclusive, no visible grass |
| m01xa | XR earlier alpha | 6 / 6 | 3 | 0 / 0 | Clean sample |

**Derived.** Reject the grass fog specialization. The two repeated
differences persisted between modules with unchanged per-module outputs.
No performance result is credited to the rejected shader. The grass
route is now restricted to diagnostics. All sampled leaves matched.
The separate earlier-alpha diagnostic `m01da` selected seven grass
draws with no colour contribution. The subsequent mixed sampler varies
the ordinal after each frame gap to avoid revisiting the same draw.

**Unverified.** The device instruction or rounding change behind the fog
differences is unknown. A clean sample does not prove equivalence in
other views, on other devices or with modified content.

## Reproduction

Use the [previous private build](viblivion-vegetation-2027-01-01.md#reproduce)
and fresh IDs. The first four launches used the overlay at `5e51e7f`, the repeat
used `1b45dfd`. The latter also reads both coverage launches. Replays
remain diagnostic even if the comparison fails. Preserve mismatches.

```sh
bash tools/viblivion/bench_build_vegetation.sh --mixed-proof
python3 -B tools/viblivion/paired_run.py --exclusive k01dp:native:desktop:fog-proof k01xp:native:xr:fog-proof
python3 -B tools/viblivion/paired_run.py --exclusive c01x:native:xr:coverage c01d:native:desktop:coverage
python3 -B tools/viblivion/coverage_report.py c01x c01d
bash tools/viblivion/bench_build_vegetation.sh --mixed-proof --repeat-proof
python3 -B tools/viblivion/paired_run.py --exclusive m01xp:native:xr:fog-proof m01dp:native:desktop:fog-proof m01da:native:desktop:early-proof m01xa:native:xr:early-proof
```
