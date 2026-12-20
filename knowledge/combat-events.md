# Combat event choices and actor skeletons (2026-12-20)

**Read.** OBNG `c87b583` and Viblivion bb00a7d. Continue the
[attribution and trial](actor-frame-map.md#detection-and-combat-events-2026-12-20).
All Classic addresses below refer to the Linux slot executable with MD5
`12ce4840e11c64820943925f932d488f`. Disassembly checked against tes4decomp.
The installed games and native checkout are unchanged.

## Classic routes

**Read.** [CombatEvents.cpp](../plugin/src/CombatEvents.cpp) installs two
independently switched routes. A missing key or unknown value selects the
original. Mode 1 enables the route. Mode 2 runs a comparison and uses the
original result. The installer checks the code at the patch sites, the
stock entry instructions and selected branches. It declines conflicting
event trials and the ally census.

- **Class B, [Route] CombatJoin.** Only the existing target event loop,
  0x0064C230 → 0x0067CDB0. See MiddleHighProcess.cpp:2243–2271 and
  SpectatorPackage.cpp:660–710. The [team search](../src/engine/world/CombatEvents.h)
  records up to 512 members on the main thread in fixed scratch space. It
  checks for the entrant while walking the member list. For a new member
  the last qualifying team wins, so evaluate from the tail and stop on
  the first match. For an existing member pass team zero, which the
  original discards. The engine still owns allocation, flags, the final
  membership check, insertion and deallocation. No cache survives the call.
- **Read.** The explicit-team path sign-extends the low byte, with -1
  reserved for automatic selection (0x0067CE28..0x0067CE44). Use the
  original for an unrepresentable team, explicit inputs, the player,
  guards, re-entry, a missing actor or list, overflow, or an unexpected
  disposition or controller method. The latter is Actor::GetCombatController
  at 0x005E6190 (Actor.cpp:1348), which reads the process and current package.
  See [call sites and side effects](actor-frame-map.md#detection-and-combat-events-2026-12-20).
- **Class A, [Route] CombatActive.** At 0x0067CD83 test for two populated
  nodes instead of counting to the end of the list. This affects the final
  count in SpectatorEvent::IsEventStillActive (0x0067CC60) for all callers.
  The original still checks combat, fleeing and distance, removes members,
  restarts the walk as required and handles the null and inactive paths.
  Compare mode waits until 0x0067CD94 and compares the *actual* unsigned
  count in ECX with the early test of the same list. The event pointer
  is saved at ESP+4 at 0x0067CC65. Both sites follow the pops at 0x0067CD73
  and return AL with the original eight bytes of stack cleanup at 0x0067CD9B.
  Cross-check SpectatorPackage.cpp:92,169–205 and BSSimpleList.inl:132.

**Measured.** The exhaustive [forward oracle](../tests/CombatEventTrialTest.cpp)
and [route tests](../tests/CombatEventsTest.cpp) cover both handle widths,
sparse counts, team conflicts, signed-byte boundaries, exceptional inputs,
unknown getters, overflow and re-entry. In 154501-player, DLL `04c4688e0720b08e`,
the last picture showed 99 targeting the player out of 100 in combat.
Through the last logged step 68,106 duplicates and 15,982 insertions agreed
with the original (head item unchanged for a duplicate, actor and team of
a new head for an insertion). The 1,604 fallbacks went to the original.
All 7,132,028 positive and 118 negative final counts agreed.

**Unverified.** Mods changing a getter internally or after installation,
effects of skipping impure third-party queries, and equivalence of complete
fight histories. The head comparison cannot prove that every other field
is unchanged. No writes in actor packages or event cleanup were moved to
other threads.

## Gold Road comparison

**Measured.** Exclusive [stress procedure](viblivion.md#procedure), Linux,
flat 2560×1440, sound off, full settings for performance, player plugins,
PeriodicAllies=1, detection cache off. Five cumulative waves up to 150
requested bandits. Names omit `combat-road-stress-20261220-`. Classic
scripts completed. The only harness failure was the known missing stand-in
headset metadata with stereo rendering disabled. Flat results only.
Counts are snapshots around +18 seconds. The fights evolve independently.
Use the normal [5,15) s window and the separate exploratory [21,24) s
after the last wave, avoiding the debug display. Times in milliseconds.

| Run | CombatJoin / CombatActive | PC / total | Window | Frames | Mean | p99 | Worst |
|---|---|---|---|---:|---:|---:|---:|
| 154807-player | 0 / 0 | 100 / 103 | standard | 203 | 49.371 | 82.781 | 125.743 |
| 155115-player | 1 / 1 | 100 / 102 | standard | 215 | 46.303 | 67.330 | 71.853 |
| 154807-player | 0 / 0 | 100 / 103 | late | 57 | 52.976 | 64.830 | 64.830 |
| 155115-player | 1 / 1 | 100 / 102 | late | 46 | 64.611 | 97.192 | 97.192 |

**Measured.** Both arms used DLL `04c4688e0720b08e`, with no join timers
or comparison calls. Both new routes installed in 155115-player. The
previous checkpoint was 100/103 in 154807-player and 50/55 in 155115-player.
**Derived.** The 3.068 ms lower mean in the standard window (20.25 to
21.60 frames/s from the means) is descriptive. The late mean went the
other way. Differences in combat history can change event populations.
**Unverified.** Stable frame improvement, individual frame benefit of the
count change and VR performance.

### Alternating team selection

**Read.** The extra timing build checks the saved event pointer instruction at
0x0067CC65 as well. It uses [balanced groups](../tools/viblivion/combat_scene.py)
of four successive steps. One run uses ABBA, the other BAAB. A is the original
0x0064C230 call. B is the routed call including any guarded fallback. Both
use the short count and periodic allies. QPC brackets the entire original or
routed add call including allocation. Both arms include the timing hook
and step logging. Select complete groups only. Slot QPC uses 10 MHz.
The hook is absent from the ordinary live path.

**Measured.** DLL `e478a7c1a7be438c`. Snapshots for 155834-player and
160741-player were 101/104 and 93/101. Left to right is original to routed.

| Run | Window | Steps each | Calls | µs/call | Join ms/step | Mean step ms | Worst ms |
|---|---|---:|---|---|---|---|---|
| 155834-player | standard | 108 | 1,433 → 1,315 | 5.522 → 0.771 | 0.0733 → 0.0094 | 45.320 → 44.975 | 61.957 → 60.861 |
| 155834-player | late | 16 | 511 → 209 | 10.593 → 1.435 | 0.3383 → 0.0187 | 80.800 → 81.133 | 92.047 → 92.913 |
| 160741-player | standard | 126 | 2 → 4 | 2.800 → 0.625 | <0.0001 → <0.0001 | 38.949 → 39.109 | 52.618 → 46.156 |
| 160741-player | late | 34 | 0 → 24 | n/a → 0.458 | 0 → 0.0003 | 40.730 → 40.099 | 52.329 → 46.168 |

**Measured.** The standard and late groups respectively covered 9.752
and 2.591 s in the first run, 9.835 and 2.748 s in the second. In
155834-player, 42 of 54 standard groups had calls in both arms. Cost per
call was lower in 40 of those 42 and in all six eligible late groups.
The busiest standard step had 705 calls on the original side and 135
on the routed side. In 160741-player only one standard group and no
late group had calls on both sides. Across all five standard windows
the first run had 62/66 such groups faster and the second had 1/1.

**Derived.** About 86% less time per attempt in the busy run. The two
arms do not perform identical joins. Entire-step results vary, and the
second run offers very little evidence about repeated membership.
A hundred combatants alone does not reproduce this bottleneck.

## Where overlapping events start

**Read.** Both known creation paths query membership of one actor first.

1. MiddleHighProcess::EnterCombat (0x0064BBC0) queries the target at
   0x0064C14A. For each match, when the target's side flag is set or the
   entrant is the aggressor, it attempts to add the entrant (0x0064C230).
   Otherwise it searches for an event of the entrant and may add the
   target instead. If there is no final selection, 0x0064C280 adds a new
   event seeded by entrant and target.
2. HighProcess::RunDetection (0x006411E0) can consider a combatant from
   the player's list when the disposition exceeds the best seen so far.
   If a combat event lookup for that combatant is empty, the call at
   0x00641447 creates one with the player and that combatant. The player
   can already be in another event.

**Read.** See [the verified call paths](actor-frame-map.md#periodic-ally-checks-2026-12-20),
MiddleHighProcess.cpp:2243–2271, HighProcess.cpp:10752–10801 and
SpectatorPackage.cpp:503,755,767–798 in the fork. The Classic registry
at 0x00B3BDB0 is passed at 0x0064C145 and 0x0064C26C. The event type
is 12 (+0xC, 0x0064C279). A separate [census](../src/engine/diagnostics/CombatOrigins.h)
walks other registered combat events immediately after the second member
of a new event. It records overlaps without running any cleanup query
or retaining an event pointer. It counts target lookup results before
the join loop and distinguishes the player from all other targets.
The native probe reads the same fields after the two insertions in the
source. A seed is a newly created pair. Membership elsewhere refers to
the registry at that moment, including events that may expire later.

**Measured.** Classic 160150-player, 97/101 at the final checkpoint.
All three combat routes off for the separate census. No lost or skipped
samples. In all 1,136 steps reporting a combat query or seed the number
of new combat-entry events equalled the number of empty target searches
in that step. The first- and second-member counts agreed across the run.

| Engine / path | Seeds | First already elsewhere | Second already elsewhere | Both together elsewhere | Player in seed | Player already elsewhere |
|---|---:|---:|---:|---:|---:|---:|
| Classic combat entry | 395 | 345 | 0 | 0 | 1 | 0 |
| Classic detection | 24 | 17 | 0 | 0 | 24 | 17 |
| Native combat entry | 2 | 0 | 0 | 0 | 1 | 0 |
| Native detection | 0 | 0 | 0 | 0 | 0 | 0 |

| Target lookup | Calls | Empty | Multiple | Returned events | Maximum | Player calls | Player hits |
|---|---:|---:|---:|---:|---:|---:|---:|
| Classic whole log | 3,587 | 395 | 1,988 | 66,016 | 124 | 161 | 378 |
| Classic 150 window | 170 | 14 | 60 | 2,426 | 83 | 7 | 8 |
| Native 161109 whole log | 108 | 2 | 0 | 106 | 1 | 102 | 101 |
| Native 150 window | 8 | 0 | 0 | 8 | 1 | 8 | 8 |

**Measured.** Classic recorded 65,854 additions attempted at 0x0064C230
and 22,910 changed head items. The other side of the loop attempted 38
additions. The highest number of events containing one actor in the sampled
snapshots was 124. The largest one-step ally count was 368,587. The
census uses the original periodic code. Do not assign those counts to a
step from the timing runs.

**Measured.** Native 161109 had two creations at these sites, both at
combat entry, no overlapping seed, and no search with multiple results.
The number of empty target searches equalled the number of combat-entry
seeds in each of the 72 steps reporting those searches. A low count of
new seeds alone would not exclude previously loaded events.

**Derived.** The dominant Classic pattern is a fighter already in an
event entering combat with a fresh target. The target search finds no
event, so another one is created. Later searches by target can return many
overlapping records. Only 378 of 66,016 hits were for player targets.
RunDetection also created overlaps directly, but most starts came from
the combat entry path. These counts describe the immediate creation sites.
A detection pass can itself initiate combat entry.
**Unverified.** The original pair alone did not isolate mods. See the
[load order controls](#load-order-versus-engine-changes) below. The data
do not establish that the player triggered every fight or that the active
events were stale.

**Derived.** Do not merge events based on shared actors. Team, aggressor
and spectator state can differ by event. The next safe experiment is to
observe target membership during the mandatory cleanup walk. Reset the
candidate after a removal or restart and compare the complete ordered
result against the original. Fall back on re-entry or changes during a
query. This could remove the second membership walk while retaining event
cleanup. It cannot remove the subsequent need to visit each matching event.

## Load order versus engine changes

**Read.** [The source check](../tools/viblivion/combat_sources.py) at
OBNG `da49e06` compares the two pinned Git trees locally. Run
`python3 tools/viblivion/combat_sources.py` with tes4decomp `56de3ba`
and Linux Viblivion `bb00a7d` available. After line-ending normalization
17 of 18 selected C++ definitions agree exactly. That includes detection,
combat entry, disposition, ally selection, periodic updates, event
registration, membership, activity and removal. SpectatorPackage.h and
both BSSimpleList files also match. In Actor::IsFleeing (0x005E6CD0,
Actor.cpp:8241) Viblivion `82aadbe` guards deletion of the player's AI
package by its existence and dynamically created flag. Both versions clear
the pointer and return false on that branch. No change to event grouping
was found in this comparison. **Unverified.** Equivalence of the whole
game, generated machine code, timing and other call paths.

**Measured.** Gold Road stress as above. Classic ran with the original
event code, no SteamVR and the same 30 DLL names reporting successful
loads in obse.log. "Official" refers to [the 11 data files](../tools/viblivion/official-plugins.txt).
Player is the 46-file list. The corresponding
[Classic controls](../tools/viblivion/combat-options.sh) change only slot
settings. Excluding Walkers also disables Rise, Replace, Horde, Guards and
Safeguard in its INI. The five spawn waves request the same BanditMeleeMale4B
(00069AD1). A scan of the active data files found only Oblivion.esm
defining this NPC and BanditFaction (000177E3). This does not exclude
changes by scripts or other records.

**Measured.** Classic runs in the table used script SHA-256 prefix
`f7d910862872ca1d`, OBVR.dll `8bc039e9cb9f4050`, exclusive, same save.
Each completed with only the flat-mode headset metadata failure described
above. OBNG.dll
`e478a7c1a7be438c` and INI `0edf57f4dca2a0f6` for the first three Classic
runs. Native used the official list without xOBSE and with RHI workers off.
Counts cover the entire log. The PC/total column is the last Classic
picture or the range in the last native measurement window. Entry and
detection count newly created events over time. Multi counts target
queries returning more than one event. Peak is ally checks in one step.

| Configuration and run | PC/total | Entry | Detection | Multi | Hits | Max hits per lookup | Peak |
|---|---:|---:|---:|---:|---:|---:|---:|
| Native official 161109 | 92–100/94–100 | 2 | 0 | 0 | 106 | 1 | — |
| Classic official 162555 | 99/102 | 3 | 0 | 2 | 113 | 2 | 1,545 |
| Classic player 160150-player | 97/101 | 395 | 24 | 1,988 | 66,016 | 124 | 368,587 |
| Player minus Walkers 162856-no-walkers | 145/154 | 214 | 17 | 1,622 | 72,401 | 151 | 401,368 |
| Player minus Walkers 163329-no-walkers | 100/101 | 142 | 6 | 1,118 | 78,313 | 100 | 438,316 |
| Player minus Maskar 165243-no-moo | 66/66 | 5 | 1 | 241 | 634 | 2 | 2,973 |
| Official plus Maskar 165601-moo | 150/152 | 25 | 4 | 1,916 | 17,856 | 14 | 39,014 |
| Classic player 170249-player | 102/110 | 53 | 5 | 935 | 7,389 | 26 | 30,946 |

**Measured.** From 163329 onward the actor trace used OBNG.dll
`b152a77225914a06` with INI `438943677c143287`. Same compiled .text as
`da49e06` after moving the Classic adapter to the plugin, SHA-256 prefix
`f94cf52aa36a95a1`. Set [Probe] CombatAllies=1 and CombatActors=1, with
PeriodicAllies, CombatActive and CombatJoin off. The optional trace logs
reference and base form IDs only at event creation. Use it for counts,
not frame timing. The [reader](../tools/viblivion/combat_actors.py)
at `dd9b74a` checks both creation and overlap totals against the census.
Plugin slots come from the same run's OblivionWalkers.log. Do not assign
a dynamic base (FF) to a plugin on the basis of its ID.

**Measured.** 163329-no-walkers had 129 overlapping entrants out of 142.
Two references alone accounted for 116 entries (81.7%). FF000B41
(base FF000B40) entered against 66 different bandits and FF000B29
(base FF000B28) against 50. Both were already in another event on
every one of those calls. These target sets may overlap. The last wave
accounted for 101 of 142 entries and 75,658 of 78,313 lookup hits.
All 493 reporting steps had as many combat-entry seeds as empty target
queries. No lost or skipped counts. Only 11 seeds had a base in Maskar's
slot 24 on at least one side. One pair before the first wave was a thug
(2470983F) and Imperial Legion recruit (24461B70). The Myconid (244E027B)
also fought the requested bandits. **Unverified.** Who constructed
the two dynamic bases, and the identities in the earlier untraced runs.

**Measured.** In 165243-no-moo only Maskar's ESP was excluded. Walkers
remained active at slot 2B. Three of five starts involved Walkers and a
bandit bowman (0003DC47). In 165601-moo, only Maskar's ESP was added to
the official list. Eighteen of 25 starts involved its base forms in
slot 0B. One thug (FF000B4E, base 0B70984E) entered seven times against
seven different targets. An Imperial Legion recruit (0B461B74, base
0B461B6C) entered against three different requested bandits, already
in another event each time. The earlier attempt 164307-moo lost its
runner to SIGTERM in the last wave. It is excluded from all comparisons.

**Measured.** In 170249-player the same actor trace and INI as 165243
were used, with Maskar back in the list. Of the 53 combat-entry seeds,
46 had an entrant already elsewhere. Two dynamic references started 37
events. FF000B3D entered against 25 distinct requested bandits and
FF000B37 against 11 distinct requested bandits and one Maskar NPC.
Four seeds had a Walkers base on one side and four had a Maskar base,
including one shared pair. The earlier untraced 395 is a single
observation. Its first wave alone produced 74 new entries versus two in
the repeat. The 170249 harness also copied an unrelated analysis crop
from /tmp as a headset dump. Only the script's check images were used.

**Read.** Local Maskar's Oblivion Overhaul.esp `705bff0d1c2405bb`,
embedded script sources. MOOScript (01000ED4, lines 3063–3065) can call
MOOUpdateAttackersFunctionScript (011FDF63, lines 49–96). This scans
nearby references and can explicitly order an eligible ally to fight
the target, subject to disposition, distance, confidence and other
checks. **Unverified.** How often this branch ran. Presence of an
actor from a mod does not identify which script initiated combat.

### Same number of actors in the event registry

**Read.** [AllyProbe.cpp](../plugin/src/AllyProbe.cpp) takes a registry
snapshot before the first periodic collection in a step and keeps the
snapshot belonging to the largest ally check count in each reporting
interval. [AllyCensus.h](../src/engine/diagnostics/AllyCensus.h) counts
distinct actors across events and repeated memberships within each event.
This population differs from the actors currently fighting on screen.

**Measured.** All retained snapshots with exactly 150 distinct actors in
160150-player and 165243-no-moo. Every event in these snapshots was a
combat event. No duplicates within a single event. The repeated checks
are during team collection, not counts of extra actors.

| Classic run | Events | Memberships | Collections | Ally checks | Repeated checks |
|---|---:|---:|---:|---:|---:|
| Player 160150 | 124 | 12,472 | 44 | 355,520 | 349,714 |
| Player 160150 | 124 | 12,842 | 44 | 365,112 | 359,226 |
| Minus Maskar 165243 | 2 | 270 | 13 | 2,973 | 1,062 |

**Derived.** Roughly 83–86 memberships per actor versus 1.8, and about
8,080–8,298 checks per collection versus 229. Overlapping events amplify
the work even at equal registry populations. These are selected busy
steps, not average frames or speedups. The encounter, the number of
collections and the actor trace setting differed.

**Derived.** The modded encounters are sufficient to produce the large
difference on Classic. No Viblivion optimization is required to explain
the low count with official data. Maskar is the strongest lead in these
controls. Adding it to the official files increased overlapping events,
and omitting it from the player list left a maximum of two hits per
lookup. Walkers was absent in two high-overlap runs. The evidence supports
optimizing repeated membership and team searches without changing who
fights whom. **Unverified.** A particular script as the cause, any fixed
multiplier from one mod, or how the native engine would handle the same
modded encounters. To identify the dynamic actors, correlate their
creation with the original spawn request before the base is cloned.

## Native skeleton dependencies

**Read.** In the pinned Linux fork, Animation::UpdateSceneGraphNoController
(Classic reference 0x00471F20, TESShared/Animation.cpp:1879) temporarily
detaches controllers at the animation and accumulation roots. It requests
an update with controller evaluation enabled and then restores both.
Descendant controllers and property controllers still run
(NiAVObject.inl:340). The following files are under Gamebryo2.0/CORELIBS/NiMain.

- NiNode::UpdateDownwardPass (0x0070A0D0, NiNode.cpp:316) updates the
  parent first and merges child bounds in child order on the way back.
  NiAVObject::UpdateWorldData (0x0070C120, Win32/NiAVObject_Win32.cpp:10)
  reads the parent's world transform, writes the child's and can invoke
  a collision object.
- NiGeometry::UpdateWorldBound (0x00722AA0, NiGeometry.cpp:281) can call
  NiSkinInstance::UpdateModelBound (0x0072BB30, NiSkinInstance.cpp:29).
  This reads multiple bones and the root parent, merging in bone order.
  A sibling subtree can still need poses that another job would change.
- NiAVObject::Update (0x00707370, NiAVObject.cpp:531) follows the downward
  pass with a parent update. NiNode::UpdateUpwardPass (0x00709EC0,
  NiNode.cpp:448) rewrites ancestor bounds all the way up the tree.

**Measured.** Native 161109, inline RHI submission, official plugins.
[Probe](../tools/viblivion/CombatScene.h) `4fca3a34e74c224e`. A sample
covers one main-thread interval between ProfMark(0) calls. The root timer
starts after both roots pass the null check. The model-bound timer covers
NiSkinInstance::UpdateModelBound only, including its reads and ordered
merge. Both include probe overhead. Do not sum those nested times.
Counts of controllers and collision objects refer to their presence
on entry to the base world transform function. The ancestor counter
records revisits of an address by another root update within the same
sample. It cannot identify distinct actors or concurrent access.

**Measured.** Discarded 160455 (`1d8f26c8a2759a30`). A 1,024-slot table
overflowed in 2,706 steps. The largest observed upward visit count in
a step was 11,208. [SceneVisits](../src/engine/diagnostics/SceneVisits.h)
now uses 32,768 slots with generation tags. The report still rejects
any overflow, nesting, or missing coverage. [Tests](../tests/SceneVisitsTest.cpp)
exercise saturation, rollover and 11,208 distinct 64-bit addresses.

**Measured.** In 161109 all five windows passed coverage and loss checks.
In the last, 92–100 actors targeted the player and 94–100 were fighting.
Mean frame time 15.439 ms, worst 29.683 ms. Main thread means per step:

| Counter | 10 requested (2,093 steps) | 150 requested (648 steps) |
|---|---:|---:|
| Skeleton updates | 24.78 | 164.91 |
| Total time in updates, ms | 0.311 | 3.328 |
| Base transform visits | 5,598 | 51,939 |
| Visits with object controller | 3,900 | 38,830 |
| Visits with collision object | 450 | 3,047 |
| Root updates with collision present | 23.78 | 163.91 |
| Root updates with controller present | 24.78 | 164.91 |
| Upward visits | 916 | 10,295 |
| Upward visits following another root | 95 | 802 |
| Skin model bounds | 179 | 1,421 |
| Bone inputs to those bounds | 2,279 | 16,742 |
| Model-bound time, ms | 0.037 | 0.265 |

**Derived.** Do not run entire root updates on separate threads. They
can share writable ancestors, call controllers and enter collision code.
Retain traversal, callbacks and upward propagation on the game thread.
An observed repeated address is a dependency candidate, not proof of a
race. The probe measures only the main thread.

A small isolated job worth testing is the math of model bounds on
already posed skinned meshes. Copy the ordered bone transforms, bind
bounds and root-parent transform into preallocated storage at a proven
read point. Keep references, invalidation and ordered publication on
the game thread. A job must still merge in bone order. Skip the worker
path when a consumer needs a result before a batch can complete or
a pose changes during collection. Test each result bit for bit before
timing synchronous and worker paths with identical inputs.
**Unverified.** Whether enough independent work exists before a consumer,
the cost of gathering and waiting, and any speedup. The measured model
bound time is an upper bound on the direct saving from that function
in this instrumented run, even before additional costs.

## Reproduction

Use the [Gold Road procedure and controls](viblivion.md#procedure).
For each Classic arm copy a build and player preset into a separate
directory as OBNG.dll and OBNG.ini. Keep PeriodicAllies=1, except for
the census. The 0/0, 1/1 and 2/2 runs change CombatJoin and CombatActive
in [Route]. In the timing experiment set both to 1 and add [Probe]
CombatJoinTiming=1 (ABBA) or 2 (BAAB). In the census set all three routes
to 0, disable timing and set [Probe] CombatAllies=1. Keep the two
experiments separate. The native builder instruments hash-checked
translation units in memory, using the existing Linux build.

```sh
tools/build-plugin.sh --no-deploy
COMBAT_PLUGIN_DIR="$stage" tools/viblivion/combat-run.sh classic-player stress
python3 -B tools/viblivion/combat_probe.py --scene
COMBAT_RHI_WORKERS=0 VIBLIVION_EXE="$PWD/artifacts/combat/OblivionScene" \
    tools/viblivion/combat-run.sh native stress
python3 -B tools/viblivion/combat_report.py "$capture" stress
python3 -B tools/viblivion/combat_scene.py "$capture"
```

The last command reads timing, census or native scene data. For pure
Classic runs use the frame report, check the DLL and INI hashes, and
verify the CombatEvents installation line in the enabled arm.
In compare mode sum CombatCompare lines and reject any nonzero wrong or
mismatch counter. Check the last screenshot manually, as for all Classic runs.
