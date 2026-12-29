# Main-loop timing on the Classic desktop

This optional xOBSE observer is separate from the plugin build. Load
the same observer on both sides, including runs without OBNG. Keep
the instrument out of a player's installation. Use a fresh game
mirror with only the intended test plugins.

```sh
cmake -S tools/bench/frames -B build-frames -G Ninja -DCMAKE_BUILD_TYPE=Release \
  --toolchain "$PWD/plugin/cmake/toolchain-linux-clang-cl.cmake"
cmake --build build-frames
python3 -B tools/bench/frames/test_frames.py
```

Add the following to the OBVR harness arguments. Use the same game
INI, save, sound, render settings, driver and display on each side.

```sh
--headless --parallel --exclusive --no-steamvr \
--plugin "$PWD/build-frames/OBNGFrames.dll" --env OBNG_FRAME_TRACE=1 \
--game-ini 'Display:iSize W=1280' --game-ini 'Display:iSize H=800' \
--game-ini Display:iPresentInterval=0
```

Use [the market return](../../hand-scripts/obng-market-return.txt)
with OBVRHarness, or the [four-view fight](../../hand-scripts/obng-fifty-loop.txt)
with OBVRHarnessTall. The fight extends the Gold Road fifty-hold script
with a longer settling period and two more turns. OBVR
can override the requested game size even in flat mode. Check the
game actually reached the intended views. Run the reader on the resulting folder containing summary.md.

```sh
python3 -B tools/bench/frames/frames.py "$market" --size 1280x800 market:out woods:back repeat:done
python3 -B tools/bench/frames/frames.py "$fight" --size 1280x800 return50:reverse50 reverse50:front front:rear rear:check50 --actors 50
```

Some runner versions expect eye textures, rate and IPD even when
`ini Render Enabled=0`. The reader rejects failed runs by default.
Only use `--allow-missing-eyes` if that single check failed in a
completed desktop scenario. The reader prints the failure. It does
not change the harness result.

## What the numbers cover

**Read** In Steam 1.2.0416, Main::OnIdle 0x0040D800 calls
Main::Swap 0x0040D4D0 at 0x0040DF54. The receiver is in ECX,
there are no stack arguments and no return value is used. See
[the frame clock](../../../re/functions/0x0040D800.md) and
the names in tes4decomp Main.cpp. Other loops also call Swap.
Observe only this call site. The debug display reads the active
combatant and player-target counts at 0x0061EBF8 and 0x0061EBFE,
confirmed by CombatController.cpp and the independent
[step census](../../viblivion/CombatCensus.inc). The menu query
0x00578F60 is the one used by the game at 0x0040D800 and mapped
by OBVR's GameAddresses.h.

**Derived** One interval runs from the end of one Swap to the
end of the next. Swap includes presentation and any blocking.
Outside includes update, work between steps and any scheduling
delay. These are elapsed times on the main thread. They cannot
separate GPU time or count compositor frames. FPS divides the
number of retained intervals by their combined time. Percentiles
use sorted index floor(N p), like ride-frame-split.py.

**Derived** Exclude any interval with an endpoint in menu mode,
outside the requested marks or overlapping the first three seconds
after any mark (the runner takes pictures). With `--actors 50`,
both samples must show exactly 50 combatants. The PC range reports
how many targeted the player. A sample at each endpoint cannot
rule out a change in between. Empty windows return a nonzero
exit status. Use OBVR's load trace for time on a loading screen.

## Capture format

The DLL checks the harness environment, game version, load base
and code bytes before patching. An existing OBNGFrames.log in
the game folder prevents installation. A pre-touched file mapping
lets the harness collect complete rows after terminating the game,
even without a plugin shutdown callback. Budget about 8 MiB per run.
There are no file calls in the per-step observer.

The binary log copied into `plugin-logs` is little-endian. The
32-byte header contains the eight-byte signature `OBNGFR01`, stride
and capacity (u32), QPC frequency (u64), published row count and
invalid flag (u32). Each 32-byte row holds QPC ticks before and
after Swap (u64), targeting and total counters (i32), menu state
and a reserved zero (u32). A different thread, exhaustion of 262,144
slots, unexpected flags, truncated storage or a broken timeline
invalidates a capture. Use separate runs for longer tests.

## Full-rate comparisons

For a separate benchmark with the unmodified game's work frequency,
generate a private INI from this revision's player example.

```sh
mkdir -p build-full-rate
python3 -B tools/bench/full_rate.py >build-full-rate/OBNG.ini
python3 -B tools/bench/test_full_rate.py
```

This disables the player preset's lower update rates for distant
actors, references, cells, scripts, trees, water, shadows and 3D sound.
It also leaves wandering, the streaming budget, visibility tests,
asset processing, distant lists, grass envelope and lighting selection
to the game. Use `ini Render GrassAllAround=0` in the script to
avoid an extra OBVR override. Other OBNG changes remain, including
the scene update and vertex pack routes. Review the generated file
when adding a new route. This is a measurement preset only.

Add `--checked` to keep the original loading animation and enable the
checked grass, attachment, bird preload and full-rate reference
lookahead routes. Add `--quiet` to disable periodic summaries for
a separate run with player logging. Keep the two logging modes
separate. On its own the original command retains the player
example's loading bar override. Exclude that setting from a
quality-preserving loading comparison.

Run the same script and instrumentation in separate exclusive slots.
For an unmodified engine control, start with a clean game base, omit
OBNG.dll and OBNG.ini and keep OBVR and OBNGFrames. For an individual
route, keep the same DLL and vary just its INI key. Separate both
comparisons from player-preset measurements.

## Repeated visits and Linux process memory

For a single round trip use obng-market-return.txt as above. For six
returns and a roughly 506 s script, generate a fresh file in the build
directory. Keep the game base, power supply, observers, player save and
overrides fixed. Run the wrapper from the repository root. Supply the
same desktop options as above, including the observer and an isolated
OBVR build. Give each run a new artifact root.

```sh
python3 -B tools/bench/frames/returns.py --cycles 6 > build-engine/market-loop.txt
python3 -B tools/bench/frames/host.py python3 -B "$runner" build-engine/market-loop.txt \
  --artifact-root "$art" --save OBVRHarness --run-timeout 660 \
  --headless --parallel --exclusive --no-steamvr "${options[@]}"
python3 -B tools/bench/frames/returns.py --run "$art"/*/*-slot* --host "$art/host.csv"
python3 -B -m unittest discover -s tools/bench/frames
```

The wrapper forwards the harness exit status. It reads /proc for the
Oblivion.exe whose working directory matches that one slot, once a
second. It never writes to the slot. The optional card0 counters
cover the entire device. Linux RSS, anonymous RSS, process high water
and swap are in KiB. Physical reads are cumulative bytes charged to
the process, affected by the operating system file cache. A rising
RSS alone does not demonstrate a leak.

On card0 with the amdgpu driver the observer also appends raw hwmon
channels to each row. Per the [Linux amdgpu sensor documentation](https://docs.kernel.org/gpu/amdgpu/thermal.html),
freq1_input is the graphics clock in Hz, temp1_input the die reading
in thousandths of a degree Celsius, power1_average and power1_cap
the reported average and selected cap in microwatts. APU power
includes the CPU. These sparse observations may reveal different
conditions between runs. They cannot establish why one frame was late.
Unavailable channels are blank. Older captures without them remain usable.

Use --host only after checking that Wine's 10 MHz QPC and Linux
monotonic timestamps agree for the run. The report checks coverage,
sample spacing, mark order and one load per move following the two
startup loads. Its columns give duration in ms, main-loop passes and
presents for the load, then mean, p95, p99 and worst for gameplay in
ms and the count above 1/60 s. It excludes the first three seconds
of each stop, intervals touching menus and all transition frames.
OBVR limits pre-load frame dumps to six. After six, require the
same ordered completion records even when the start lines stop.
Traces with every start and end paired are also accepted.
Keep the load events themselves separate. As for frames.py, inspect
the desktop failure before allowing --allow-missing-eyes.

## Adjacent one-second comparisons

Use the full-rate forest with a one-second summary timer, a Timed
counter firing once per step named anim (0x00440400), CellAnimPrefetch=2
and CellAnimPrefetchAlternate=1. The log switch must precede the Timed
lines for the same period. Give the run directory to the reader.

```sh
python3 tools/bench/frames/pairs.py "$run" forest:finish CellAnimPrefetch anim --allow-missing-eyes
```

The first seven seconds after the start mark are for settling. Pair
complete adjacent one-second periods, assigning the log's on/off to
the period that just ended. A final unpaired period is reported and
excluded. Compare inclusive timer sums divided by calls of the nominated
timer. Frame rows exclude a further 50 ms just after each switch. The
first table pools individual frame intervals. In the second, each
period has equal weight. The last two columns give the standard error
of paired differences and the number of pairs where on took less
time. These are descriptive statistics for a single run. Repeated
observations of one scene can be correlated. Check the population and
the two separate builds before drawing a conclusion about frame cost.

For multiple views repeat --also with the next mark pair. Each
view starts its own sequence. A delayed summary fails the default
comparison. With --exclude-delays a two-second period drops its
entire pair and the reader reports the pair's start tick. No pair
is formed across a delay or turn. For the private actor timing test
the on state **includes** the extra statistics.

```sh
python3 tools/bench/frames/pairs.py "$fight" return50:reverse50 ActorUpdateStats anim \
    --also reverse50:front --also front:rear --also rear:check50 \
    --skip-after 3 --exclude-delays --allow-missing-eyes
```

With function timing disabled pass `-` for the timer name to use
the observed frame intervals alone. This is required for a switch
that flips on the render thread after the summary request, such as
DrawRejectAlternate. The reader rejects Timed rows in this mode.
The same clock, pairing, transition guards and menu checks apply.
There is no independent callback count to match against the Swaps.

## Stereo frame and GPU timing

Use [obng-woods-native.txt](../../hand-scripts/obng-woods-native.txt)
in a parallel, headless, exclusive OBVR slot without SteamVR. Match the
requested 4036x3376 per eye and 90 Hz, and record game settings separately.
For the one-pass comparison change only SinglePassStereo to 1 with OBNG
stereo enabled. The harness must pass. No OBNGFrames DLL is involved.
Read each capture with the same window, for example

```sh
python3 tools/bench/frames/stereo.py "$run" forest:finish --duration 28
```

The clock for profiler startup precedes script time. Require coverage
of all 28 seconds after the three-second guard and discard partial beats
on both edges. A beat runs from the end of one poses_wait to the next.
Work ends at the *start* of the next wait and splits at the end of the
intervening present. Each beat must have one or two passes in a consistent
pattern and one copy for each eye. The profiler calls both patterns
world_dual. This identifies the recorded work, not the contents of the eyes.

The scene carries the old present counter, the following present and frame
the incremented one (OBVR src/perf/Profiler.cpp). Use the pass index for
scene_pass and the eye for eye_capture. OBVR's GPU copy context sets the
eye and VR frame but no pass index (src/render/HeadsetRenderer.cpp).
The CPU copy context sets the pass index and eye but leaves VR frame zero.
Check nonzero VR IDs against the frame, reject ambiguous or missing matches,
and require ready, ordered GPU timestamp pairs at a common rate per beat.
Queries pending outside the view are reported for the whole capture.

CPU spans include any driver stalls. GPU elapsed time uses the device
clock, can include queue gaps and overlaps the CPU. Never add those clocks
or subtract one from the other. The total GPU scene time sums the passes
of a beat, the copy time sums the two eye copies. Each output row reports
nearest-rank quantiles and the count above the stand-in's refresh budget.
The stand-in measures no compositor or reprojection work.

For a mounted run with GPU timing disabled, validate both halves
independently before pooling the complete beats. For example

~~~sh
python3 -B tools/bench/frames/stereo.py "$run" gallop:halfway \
    --also halfway:finish --skip-after 3 --cpu-only
~~~

Each additional window must follow the previous one. The guard and
any duration apply separately to each. Require the same pass count
throughout. The CPU-only mode requires an untimed manifest and zero
GPU samples. It still checks frame IDs, event order, both eye copies
and complete coverage. A failed GPU measurement cannot use this mode.

For repeated trips, `returns.py` also reports the mean and longest load
for each destination, followed by the frame mean, p95, p99 and maximum.
The first market load stands alone. Frame statistics pool complete
intervals inside each settled window, so a gap between visits contributes
no extra frame and faster visits contribute more frames.

### Where anonymous pages reside on Linux

Give `host.py` the optional first argument `--memory-map`, before
the harness command, only in a diagnostic run. In the same slot and
process used by host.csv this reads /proc/PID/smaps once about eight
seconds into a market, woods, repeat, forest, return50 or rear visit.
One snapshot can take milliseconds. Keep these runs out of time
comparisons. The QPC rate and Linux clock assumption are the same as
for returns.py. Match the reported marks to those expected in the run.

```sh
python3 tools/bench/frames/segments.py < "$run/segments.csv"
```

The CSV keeps address ranges, protection, mapping kind, PID, clock and
memory counters, without file paths or page contents. Sum all resident
pages, then split the Anonymous counter into addresses below 4 GiB,
addresses at or above 4 GiB and mappings spanning the boundary. Include
private anonymous copies in file mappings as described in the
[Linux proc documentation](https://docs.kernel.org/filesystems/proc.html).
The low range may include runtime allocations. These samples do not
identify owners or infer a leak. An observer can race with mapping
changes while reading a live process.

### Check forest positions

Give `pose.py` one or more run directories to compare both forest and
finish. By default the maximum spread on each position axis is 0.2
game units. VR must also match the logged look vector exactly. Desktop
logs provide feet and relative eye height only. The reported patch
counts describe the render load. The reader does not treat counts as a
position or a visibility test. Check the script, quality settings,
completed run and patch counts separately. A common cell and heading
can leave the camera tens of units away after collisions settle.

### Pool release events

In the market script, set PoolPageRelease=1, PoolOrderTiming=1, a
summary timer and PoolOrder=0 for the existing sort, 1 for the
comparison or 2 to use the rebuilt sort. Run separately and exclusively.
Use the desktop options above and call `pools.py RUN` on each directory,
adding `--allow-missing-eyes` only for the known desktop verdict. It
rejects mismatches, reentry, missing events and a checked path with no
indexed blocks. The counters cover completed summaries only. The longest
release in each nonempty summary is assigned to the preceding mark and
the main-loop interval containing its start. The snapshots before and
after are unlocked totals for all game pools. A menu transition can
contain a whole load. Sort times nest inside release times. Mode 1 also
executes the original and checks links, so exclude it from speed claims.

Add `--transitions` to `returns.py --run` to check every out and back
leg. Each must start in play and have exactly one 0 to 1 to 0 menu
sequence before the next mark. The gap ends at the first recorded
menu Swap, the tail at the first subsequent non-menu Swap. The last
metric starts at the command mark and includes time before that gap.
The menu flag is sampled at Swap exit (0x00578F60). The script mark
can precede command execution. This does not measure when a fade
clears, the first visible frame or when input takes effect.

Use `--all-transitions` instead to include the first move from
ready to the market and print each internal load timer alongside
the corresponding mark-to-resume measurement. The difference is
arithmetic. It can include command dispatch, menu handling and
unobserved work on both sides of the load timer. It cannot be
assigned to any one of these phases without a separate trace.

### Adjacent decommits

Hold PoolOrder fixed when comparing PoolBatch. With the setup above,
PoolBatch=0 calls VirtualFree for each eligible page. Mode 1 keeps
those calls but reports the hypothetical plan. Mode 2 issues ranges
before releasing the pool lock. In a clean report, single plus groups
equals calls. Pages counts the original eligible requests. Mode 1 is
for checking adjacency only. The parser rejects a refused request,
retry, failed call, missing report or mixed mode. Inspect the game
log for individual counts on a rejection. A missing PoolBatch line
with the switch deliberately off is normal.

### Matched combat seconds

Run the same obng-fifty-loop script on both sides. Use the same game
profile and save, and choose the pair before inspecting participation.

```sh
python3 -B tools/bench/frames/matched.py CONTROL TRIAL --allow-missing-eyes
```

This requires two exclusive desktop runs at 1280 × 800. The ordinary
desktop health checks still apply. The program reports feet separation
at the marks, then takes complete one-second bins in the same view at
the same time after its command, three seconds away from either turn.
Each interval is counted once, in the bin in which it ends. The preceding
and following Swap must also have the required counts. `whole` includes
all common bins. `active50` requires 50 at every observation on both
sides. `sameTargets` also requires the same stable count of enemies
targeting the player. Output gives mean / p95 / p99 / maximum and the
number over 16.67 ms. Exit 2 means no strict match. Keep the results
for the entire run from frames.py alongside this conditional sample.

**Unverified.** Matching counts cannot equate the NPC identities, actions,
player positions, draws or audio in two simulations. The camera can move
through collisions even with the same heading commands.

### Background path requests

For a diagnostic run on 1.2.416 set `[Probe] PathQueue=1` and enable the
summary timer. The worker counters are cumulative. The main thread hands
off a new window at a step boundary on request, so a summary may trail
its window. Use marker QPCs and the same desktop trace as above.

```sh
python3 tools/bench/frames/path_queue.py --allow-missing-eyes "$run" ready:settled
```

`obng-queue-arena.txt` uses OBVRHarnessTall. `there` closes the menu.
The first burst can straddle the mark, so include `ready` and stop at
`settled`. This parser uses only whole windows and subtracts successive
worker totals. Report actual covered seconds. Do not equate requests to
searches. Repeat means an exact match of actor, builder, cell, world and
destination bits. Engine tolerance can admit others. The table has 2048
entries with at most 12 probes. Inspect lost, unmatched, cancelled,
changed and off-thread counts before interpreting the delays. Failure and
success both require a ready check. An in-flight job still counts toward
queue depth. See [the menu burst](../../../knowledge/threading.md#background-path-backlog-after-the-menu-closes-2026-12-29).

### Repeat the forest view

```sh
python3 tools/bench/fixed_view.py > build-engine/station-dual.txt
python3 tools/bench/fixed_view.py --single > build-engine/station-one.txt
python3 tools/bench/fixed_view.py --eyes > build-engine/detail-eyes-0.txt
python3 tools/bench/fixed_view.py --eyes --single > build-engine/detail-eyes-1.txt
python3 tools/bench/fixed_view.py --flat > build-engine/station-flat.txt
```

The position and pitch are set at `placed` before the existing yaw.
Use the same save, runner, game settings, headset and rate for both
sides. Compare the *observed* pose with `pose.py` and check the actual
stereo passes. Physics can move the player after placing. Repeat the
unmodified control to check variation. The two image scenarios replace
timing with full-resolution eye dumps and use shorter waits after
`forest`. Never use their frame times to compare speed.

### Join heap samples to resident pages

On a diagnostic market loop, run `host.py --memory-map`, enable
`[Probe] Memory=1` and set `[Log] SummaryTimer=1` with
`SummaryEverySeconds=3`. Preserve the original hierarchy with
`segments.csv` in the artifact root above the scenario and slot.

```sh
python3 tools/bench/frames/regions.py --allow-missing-eyes "$slot"
```

The current Linux observer and Proton QPC both use 10 million ticks per
second. The script checks the visit list and clock, requires stable heap
bounds, and pairs the middle of a mapping read with the closest heap
summary within three seconds. Positive lag means the mapping sample
came later. A mapping partly inside stays separate. Mapped address bytes
include the address space of intersections, resident totals use only the
Anonymous counter. The snapshot is diagnostic and asynchronous. Neither
the carved top nor the number of blocks is live payload in bytes.

### One combat stimulus in the arena

Use `tools/hand-scripts/obng-armed-arena.txt` with OBVRHarnessTall,
the same current OBNGFrames observer on both sides, and add
`--plugin "$PWD/build-frames/OBNGArena.dll" --env OBNG_ARENA_WAKE=1`.
This requires xOBSE 22 or later, the harness flag, the trace flag and
stock 1.2.416 cell-lock and lookup entries. Never deploy this test DLL.

The first positive targeting count starts a two-second delay. One
xOBSE game task then checks the exact roster of dynamic 00069AD1
references in ICArena 00037867. Only the list snapshot holds the
engine lock. Before issuing each `StartCombat player`, resolve the ID
and recheck the reference and cell. No later commands correct combat
counts or restrict behavior. Require a fresh `plugin-logs/OBNGArena.log`
with `status=6`, `found=50` and `sent=50`. A console acknowledgement
alone cannot establish that the actor entered or stayed in combat.
Check the trace for both counters throughout each measured interval,
using `matched.py` for the two runs. Keep ordinary unprompted fights as
a separate workload.

### Attribute live heap requests

`OBNGHeap.dll` is a separate observer in this directory's build. Use
`--env OBNG_HEAP_SITES=1 --plugin "$PWD/build-frames/OBNGHeap.dll"` in
both exclusive desktop runs of a repeated market script. Keep the
OBNGFrames trace and leave HeapCalls off. This observer is gated on
the harness and stock entry signatures. It adds 12 MiB of addressable
slot storage plus the summary table, visits the table every three
seconds and writes a site log on a timer thread. Timing these runs
would include detour, memory and observer costs.

```sh
python3 tools/bench/frames/heap_sites.py --allow-missing-eyes "$slot"
```

The key is the return address at 0x00401AA0 or its caller's return
address through the stock wrapper at 0x00401F00. Each successful normal
game-heap allocation after installation contributes one record up to
its 0x00401D40 free. Requests outside the arena, including pool and
overflow storage, are excluded. Sizes are requests, excluding headers
and allocator rounding. Unmatched frees can precede observed allocations.
Report lost events, unmatched frees and the difference to the separately
read heap block count minus its free count. Each slot is individually
consistent, the snapshot spans time. A higher count at a site identifies
a lead, never sufficient evidence for freeing objects or claiming a leak.

### Require an exact player target count

```sh
python3 tools/bench/frames/matched.py CONTROL TRIAL --allow-missing-eyes \
  --actors 50 --all-targeting --by-view
```

With `--all-targeting`, the `sameTargets` rows require both the active
and player-targeting counters to stay at the requested count throughout
each common second, including both bracketing observations. Per-view rows
use that same selection. The `whole` and `active50` groups remain visible
for diagnosing exclusions. Use equal scripts. Never pool different actor
counts or prompted and unprompted fights.

For a separate 64-actor load, keep all ten placements and settings.
Insert two more groups at the last radius, after direction 1. The
existing mark names refer to the scenario, never the observed count.

```sh
sed '/^console-at wave50 player.placeatme 00069AD1 5 380 1$/a console-at wave50 player.placeatme 00069AD1 7 380 2\nconsole-at wave50 player.placeatme 00069AD1 7 380 3' \
  tools/hand-scripts/obng-armed-arena.txt > build-engine/armed64.txt
```

Use `--env OBNG_ARENA_WAKE=64` in place of the 50-actor flag,
check the event's `expected=64`, `found=64`, `sent=64` and QPC between
`wave50` and `opening50`, then compare with `--actors 64 --all-targeting`.
The original switch value 1 still accepts exactly 50. Neither size
tries to correct later combat counts.

### Attribute by active actor call scope

Add `--env OBNG_HEAP_ACTORS=1` to the heap observer above and pass
`--actors` to `heap_sites.py`. This replaces return addresses with the
innermost actor's reference ID inside TES::AttachModel 0x00441EF0,
TESObjectREFR::Load3D 0x004E4080 and TESNPC::Clone3D 0x00521A40.
It keeps no actor pointer outside those calls. A non-actor nested in
a tagged call keeps the surrounding actor. FFFFFFFF means no actor
context. The log starts with `actor-scopes`. The two parser modes reject
each other's input. Unrelated or shared objects created on the same
stack count toward that ID. A job that runs later on another thread
can fall outside the scopes. The groups alone cannot establish
ownership or reachability.

### Follow the model returned by the actor calls

Add `--env OBNG_HEAP_ROOTS=1` to the two heap switches above. Keep
the frame trace. This option observes the returns of 0x004E4080 and
0x00521A40 and the existing decrement at 0x004E136C in
TESObjectREFR::Set3D 0x004E0F80. The import receives the original
field address. Its return value still controls the stock branch.
On entry to MemoryHeap::Free 0x00401D40 the observer invalidates the
address and timestamps the request. It never follows an old pointer
or adds a reference. A later model in the same storage gets a new
record. `OBNGRoots.log` uses generation numbers and reference IDs.
Run from this directory on a complete market loop.

```sh
python3 roots.py --allow-missing-eyes /path/to/desktop-run
python3 roots.py --allow-missing-eyes --actor FF000BD2 /path/to/desktop-run
```

A positive count after the reference lets go is evidence of another
reference at that instant. An observed free takes precedence at later
marks. An absent free could also be another allocator or a path the
observer missed. An unseen load has creation tick zero. The reader
rejects ambiguous associations, duplicate drops, overflow, interrupted
scans and missing coverage. The 4096-generation limit and four slots
per hash bucket suit short controlled reproductions. Do not compare
frame times from this diagnostic.

### Trace one reference and the first model it loaded

In place of `OBNG_HEAP_ACTORS=1` use a specific reference such as
`--env OBNG_HEAP_ACTORS=FF000BD2`. Supply eight uppercase hex digits.
Zero and FFFFFFFF are reserved. The file now starts with
`focus-sites FF000BD2`. Use `heap_sites.py --focus FF000BD2` for the
return addresses within this actor's scopes. Other requests still
count in FFFFFFFF to keep the total comparable with the heap.

Add both `--env OBNG_HEAP_ROOTS=1` and `--env OBNG_HEAP_OWNERS=1`
for a separate observation of the first model from this actor. Run
`owners.py --allow-missing-eyes /path/to/desktop-run` after completion.
This checks the two stock interlocked imports against kernel32, then
observes only calls on this model's +4 field through those EXE slots.
The existing decrement probe reports its original return site 0x004E1372.
Every operation still calls the original import. The address is retired
at its first free, with no attempt to track a reused address. No DLL
imports change. This diagnostic is incompatible with a lock probe
that changes the same slots. Keep both out of timing runs.

The log holds at most 262144 events. The reader rejects missing events,
unpublished tails, a mismatched release and missing final scans. Check
the number of threads and counter gaps before using event order.
Reservation order can differ from evaluation order across threads.
The initial count is inferred from the first observed change. Direct
writes and calls in other modules may escape this observation. A net
increment at a site is not by itself proof of a missed release.

## Compare submitted scene load during a desktop fight

Build the optional observer in its own folder. The same
`OBNG_FRAME_TRACE=1` and harness guards apply. Use the same binary on
both sides. There is no render hook and no graphics API call.

```sh
cmake -S tools/bench/frames -B build-scene -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DOBNG_FRAME_SCENE=ON --toolchain "$PWD/plugin/cmake/toolchain-linux-clang-cl.cmake"
cmake --build build-scene --target OBNGFrames
python3 -B tools/bench/frames/geometry.py "$A" "$B" --actors 50 --within 5 --allow-missing-eyes
```

**Read** in Steam 1.2.0416, independently in PC1.2.1 Main.cpp,
BSShaderAccumulator.cpp and XINISetting.cpp. Main::Swap 0x0040D4D0
calls ResetAccumulatorStats 0x007A99A0 at 0x0040D4F3. Four of its
unconditional stores address the counters below. GetAccumulatorStats
0x004048B0 reads them as outputs 1, 3, 4 and 5. SceneCountsOracleTest
checks those four outputs against the original getter and both
branches of the mapped reset.

| Field in row order | Address | Example update |
| --- | --- | --- |
| Registered objects | 0x00B42CD0 | RegisterObject 0x007AD270 at 0x007AD4EB |
| Registered triangles | 0x00B42CC4 | RegisterObject 0x007AD270 at 0x007AD517 |
| Batches | 0x00B42CBC | RenderPassList 0x007AC9A0 at 0x007ACDE9 |
| Triangles across passes | 0x00B42CB4 | RenderPassList 0x007AC9A0 at 0x007ACE05 |

**Derived** `OBNGFR02` adds four u32 counters to each original row
after Swap, 48 bytes in all. This costs 4 MiB more per process.
The earlier observer remains the default. The readers distinguish
the formats and matched comparisons reject mixed layouts.
The reported frame uses the row at its end. These counts describe the
engine accumulator. They cannot establish final D3D calls, visible
pixels, matching poses or a common amount of GPU work.

**Derived** use the combat criteria of matched.py, including the
bracketing observations, equal player-target and active counts and
the three seconds excluded at both ends of each view. First report
every qualifying second, then show the subset with four positive
per-Swap means each within the requested percent of the smaller mean
in that second. A zero mean disqualifies the second from that subset.
Exit 2 if none overlap. This extra cut is a diagnostic. Removing
differences in the very work a route aims to reduce can bias results.

To intersect **all** comparisons on the same seconds, pass the runs in
first order and then reverse order. For example, A can be the game without
OBNG, B the baseline and C the build under test.

```sh
python3 -B tools/bench/frames/geometry.py "$A1" "$B1" "$C1" "$C2" "$B2" "$A2" \
    --paired --actors 50 --within 5 --allow-missing-eyes
```

This also accepts four runs in A B B A order. Each field must stay
within 5 percent of its **smallest** mean over all six (or four)
runs in a second for that second to qualify as similar. Passing
several separate tests against the first run would be weaker.
Pooled rows concatenate the two sets of eligible intervals at
a common clock frequency. They have twice the time exposure,
with no interval across a run boundary. Each role comes from
its position in the argument list. Verify the plugin hashes
and settings in each summary before assigning roles.

## Virtual address gaps at the same visits

Use the existing metadata only. From the repository root run

```sh
python3 -B tools/address-space.py --segments <build-run/segments.csv
```

**Derived** each row gives the total unmapped bytes (in MiB), length of
the largest hole and its start in three address bands. Low covers
[64 KiB, 2 GiB), high [2 GiB, 4 GiB) and all combines the bands
without splitting a contiguous hole at 2 GiB. If lengths tie, the
higher address wins. A fully mapped band gives 0, 0 and a dash.
Reserved mappings count as occupied even if they have no resident
pages. This offline view complements `regions.py`. It cannot say
which addresses a Windows allocation would obtain. See the [earlier
Wine observations](../../../knowledge/memory-and-address-space.md#under-wine-virtualquerys-free-count-misses-the-room-above-2-gb-2026-12-18).

## Check a comparison against the original

Before interpreting the frame data, check the records of a controlled
Deck series in test order. Use the actual slot directories. A has no
OBNG, B has the older DLL, C the new DLL. The tool also accepts A B,
A B C and A B B A. For the 50 or 64 actor fixture with b6f5df9 or later
supply `--actors`. This checks dispatch between the marks. Still check
the two counts throughout each interval using geometry.py or matched.py.

```sh
python3 -B tools/bench/frames/controls.py "$A1" "$B1" "$C1" "$C2" "$B2" "$A2" \
    --allow-missing-eyes --actors 50
```

Omit both switches for stand-in VR. Keep host.csv two levels up,
beside the scenario directory. The tool requires the same script,
save name, headset, Render mode, marks, game overrides, common plugin
files and xOBSE load order. All loaded DLLs have to match the declared
set. The compared DLLs share the same OBNG.ini, plugin overrides and
load position. Hosts must report AC and one common power cap, with
coverage through all marks as in returns.py. A gap of two seconds or
more fails the host check even when the frame trace is intact.
If every gap is strictly outside the scenario, controls.py also checks
the comparison between the first and last marks, including host spacing
on the intervals that bracket those marks. It prints the bounds of
each external gap and **still exits with an error**. A gap crossing a
mark, a counter reset or a non-increasing tick fails immediately.
Do not infer continuous power, memory or CPU coverage across a gap.

It uses the recorded hashes and the save name. Check the underlying
game, load order of data files, save contents, mod versions and any
other environment flags separately. Pose, AI state, clock speed and
sampled GPU load can differ on the same inputs.

## Account for the arena entrance separately

Use the b6f5df9 or later fixture and first check the recorded
comparison [controls](#check-a-comparison-against-the-original).
For example, to inspect both 64-target runs,

```sh
python3 -B tools/bench/frames/entry.py --actors 64 --allow-missing-eyes "$A" "$B"
```

**Read** Arena.cpp records the dispatch tick after sending the
commands, before writing the log. FrameTrace.cpp reads the active
and targeting counts just after each Swap. The dispatch row is the
first Swap ending at or after that tick. Its elapsed time includes
other work. First full is the first sample with both counters at
the requested value. This can occur before dispatch. All event
times are milliseconds relative to wave50.

**Derived** the spawn diagnostic covers every interval overlapping
the first three seconds, including any interval crossing the split.
That time includes the harness picture, placement and combat commands.
Keep it separate from ordinary frames. Settled covers only complete
intervals in seconds 3–9, leaving a gap before opening50. Require both
counts at both boundaries, including the observations bracketing them.
A menu, ongoing combat at the start, an extra mark, missing coverage,
an out-of-window dispatch or a count change in the settled window
fails the check. Neither the placement commands nor the one-time
event replay the same fight. The later four turns still need their
own combat and scene comparisons.

## Which part already exceeds 16.67 ms

Pass `--budget` to geometry.py to print an additional row for each
reported group. The five counts partition the same intervals.
The check uses QPC ticks against the exact 60 Hz boundary.

- `met` fits the full interval from one Swap end to the next.
- `sum_only` exceeds the budget only when adding both parts.
- `Swap_only` has the ending Swap alone over budget.
- `outside_only` has the time up to that Swap alone over budget.
- `both` exceeds the full budget in each part independently.

**Derived** these are elapsed times. The part inside Swap includes
presentation and possible blocking. The part outside includes waits
and scheduling delays too. Holding one part fixed and reducing the
other to zero gives a bound for that recorded interval only. Changing
one may affect the other. The counts neither attribute GPU time nor
predict an attainable frame rate.

## Compare asset settings on one build

Use an empty output path in the worktree. The paired generator reads
the player INI, holds update rates at one, disables the generated LOD
lists, update checks and grass extensions, and keeps summary counters
in both arms. Check the exact route list in asset_profiles.py.

```sh
python3 -B tools/bench/asset_profiles.py build-engine/asset-pair
```

Use the OBVR harness with the same save, game overrides, OBVR, verified
OBNG-texconv.exe and stand-in on every run. Use an exclusive headless
parallel slot, without SteamVR or light mode. Run obng-assets-flat.txt
or obng-assets-vr.txt in tools/hand-scripts. A omits OBNG.dll and
OBNG.ini. Give B and C the same DLL and the generated off and on INIs
respectively. On desktop keep the same OBNGFrames observer in all three.
Use no INI overrides. For one mode in test order, supply the slot paths.

```sh
python3 -B tools/bench/frames/controls.py "$A1" "$B1" "$C1" "$C2" "$B2" "$A2" \
    --presets build-engine/asset-pair/{off,on}/OBNG.ini --allow-missing-eyes
python3 -B tools/bench/frames/pose.py "$A1" "$B1" "$C1" "$C2" "$B2" "$A2"
```

For VR omit --allow-missing-eyes. Add --same-patches to pose.py
to reject different grass patch counts even at the same camera
position. An identical count cannot establish identical grass geometry. For each run use frames.py on desktop or stereo.py in
VR for forest:finish and battle:fought separately. The default 3 s
guard skips screenshot work. The latter window exercises the body
loader after one command requests 50 zombies. AI remains on. Do not
infer a fixed combat population from the spawn command. Check route
installation and actual use in plugin-logs/OBNG.log. Check the cache
state at startup as the reusable slot can already have DDS entries.

## Compare a local shader package on the same OBNG binary

For the isolated forest experiment, supply an unchanged copy of the
game's Shaders directory in the worktree. Only the original package
017 with the recorded hash is accepted. The package is for the harness
only. A game or mod which disables the alpha test may use the RGB
output at zero alpha. The trial package cannot check that state.

```sh
python3 -B tools/bench/foliage_package.py build-engine/stock build-engine/pair
```

Use obng-foliage-flat.txt or obng-foliage-vr.txt in tools/hand-scripts
and the settings in the [asset series](../../../docs/subsystems/mod-assets.md#combined-asset-work-at-full-simulation-rates-on-deck-2026-12-29).
The stand-in is set to 90 Hz in both cases. Keep the same observer
on all desktop arms and omit it in VR. Give A and B the absolute
stock directory with --data-from "Shaders=$folder" and C the new
directory. Use the same on profile in B and C, the same OBNG.dll and
no OBNG in A. Keep the DDS helper in all three slots.

For each run, keep the SHA-256 manifest next to host.csv in the
artifact root. Run the checker with the slot paths, in order. The
first three paths suffice for one direction. Use --same-patches to
add a stricter grass-count check. The tool checks the reported folder
against the 19 recorded hashes, the single changed package, all other
controls and the camera. It requires two scene passes in VR.

```sh
sha256sum "$folder"/*.sdp > "$artifact_root/shaders.sha256"
python3 -B tools/bench/frames/shader_trials.py "$A1" "$B1" "$C1" "$C2" "$B2" "$A2"
```

The timing utility does not establish that a given shader ran, which
alpha states were used or whether any output pixels changed. Inspect
those separately before interpreting a timing difference.

### Compare both shaders within one forest

This separate diagnostic uses the same scene throughout. Each group
of four 500 ms blocks contains stock, grass, leaves and both,
with positions balanced across four groups. It uses two cycles. It
keeps shader references for the lifetime of the test process and
reads the bound shader at draw time. Its times include probe overhead.
Keep these results separate from the three-way package trial.

Start with a current Linux cross-build from tools/build-plugin.sh
--no-deploy and the same toolchain on PATH. The following stages the
two original and two modified programs in an ignored private output
folder and builds a diagnostic DLL beside them. Keep the entire folder
local. Its generated header and DLL contain game data.

```sh
bash tools/bench/build-foliage-cycle.sh build-engine/stock cycle
```

Use the **stock** folder for --data-from, the original 24 s forest
scripts above and build-engine/cycle/OBNG.dll via --plugin. Use the same on profile
with UnroutedDraws=1 and SummaryEverySeconds=5 in the slot. Keep all other
settings and checksums as above. The probe requires the exact source
program, enabled alpha test and GREATER on every applicable draw.
It sets and restores a separate shader object even for stock.

```sh
python3 -B tools/bench/frames/shader_blocks.py "$slot"
```

The driver switches at the first image-space boundary in a new
500 ms period. The reader trims 125 ms at the start and 25 ms
at the end and requires complete frames inside those limits. It
rejects skipped blocks, missed hits, device errors, refusals and
different grass counts at the two marks. The paired change compares
block means against stock in their own group, equally weighted.
Pooled times weight each frame equally.

### Count passing samples in the stock forest

```sh
bash tools/bench/build-foliage-cycle.sh build-engine/stock area --coverage
python3 -B tools/bench/frames/foliage_area.py "$slot"
```

Between the two commands run the forest script as for the block
probe above, using build-engine/area/OBNG.dll, the stock directory,
the same INI, desktop observer or dual-eye profiler and the same
manifest. Keep the 24 s scene and the full settings. Use a fresh,
exclusive slot with the engine occlusion culler off. The probe
checks exact stock program bytes and does no shader substitution.
Its generated files contain game data. Keep them out of Git.

The [probe](../FoliageCoverage.h) chooses about one in 64 matching
draws with a fixed-seed xorshift generator. The target must have
the expected viewport, no second colour surface, no stencil test,
GREATER alpha and writable LESS_EQUAL depth. For each eligible draw,
count four replays without colour or depth writes, then the original
draw with writes. Keep the depth surface intact. In order, the four
tests use ALWAYS for both comparisons, enable only the original alpha
comparison, only the original depth comparison, then both. Counts
include overlapping samples. The last query measures the ordinary
draw, including depth updates between its primitives.

Read results in submission order without a flush. Abort interpretation
on overflow, device failure, missing results or impossible counts.
Report only paired whole windows inside forest + 3 s through finish.
Use this diagnostic for visibility only. Replays and queries cost time
and can affect other active queries. A zero result is specific to the
queried draw in that view. It is unsafe to reuse it as a skip decision
after the camera, geometry or depth buffer changes.

The same --coverage build also tests four consecutive primitive
ranges on the read-only replays. The analyzer can read the original
whole-draw logs or the newer paired format. Splits must cover all
selected, accepted draws. Replaying a triangle list advances by three
indices or vertices per primitive. A strip advances by one, keeps
two shared vertices and starts every piece on an even triangle.
Both pre-test and post-test sums must equal the unsplit counts on
each draw.

A piece with no passing samples cannot add to the parent draw
under the measured state. Count its area as extra only when another
piece passes. The runs column counts consecutive surviving ranges
after merging adjacent pieces, excluding entirely hidden draws.
This measures an opportunity under perfect visibility knowledge.
The test obtains that knowledge by drawing the geometry multiple
times and does not skip any real work.
