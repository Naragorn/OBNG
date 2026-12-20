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
checks. **Unverified.** How often this branch ran in those controls.
See [the follow-up trace](#script-and-actor-attribution) for actual
command invocations. Presence of an actor from a mod does not identify
which script initiated combat.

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

## Script and actor attribution

**Read.** OBNG `09641ad`, [Classic tracer](../plugin/src/CombatTrace.cpp)
and [log reader](../tools/viblivion/combat_scripts.py). In a test copy of
the earlier actor INI enable [Probe] CombatAllies, CombatActors and
CombatScripts together. Leave ScriptRuns and the combat routes off.
The diagnostic records form IDs, with a bounded name for dynamic actor
bases. Read the editor IDs from the local Maskar ESP with the same
load slot as the run. This trace is unsuitable for timing.

- **Read.** Slot disassembly and TESScriptFunctions.cpp:9115,9799.
  Command records at 0x00B0CC30/0x00B0CE88 point at StartCombat
  (0x00514660) and PlaceAtMe (0x00514B50). See TESScript.h:121 for the
  eight arguments and TESScript.cpp:307 for the returned ID. The latter
  identifies only the final placed reference of a batch. Keep the command's
  explicit script separate from the enclosing ScriptRunner::Run (0x00517330).
- **Read.** TESNPC::Copy (0x00521ED0, TESNPC.cpp:1003) and TESCreature::Copy
  (0x0051D0D0, TESCreature.cpp:762) use the same virtual slot at
  0x00A53E88/0x00A53300. A copy with zero destination ID cannot be joined
  to a later base by form ID. The TESFullName component at +0xA0 is read
  at 0x00521F31. Its string field at +4 also follows the layout used
  in OblivionWalkers Replace.cpp.
- **Derived.** A recorded placement links a returned reference to a command
  invocation. A copy links a destination base to the source of a copy.
  A synchronous StartCombat enclosing a new pair is distinct from a prior
  order, an AI reaction or an unrelated script running in the same frame.
  No enclosing command does not exclude deferred script influence.

**Read.** Local MOO ESP `705bff0d1c2405bb`, embedded script IDs given
below in file space (01 = Maskar). MOOAIAdventurerFunctionScript
(0148DBD3:13–17,44) and MOOAIAdventurerNewFunctionScript (0148DBD5:10)
lead to MOOGetAdventurerFunctionScript (0148D4F8:89–119). It clones a
template, gives it a name and a level, requests placement, then assigns
factions and equipment. MOOPlaceWantedNpcFunctionScript (012433EE:32–36)
is a shared helper. MOOGetWantedNpcFunctionScript (0123281B:74–83)
also uses it. The name of the helper or of a template alone cannot tell
these two populations apart. The local INI sets ini_adventurer_max to 10.

**Measured.** Exclusive 172023-moo, same flat stress script, official
files plus Maskar (slot 0B). Diagnostic DLL `3128b0ce8ed764d3`, INI
`14dbdbf45a846184`. Ten copies came from the adventurer script and
six from the wanted NPC script. There were 70 combat-entry seeds,
58 overlapping entrants, and seven separate detection seeds.
The following three entrants were already in another event on every
one of their 27 entries. Each joined against different requested
bandit references. The traced placement and copy IDs match in this run.

| Adventurer | Reference | Dynamic base | Base copied | Entries | StartCombat order for the reference |
|---|---|---|---|---:|---|
| Saheh Ahir | FF000B44 | FF000B43 | 0B241829, KhajiitFemale10 | 20 | SwitchTarget after all 20 |
| Riagan Ivysky | FF000B38 | FF000B37 | 0B241802, BosmerMale01 | 6 | UpdateAttackers before the first |
| Thraccenia Cedus | FF000B4A | FF000B49 | 0B232118, ImperialFemale01 | 1 | UpdateAttackers twice before, AtCloneForm after |

**Measured.** The summoned Headless Zombie (FF001354, base 0B10B95A)
also started seven entries against seven bandits. The vanilla NPC
Renee Geonette (0001DA8D) started four. The probe saw 165 StartCombat
commands across 151 distinct callers. Of these commands 154 came from
MOOUpdateAttackersFunctionScript (011FDF63:76), ten from
MOOOnHitByCreatureSwitchTargetFunctionScript (0131443D:19) and one
from MOOOnHitByCreatureAtCloneFormFunctionScript (01546650:24–45).
All 70 combat seeds occurred outside the traced script and command
scopes. **Derived.** These scripts order combat and change targets.
There is no one-to-one relationship between their command count and
the number of new events. The highest-count adventurer had no such
command before her entries. **Unverified.** Which deferred reactions
resulted from an earlier order and the names of actors in older runs.

**Measured.** The [reader](../tools/viblivion/combat_scripts.py) at
`8cd67f6` requires the placement script on the reference and the cloner on
its base in the same slot for a dynamic role. Of the 70 pairs, 63 had at
least one Maskar base or a confirmed Maskar clone and 38 included a
confirmed adventurer on either side. The final counter was 150/158.
The largest sampled step had 220,237 ally checks, with 161 actors across
53 combat events in the associated registry snapshot.

### Player load order and Walkers

**Measured.** Exclusive 175007-player, same diagnostic build, INI and
script as 172023-moo. Slot 24 for Maskar and 2C for Walkers, final
counter 97/106. There were 171 combat-entry seeds (146 already in another
event) and ten separate detection seeds. Of the 171, 101 involved Maskar,
39 involved confirmed adventurers and 65 paired Maskar or a confirmed
adventurer with a Walker. Those categories overlap. Eleven copies came
from the adventurer script and five from the wanted NPC script. None of
the combat seeds involved a confirmed wanted NPC. The peak step had
114,914 ally checks with 163 actors and 5,078 memberships in 40 events.
See [the reader](../tools/viblivion/combat_scripts.py) at `f2b2920`.
Use the Classic run subdirectory and the local Maskar ESP as arguments.

**Measured.** The top four entrants accounted for 120/171 seeds. The
targets of each of the four were distinct within that entrant's rows.

| Entrant | Reference and base | Target | Entries | Already elsewhere | StartCombat on the entrant |
|---|---|---|---:|---:|---|
| WalkersZombie9 | FF000CCD, 2C000912 | Requested bandits | 46 | 46 | One dynamic command before |
| Thug, MOOEasyBanditMeleeFemale03 | FF000B69, 2462C7B4 | Walkers | 31 | 30 | SwitchTarget after all 31 |
| Ak'kir Hammuspoor, adventurer | FF000B42, FF000B41 copied from 2424182E | Requested bandits | 29 | 29 | UpdateAttackers once before |
| MOOSpriggan | FF000B63, 240989BE | Walkers | 14 | 13 | All five SwitchTarget commands after |

**Measured.** There were 299 StartCombat invocations across 213 callers.
219 came from MOOUpdateAttackersFunctionScript (241FDF63), 15 from
MOOOnHitByCreatureSwitchTargetFunctionScript (2431443D) and 65 from
dynamic scripts. In 163 of 171 entries no script or command was on the
traced stack. Seven entries were inside a dynamic command and one was
inside UpdateAttackers with caller and entrant FF000B65 (WalkersZombie4,
2C000804) against FF000B76 (MOOPandaRed, 24413CFE). The command scope
also records the enclosing script. The other seven commands had Walkers
as entrants too. A dynamic script ID alone does not identify its author.

**Derived.** The main cost amplifier varies by encounter. The full list
produced repeated entry against Walkers as well as against the requested
bandits. Maskar also reproduced overlap without Walkers. The placement
and copy traces identify generated adventurers in both scenes, even
though the underlying templates have “Wanted” in their names. An order
issued after a series cannot have started that series. **Unverified.**
Whether any earlier StartCombat led to later AI reactions, the impact
of suppressing a script, and how often the sampled actors occur in play.
The traces left Maskar's scripts, spawn limits and AI rules unchanged.

## Combined active and target lookup

**Read.** Class A, OBNG `09641ad`. [The shared search](../src/engine/world/CombatLookup.h)
answers active and target membership in one complete event walk. It accepts
only a combat event with a fighting first member, at least two members and
no reason for cleanup. A bounded direct-mapped table remembers only successful
actor checks for this query. It checks full-width identities. A collision
replaces an entry. Any original visit invalidates the table before the game
can remove a member, restart or handle a flee. A nested query disables the
rest of the outer shortcut. No pointers are reused on a later query.

**Read.** [Classic](../plugin/src/CombatLookup.cpp) intercepts
0x0067CFC7 in 0x0067CF50. The actor is at ESP+0x1C. A proven hit resumes
at 0x0067D01C for the existing AddHead, a proven miss at 0x0067D026.
Other events call the original 0x0067CC60 and resume at 0x0067CFCC,
including removals. See SpectatorPackage.cpp:169–205,767–798.

- **Read.** 0x005E6110 (Actor.cpp:1324) tests current package types
  12 and 13 when the sitting check is off. Restrict its horse getter
  to 0x0060E350 or 0x006F7070 (Character.cpp:332, Actor.h:1470).
  The ordinary actor tables 0x00A6E074, 0x00A6FC9C and 0x00A710F4
  supply independent dispatch evidence at +0x198, +0x334 and +0x380.
- **Read.** 0x005E33B0 (Actor.cpp:1172) checks life states 1, 2 and
  6 at +0xB0. Flags 0x20 and 0x800 at +8 are tested at 0x0067CD07.
  0x005E6CD0 uses the getter at process slot +0x184. Only 0x0064B040
  (MiddleHighProcess.cpp:562) qualifies for the Classic shortcut. It
  chooses +0xC0 before +8. A running package of type 16 keeps all
  original flee effects, including the player branch.
- **Read.** [The x64 adapter](../tools/viblivion/NativeCombatLookup.h)
  uses native accessors with the same fallback and table. Build against
  the pinned fork with `python3 -B tools/viblivion/combat_probe.py --lookup`.
  Only the local test executable changes. Use [Route] CombatLookup or
  [General] iCombatLookup. Modes 0/1/2 select original/live/compare,
  modes 3/4 alternate by step in ABBA/BAAB order. Compare mode always
  uses the original and checks each predicted active outcome and the
  target's membership in the resulting list. A probe that never took
  the shortcut cannot pass [the report](../tools/viblivion/combat_lookup.py).

### Differential runs and timing method

**Measured.** Exclusive Gold Road stress procedure above, same five-wave
plan up to 150 requested bandits. Classic used the player list with
PeriodicAllies, CombatJoin and CombatActive live for both arms. OBNG DLL
`dae9321cb8d40b45` at `09641ad`, compare INI `bd80ddb85e5cb465`.
Native used Linux Viblivion `bb00a7d` with the lookup adapter only,
binary `a7ea19dcb8849da1`, official data, no xOBSE and RHI workers off.
Both used flat 2560×1440, sound off and no SteamVR. All retained Classic
runs in these two sections completed the script with the same missing
stand-in headset metadata failure. No VR performance was tested.

| Compare run | PC/total | Steps | Combat queries | Combat event visits | Predicted hits | Predicted misses | Differences |
|---|---|---:|---:|---:|---:|---:|---:|
| 172534-player | 97/97 | 23,358 | 19,336 | 186,466 | 118,093 | 43,675 | 0 |
| 173620 native | 102–113/105–116 | 24,130 | 14,272 | 15,817 | 14,122 | 1,172 | 0 |

**Derived.** The 161,768 Classic and 15,294 native comparisons are
per-event decisions. Fallback visits do not count as comparisons.
**Unverified.** Entire fight histories, changed virtual methods after
installation and effects of other plugins inside the skipped getters.

**Read.** Timing runs use the same test executables as above. Classic INI
prefixes `1f23c57e902b7764` (ABBA) and `f53f1755cc8b35f4` (BAAB).
A uses the existing search and B the combined search including fallbacks.
Both pay for the same instrumentation. Query time brackets the entire
type 12 request including result allocation. The visits column counts
type 12 events seen on the outer walk, which may also be visited by
other request types. [The reader](../tools/viblivion/combat_lookup.py)
at `f2b2920` keeps complete four-step groups within [5,15) seconds after
the last wave and separately [21,24). Lower counts groups with less
time per query in B out of groups with queries in both arms. The arms
observe successive steps in the same fight, with different query counts
and potentially different lists. Full step times include unrelated work.
The timing build does not measure overhead against an unhooked binary.

### Native lookup

**Measured.** 174832 ABBA and 175602 BAAB. Final measurement windows
showed 106–119/106–124 and 104–120/104–124 respectively. Each cell with
an arrow goes from existing to combined. Times are per query or per step.

| Run | Window | Coverage | Steps each | Queries | Visits | µs/query | Lower |
|---|---|---:|---:|---|---|---|---:|
| 174832 | standard | 98.6% | 212 | 996 → 1,138 | 1,828 → 2,087 | 3.525 → 2.914 | 78/106 |
| 175602 | standard | 98.9% | 212 | 1,010 → 1,100 | 2,014 → 2,189 | 3.561 → 2.949 | 84/106 |
| 174832 | late | 98.0% | 66 | 253 → 224 | 253 → 224 | 3.532 → 3.177 | 25/33 |
| 175602 | late | 97.4% | 68 | 200 → 214 | 400 → 428 | 4.362 → 4.719 | 10/34 |

| Run | Window | Mean lookup ms | Worst lookup ms | Mean step ms | Worst step ms |
|---|---|---|---|---|---|
| 174832 | standard | 0.01656 → 0.01564 | 0.14009 → 0.12275 | 23.208 → 23.320 | 32.768 → 34.623 |
| 175602 | standard | 0.01697 → 0.01530 | 0.16771 → 0.11214 | 23.381 → 23.272 | 34.719 → 32.342 |
| 174832 | late | 0.01354 → 0.01078 | 0.03462 → 0.02105 | 22.249 → 22.280 | 27.277 → 25.882 |
| 175602 | late | 0.01283 → 0.01485 | 0.02729 → 0.03499 | 21.343 → 21.618 | 28.700 → 31.153 |

**Derived.** Pooled standard windows, 3.543 → 2.931 µs/query (17.3%
less), 162/212 groups lower. The mean per-step lookup difference was
only 0.00129 ms. Full steps averaged 23.295 → 23.296 ms with opposite
directions in the two runs. **Measured.** B used the shortcut on
2,062/2,087 and 2,121/2,189 standard visits but 224/224 and 0/428 late.
**Derived.** When every event falls back the checks add work. Keep
the native experiment optional. **Unverified.** Gains in native play
with Maskar or a stable improvement to total frame time.

### Classic lookup

**Measured.** The 180229-player BAAB run had 96/116 actors at the last
checkpoint. During the standard window the prior wave (100 requested)
had 602 → 591 combat event visits and cost 0.00359 → 0.00365 ms/step
for lookup. At 150 requested, control and optimized each encountered
about 128 event visits per combat query on average. See below for the
actual visit totals. The 175926-player attempt ended with signal 15
while waiting for a slot. It contributed no data.

**Measured.** The 180350-player ABBA repeat reached 99/105. The
five retained Classic runs used the same stress script hash, OBVR.dll
and set of 30 successfully loaded DLL names as the prior controls.
The timing arms stayed in their respective run. Neither used the
script trace.

| Run | Window | Coverage | Steps each | Queries | Visits | µs/query | Lower |
|---|---|---:|---:|---|---|---|---:|
| 180229 | standard | 95.5% | 64 | 13,392 → 15,524 | 1,712,597 → 1,985,952 | 119.267 → 66.227 | 32/32 |
| 180350 | standard | 98.6% | 92 | 571 → 727 | 16,875 → 22,543 | 5.454 → 3.576 | 30/46 |
| 180229 | late | 81.3% | 10 | 2,066 → 2,072 | 270,646 → 271,432 | 265.796 → 268.259 | 3/5 |
| 180350 | late | 91.3% | 30 | 159 → 193 | 6,814 → 8,313 | 7.965 → 6.357 | 14/15 |

| Run | Window | Mean lookup ms | Worst lookup ms | Mean step ms | Worst step ms |
|---|---|---|---|---|---|
| 180229 | standard | 24.95669 → 16.06428 | 143.6072 → 74.0398 | 75.629 → 73.556 | 204.387 → 415.175 |
| 180350 | standard | 0.03385 → 0.02825 | 0.3090 → 0.3301 | 53.444 → 53.677 | 76.418 → 75.282 |
| 180229 | late | 54.91350 → 55.58324 | 112.8978 → 111.1207 | 123.724 → 120.040 | 186.427 → 188.642 |
| 180350 | late | 0.04221 → 0.04090 | 0.0786 → 0.0917 | 45.398 → 45.945 | 54.606 → 56.999 |

**Measured.** In 180229-player the optimized arm handled
1,978,879/1,985,952 visits directly in the standard window but only
2,072/271,432 late. For each second from +17 through +24, the shortcut
handled about one in 131 visits. The late window covers only 2.44 s
in complete groups.
The longest standard step, serial 23451, took 415.175 ms and included
551 timed queries, 71,079 visits and 70.689 ms in lookup. MangoHud
also recorded a 415.042 ms frame (mean 73.903 ms over all 134 standard
frames, both arms together). The worst control step, serial 23453,
took 204.387 ms and included 143.607 ms in lookup.

**Derived.** The heavy standard window averaged 44.5% less time per
query in B. Even with 15.9% more requests in B, measured search time
per step was 8.892 ms lower. Full steps averaged 2.072 ms less. Of the
415 ms outlier, about 344 ms lay outside the query timer.
**Unverified.** The cause of the outlier, the exact fallback condition
and the benefit in an uninstrumented fight. No individual check should
be relaxed on these results. Count rejection reasons for the first
member and later members separately before changing the guards.

**Measured.** The repeat handled 22,421/22,543 standard visits and
7,913/8,313 late. **Derived.** With similar combatant counts the two
standard windows differed by a factor of about 94 in total event visits.
The repeat saved 34.4% per query and just 0.0056 ms of lookup time per
step. The mean step was 0.233 ms longer. The first run's late loss of
coverage did not recur. Neither run establishes a stable FPS gain.

**Read.** Both project presets now select [Route] CombatLookup=1 after
the class A comparisons. Set it to 0 for the prior search. The release
check rejects modes 2–4. The installed games and native checkout were
left alone.

## Fallbacks and long steps

**Read.** OBNG `6880aa4`, [guard counters](../src/engine/world/CombatFallback.h)
and [reader](../tools/viblivion/combat_fallback.py). Mode 5 keeps the
live guarded walk, records the first guard to fail per outer type 12
event visit and reports counts once per step. Check that hits, misses
and rejections sum to visits on every step. Head counts the blocking
actor equal to the first actor. For each reason the tracer records the
first blocking form in a step and the count matching that form. Sums by
ID are lower bounds if several forms failed in that step. A visit can
repeat many times in one frame.

**Measured.** Exclusive Gold Road flat stress, same settings and script
as 180229, full resolution because these runs measure times. Classic
DLL `e7c0f33dce9fbc6b`, INI `5bc06b118424c4d6`, 30 timed functions,
same 30 loaded DLL names, same OBVR.dll, all three previous routes on.
Linux Viblivion `bb00a7d`, test binary `da24581f7827d0ba`, official
files only, RHI workers off. Counts cover each complete log, including
the additional combat time between script completion and shutdown.
PC/total has the same meaning as above. Classic retained the flat
headset metadata warning. No SteamVR claims.

| Run | PC/total | Visits | Rejected | Flight | First actor out of combat | Dead | Other |
|---|---|---:|---:|---:|---:|---:|---:|
| 190331-player | 100/106 | 1,648,355 | 352,135 | 349,321 | 2,249 | 548 | 17 |
| 190527-no-walkers | 100/106 | 1,873,309 | 701,533 | 696,835 | 4,416 | 261 | 21 |
| 190335 native | 108–132/108–148 | 22,263 | 2,509 | 484 | 2,022 | 3 | 0 |

**Measured.** In 190331-player, step 24573 used the shortcut on 39,295
of 39,295 visits. Step 24574 (about +33.45 s from wave150) fell back on
1,430 of 1,450, all for flight of Renee Geonette (0001DA8D). From there
to the end, 343,771 of 349,854 visits failed for this actor alone.
Only 116,993 of those failures were at the head. Another three failed
for death. The actor also accounted for at least 420,484 flight failures
without Walkers and all 484 in native. In 190527-no-walkers the second
[+30,+31) recorded 78,644 rejections in 78,944 visits, including 78,625
for flight. Both intervals were after the default script's +24 s finish.

**Derived.** A single fleeing NPC shared by most events can switch off
the shortcut almost everywhere at once. The repeated checks need not
mean many actors fled. Native had more non-fighting heads, mostly
FF00080B (at least 1,970). **Unverified.** Which guard fired in the
older 180229 capture. That build logged no reason or form.

### Accounting for the 415 ms step

**Measured.** In 180229-player serial 23451 the residual was 344.486 ms
(415.175 minus 70.689). In the ten adjacent steps on either side excluding
the spike the median residual was 55.075 ms and maximum 80.468 ms. Four
steps later serial 23455 saw 548 queries and 70,692 visits, very close
to the spike's 551 and 71,079, but lasted 154.441 ms with 73.973 ms
inside lookup. **Derived.** The spike's search volume alone is insufficient
to explain its length. It preceded the sustained loss of coverage at +17 s.
**Unverified.** Attribution of those exact 344 ms. The old capture did
not time individual functions or sample the stack.

**Read.** For the new runs, [Timed] SpikeName=step, SpikeScope=step,
SpikeMs=4, SpikeLines=1000. Match the timestamp in each Scoped line,
not its log position, to the interval between consecutive lookup steps.
The line is written on the next entry. Require one sample per selected
step and exact partition of the enclosing clock ticks, subtracting
instrumented children. Time inside an uninstrumented child remains in
its nearest timed parent. Native uses the phase end time in FPSPhases.csv.
The separate lookup timer overlaps these categories. Never add it to
them. Main::Swap (0x0040D4D0) includes rendering and presentation and
is not a GPU-only timer. High is the remainder of ProcessLists::UpdateHighList
(0x00677EC0). Skeleton is Animation::UpdateSceneGraphNoController
(0x00471F20). Join is SpectatorEvent::AddActorToEvent (0x0067CDB0).

**Measured.** Standard [5,15) after wave150, complete steps in ms.
Classic numbers include timing overhead. Native AI includes work outside
the specific Classic timers.

| Run | Steps | Mean step | Mean lookup | Largest exclusive means |
|---|---:|---:|---:|---|
| 190331-player | 209 | 47.759 | 0.252 | Swap 21.564, high 9.144, skeleton 6.872 |
| 190527-no-walkers | 163 | 60.961 | 0.407 | Swap 29.220, high 10.883, skeleton 8.098 |
| 190335 native | 307 | 32.436 | 0.027 | AI 18.764, render 12.311, animation 1.202 |

**Measured.** In 190527-no-walkers the three largest steps after wave150
were 285.103, 189.928 and 176.690 ms. Join alone accounted for 169.484,
103.379 and 93.739 ms respectively. In the first (serial 24410) there
were 7,077 add attempts, 53.047 ms in Swap and 15.833 ms in lookup
(239 queries, only 41 rejected visits out of 29,397). The worst step
in 190331-player after wave150 was 114.483 ms. The largest residual
there was 102.652 ms, including 46.336 ms in Swap, 16.723 ms in high,
11.041 ms in skeleton and 9.274 ms in ScriptRunner::Run (0x00517330).
**Derived.** Expensive team selection and a falling lookup hit rate can
occur independently. Optimizing lookup cannot remove a join spike.

### When a fleeing actor is safe to inspect

**Read.** OBNG `ea24c9b`, class A experiment in both ports. The stock
test at 0x0067CC8A–0x0067CCA9 can find the first fighter *after* the
head. At 0x0067CCC5–0x0067CCC8, a zero success flag at +0x50 skips
pursuer and distance work for a fleeing NPC. See SpectatorPackage.cpp,
FleePackage.h:95 and FleePackage.cpp:93–117. The game can remove a
pursuer in FleePackage::GetClosesActor (0x00628140). Keep the original
for completed flight and the player's flight (Actor::IsFleeing,
0x005E6CD0), uncertain dispatch, death, no known fighter or fewer than
two members. A fallback invalidates the query cache. No changes to
combat state, flight, event lifetime or tick scheduling.

**Read.** Mode 6 checks the expanded decision against the engine
and continues with the engine result. No lookup timing in this mode.
Modes 7/8 interleave the existing guard (A) with the expanded one (B),
ABBA/BAAB. Both paths count reasons. COMBAT_LONG=1 extends stress
from 144 to 184 seconds to sample late changes. This is diagnostic
code. Normal mode 1 continues to use the previous guard.

**Measured.** Exclusive long runs, same settings as mode 5. Whole
capture, zero observed activity or membership differences on accepted
visits. Columns for later fighter and pending flight can overlap.
The latter only counts direct checks, excluding subsequent cache hits.
Classic `2be6acd`, DLL `9d737dddd7e947cd`, INI `ca5a4b739fc76437`,
native `bb00a7d` with `ea24c9b` overlay, binary `ec16862b9922b1c2`.

| Run | PC/total | Visits | Compared | Fallback | Later fighter | Pending flight |
|---|---|---:|---:|---:|---:|---:|
| 191721-no-walkers | 100/101 | 9,251,851 | 9,250,874 | 977 | 3,568 | ≥15,632 |
| 192205 native | 100–110/103–111 | 36,189 | 36,188 | 1 | 316 | ≥9,071 |

**Measured.** 191721-no-walkers serial 28133 at +41.94 s took
435.142 ms with the additional comparison work. Of that, 236.269 ms
were in 385 ScriptRunner::Run (0x00517330) calls excluding separately
timed children, 130.528 ms in 819 GetActorsOnTeam (0x0067C880) calls,
and 36.091 ms in Swap. There were 822 queries and 8,747 visits. No
existing-event join was logged for this step. This is a separate
outlier from 180229 and 190527.

**Read.** `2be6acd` adds [Probe] CombatJoinSources=1 to distinguish
existing-event attempts at 0x0064C230 from target adds at 0x0064C1B5
and 0x0064C1FF (MiddleHighProcess.cpp:2243–2262). Times in EventAdd
cover the call to AddActorToEvent (0x0067CDB0), excluding preceding
team planning. **Measured.** Over the final wave of 191721 through log
end, 1,607 calls with an unsupported player member took 54.12 ms,
110,953 explicit team calls 34.73 ms and 16 target calls 0.34 ms.

**Read.** PlayerCharacter.h and the slot binary agree on the player
controller slot (0x00A73A0C + 0x330, null return at 0x006F7070).
The normal NPC uses 0x005E6190. The player's combat test at +0x334 is
different (0x006FE080). **Derived.** Test the player as a *member*
with a verified null controller in the Classic team planner, retaining
the original for player entrants. Native already uses virtual dispatch.
**Unverified.** Whether this accounts for the 190527 join spike.

### Timing the extended guard

**Measured.** Exclusive long runs. A is the previous guard. B is the
extension. Times in ms, mean / maximum in complete groups in seconds
after wave150. Lower compares µs per query by group. Full steps include
the instrumentation. Separate the measured intervals from later shutdown
traffic. 192701 native, ABBA, 114–118/114–123 at the checkpoint,
same binary and settings as 192205.

| Run, seconds | Steps each | Rejections / visits A → B | µs/query A → B | Lower | Lookup A → B | Step A → B |
|---|---:|---|---|---|---|---|
| 192701, 5–15 | 228 | 125/1,572 → 0/1,596 | 3.016 → 3.067 | 47/114 | 0.01213 / 0.03360 → 0.01257 / 0.03155 | 21.761 / 35.909 → 21.789 / 32.669 |
| 192701, 21–24 | 72 | 0/250 → 0/249 | 3.251 → 3.242 | 14/36 | 0.01129 / 0.02688 → 0.01121 / 0.02571 | 20.694 / 34.352 → 20.420 / 29.087 |
| 192701, 24–60 | 806 | 0/3,072 → 0/3,191 | 3.267 → 3.426 | 134/403 | 0.01245 / 0.05598 → 0.01356 / 0.05794 | 22.245 / 51.134 → 22.312 / 51.622 |

**Measured.** Native 192701 standard window, mean AI 11.573 ms,
render 9.256 ms, animation 0.859 ms. Serial 26078 at +18.14 s peaked
at 140.145 ms, including 126.95 ms render and 12.14 ms AI. Lookup
was 0.0134 ms. **Derived.** Native's improved coverage does not buy
measurable frame time here. Profile rendering spikes separately from
the recurring AI cost. **Unverified.** Native with the Classic mod load.

**Measured.** 193140-no-walkers, ABBA, `a0676bf`, DLL
`466b5161146e1172`, INI `76a7833f1f4b01df`, 97/100 at the checkpoint.
The same columns and measurement rules apply. Standard and late windows
were fixed in advance. The last row is exploratory, the five consecutive
whole seconds when A rejected over 90% of visits. Coverage of the four
windows was 96.9%, 94.0%, 99.4% and 90.0%.

| Run, seconds | Steps each | Rejections / visits A → B | µs/query A → B | Lower | Lookup A → B | Step A → B |
|---|---:|---|---|---|---|---|
| 193140, 5–15 | 86 | 0/93,153 → 0/89,140 | 20.434 → 19.986 | 19/43 | 0.346 / 3.262 → 0.328 / 2.935 | 56.047 / 73.070 → 56.630 / 81.843 |
| 193140, 21–24 | 26 | 752/55,178 → 0/60,293 | 50.609 → 49.796 | 7/13 | 1.510 / 9.432 → 1.624 / 11.678 | 53.895 / 71.551 → 54.562 / 77.554 |
| 193140, 24–60 | 268 | 430,290/5,866,826 → 222/5,747,141 | 42.926 → 31.832 | 68/134 | 7.050 / 73.250 → 5.212 / 30.861 | 69.142 / 618.869 → 64.329 / 110.753 |
| 193140, 37–42 | 24 | 327,110/340,300 → 0/380,298 | 166.877 → 65.597 | 12/12 | 31.589 / 73.250 → 13.898 / 30.861 | 102.847 / 167.540 → 84.567 / 110.753 |

**Measured.** In the five-second interval A had 327,085 flight
rejections, 12 dead and 13 non-fighting, across 4,543 queries. B had
5,085 queries. **Derived.** The 17.690 ms lower mean lookup cost
and 60.7% lower cost per query describe a particularly bad episode.
The longer 24–60 s interval saved 1.839 ms per step in lookup.
A 618.869 ms script spike landed in A. Do not count the difference in
worst full steps as an effect of the lookup change. The standard window
had no rejections in either arm and no convincing improvement.

**Measured.** Reverse order BAAB, 194300-no-walkers, `f3d35ae`,
DLL `15a4226166cd5b0c`, INI `54f819b06e3906e8`, 97/98. The separate
guard trial was armed but saw no guard calls. Coverage in table order
97.2%, 93.5%, 98.7% and 94.1%. Both exploratory windows use the same
filter in `7c365a9`. Group step ends by whole second, select at least
two consecutive seconds with over 90% of all A visits rejected for
flight, then time complete groups of four steps inside the interval.

| Run, seconds | Steps each | Rejections / visits A → B | µs/query A → B | Lower | Lookup A → B | Step A → B |
|---|---:|---|---|---|---|---|
| 194300, 5–15 | 102 | 5,790/2,072,518 → 0/2,104,029 | 5.291 → 5.305 | 10/51 | 1.461 / 6.929 → 1.509 / 6.878 | 47.594 / 70.983 → 47.654 / 66.623 |
| 194300, 21–24 | 12 | 270,697/454,785 → 11/640,286 | 129.631 → 58.694 | 4/6 | 47.683 / 216.251 → 30.399 / 80.811 | 121.931 / 310.483 → 111.827 / 175.800 |
| 194300, 24–60 | 228 | 11,241/7,950,003 → 150/8,650,767 | 30.957 → 31.924 | 34/114 | 9.708 / 51.044 → 10.551 / 77.812 | 78.041 / 601.638 → 77.811 / 180.668 |
| 194300, 16–23 | 34 | 1,336,181/1,337,633 → 0/1,578,197 | 96.623 → 35.977 | 17/17 | 37.146 / 216.251 → 16.303 / 80.811 | 106.641 / 310.483 → 87.053 / 175.800 |

**Measured.** In 16–23 s, 1,333,242 A visits failed on flight and
2,939 on a non-fighting head. A/B had 13,071/15,407 queries. **Derived.**
The improvement recurs during widespread flight, even when B sees
more work. Once flight subsides, the larger guard can add cost.
Test specializing the original walk for pending flight alone before
enabling a player route. These are instrumented flat results.

See [guard joins and combat exits](combat-exits.md) for the other
two bottlenecks in this capture and the duplicate guard experiment.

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

For actor attribution use the census plus CombatActors and CombatScripts,
with CombatLookup off, on classic-moo and classic-player. For the lookup
experiment disable the census, script traces and CombatJoinTiming. Keep
PeriodicAllies, CombatJoin and CombatActive at 1 on Classic. Run Classic
with CombatLookup at 2, 3 and 4 separately. Repeat those values for
COMBAT_LOOKUP on native, where there are no other adapters. Pass the
directory containing OBVR.log or Harness.log to the appropriate reader.

```sh
python3 -B tools/viblivion/combat_scripts.py "$trace" "$data/Maskar's Oblivion Overhaul.esp"
python3 -B tools/viblivion/combat_probe.py --lookup
COMBAT_RHI_WORKERS=0 COMBAT_LOOKUP="$mode" VIBLIVION_EXE="$PWD/artifacts/combat/OblivionLookup" \
    tools/viblivion/combat-run.sh native stress
python3 -B tools/viblivion/combat_lookup.py "$capture"
```

For diagnostics use mode 5, 6, 7 or 8 with COMBAT_LONG=1 and
`python3 -B tools/viblivion/combat_fallback.py "$capture"` instead.
See the [timed entry list](combat-exits.md#reproduction) for Classic.
