# OBNG and native GPU work at the same two stops, 2027-01-01

[Roadmap](engine-presentation.md) · [Raster and camera controls](viblivion-raster-2027-01-01.md) · [Settings and limitations](viblivion-paired-2026-12-30.md#controls-and-exclusions)

**Read.** The private paired runner now accepts `classic:…:profile`
with the same OBNG binary and the timestamp probe switched on in
the slot INI. It records every fifth shadow step, with summaries
every three seconds. OBVR's GPU probe remains disabled. This stride
alternates eyes when shadow steps alternate. The native `presurvey`
arm uses the saved renderer before the new raster observers, SHA-256
`29b94b664ce956a655e832cf7e99dd77e27211be023448c6202d23cf2e05d0de`.
No optional optimization, no readback experiment or deployment.

**Measured.** All four launches used AC, the same asset manifest, save,
weather, quality, headless stand-ins and exclusive slots. The desktop
wrapper still lacked its three headset-only fields. Frame and script
checks passed. Both XR renderers used two separate views. The two
camera and placement distributions differ as recorded above. The
road GPU clocks averaged 1474 MHz and 1600 MHz in XR, 970 and 1464
on desktop (Classic / native). Clocks were not forced.

## OBNG

**Read.** Weight full summaries within each common 12-second window
by ready samples. At least two complete summaries are required.
Reject missing, lost, omitted and disjoint records. The observer retains
the last nonzero target per finish. Finish zero is a 1024 × 1024 target
in these runs. Each summary has exactly one finish at the requested
scene size. The desktop market also reports 256 × 256 targets.
The top lists below sum matching labels across all finishes. A label
absent from a top list has unknown cost. This is a sample from the
shadow step, not a stereo pair. The XR road produced 52 samples in
9.012 s at a stride of five, consistent with twice the measured
14.58 delivered pairs per second. Readback can lag submission.

**Measured.** Three complete summaries per cell with 0 lost, 0 disjoint
and 0 omitted spans. Mean / largest window mean in ms per sample.
No worst individual GPU interval is available from these summaries.

| Run | Scene | Samples | Span | Grass 405 | Leaves 14 | Grass shadow 407 | Image space |
|---|---|---:|---|---|---|---|---|
| gp1cx | Road XR | 52 | 30.108 / 30.189 | 10.619 / 10.647 | 6.527 / 6.558 | 1.987 / 1.999 | 3.344 / 3.356 |
| gp1cd | Road desktop | 158 | 6.897 / 6.990 | 1.743 / 1.817 | 1.202 / 1.251 | 0.603 / 0.634 | 0.574 / 0.601 |

## Native

**Measured.** Mean / worst GPU ms per Present, both eyes in XR.
Intervals can include work between adjacent markers.

| Run | Window | Total | Scene | Grass 405 | Leaves 14 | Water | Post |
|---|---|---|---|---|---|---|---|
| gp1nx | Road | 118.458 / 120.367 | 87.687 / 88.605 | 40.623 / 40.698 | 26.385 / 26.553 | 8.687 / 8.783 | 15.991 / 16.705 |
| gp1nd | Road | 8.015 / 9.708 | 5.804 / 7.164 | 2.296 / 2.911 | 1.721 / 2.138 | 0.646 / 1.577 | 1.373 / 1.624 |
| gp1nx | Market | 57.643 / 69.996 | 22.491 / 27.347 | — | — | 13.978 / 17.339 | 15.781 / 19.362 |
| gp1nd | Market | 5.244 / 15.541 | 1.738 / 5.170 | — | — | 1.479 / 6.549 | 1.802 / 3.380 |

**Measured.** Across 102 road Presents the ordered left/right 405
costs were 19.302 / 19.349 and 21.321 / 21.365. Their second 405
intervals alone averaged 18.688 and 20.709. Leaves were
13.196 / 13.307 and 13.190 / 13.357. There were 1,440 complete
road GPU samples in the desktop run.

**Derived.** Native pass 405 remains first on the XR road, 34.3% of
total GPU time and 46.3% of the scene. The second interval accounts
for 97.0% of it. Both engines have substantial leaf cost, and the
native post region also deserves inspection on the market. Differences
of timing boundaries, clocks, placements and texture contents preclude
a causal attribution to any one implementation from these profiles.
Use repeated, within-renderer comparisons for a change. No FPS gain is
claimed for the instrumentation.

```sh
cd tools/viblivion
python3 -B paired_run.py --exclusive gp1cx:classic:xr:profile
python3 -B paired_run.py --exclusive --gpu-profile gp1nx:native:xr:presurvey gp1nd:native:desktop:presurvey
python3 -B paired_run.py --exclusive gp1cd:classic:desktop:profile
python3 -B paired_report.py gp1cx gp1nx gp1nd gp1cd
python3 -B paired_pass_report.py gp1cx gp1cd
python3 -B eye_report.py gp1nx gp1nd
python3 -B scene_report.py gp1nx gp1nd
```
