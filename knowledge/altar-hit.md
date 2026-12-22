# One melee hit in Oblivion Remastered

2026-12-21 · Steam 19115871 · OBNG `6c5b33b` → diagnostics `32e88a1`
and [capture checks](../tools/re/altar/test_hit_capture.py) `d7202e0`.
Follow-up to [live movement](altar-live.md).

**Measured.** The [subsequent live round trip](#one-live-round-trip)
confirmed one Viblivion-controlled attack, a rejection, duplicate
suppression and horizontal position agreement. The retail-only study
below establishes the normal path and its controls first.

**Measured.** The [isolated pose](#separating-the-visible-reaction-from-gameplay)
now plays after one Viblivion decision with no sampled local HP or
position change. See also [transition damage](#damage-during-the-cell-transition).

**Measured.** The player swung an Akaviri Dai-Katana at Valen Dreth.
UE reported contact. The bundled TES engine calculated 9.676320,
applied a scaled loss of 3.870528 HP, then ForceAV brought
Valen back to about 15 HP. The return event reached the UE pawn and its
pushback path. A hardware watch caught the new horizontal position being
written back to the TES actor. Freeze and global AI off still allowed all
of this. Skipping one matched callback preserved the visible swing and
left Valen at 16 HP in place for the whole observation window.

**Derived.** Keep Viblivion in charge of every lasting outcome. UE can
supply a contact candidate and play the swing. The retail damage call
has side effects, and the reaction path can move the actor. Neither is
ready to run freely for a proxy. The initial experiment isolated one
contact. The paired test below supplies the Viblivion decision.

| Step | Evidence in this build | Confidence |
|---|---|---|
| Swing and contact | **Measured** visible swing even on misses and suppression. UE detection 0x144864560 and sender 0x144865C50. | High for delivery. **Unverified** link inside the animation graph from query result to selection. |
| Damage | **Measured** TES weapon calculation 0x146823460 and handoff 0x1465A62D4. | High for this player, weapon and target. |
| Health | **Measured** AV 8 stores 0x146883E6B and 0x146883EA3, then ForceAV 0x146A0A7E3. | High. **Derived** script attribution from the actor's compiled block and matching runtime values. |
| Displacement | **Measured** UE 0x14485EBAC followed by a TES position write at 0x14658C62C. | High for the endpoints. **Unverified** exact contribution of each motion source. |
| Target response | **Measured** return 0x14472D390, paired host 0x14485E3C0 and visible change in the scene. | High for event delivery. **Measured** the [isolated cue](#a-direct-listener-cue-after-a-real-decision) resolves to 0x1447D94F0 in the later test. |

## Reading the installed build

**Read.** Steam manifest 2623190 build 19115871, PE32+ image base
0x140000000. All addresses below are preferred VAs in
`OblivionRemastered-Win64-Shipping.exe`, SHA-256
`b7be7e6ebe9424f6fdf274f5e7a59372de103e043ab5b66c60e021c0c89df457`.
The [six local Viblivion branches](../docs/subsystems/engine-presentation.md#viblivion-roadmap)
still resolve to cc38aed, c71934e, 230a1f4, bb00a7d, 4e67e06 and dbea207
in table order. The settings executable hashes to
`0bf793eed7da904d53c982470e9fb98bb6e653c6c6034fecf69b5e6016ec8177`.
OBSE64 headers are at 09bdc6155032c19045feba876886465de0c71743.
No native source process is needed for a retail-only strike.

### Contact and delivery

**Read.** Two UE-facing interfaces can supply the same five arguments.
The reverse callback name alone does not distinguish them.

* 0x147CFBF80 pairs `SendMeleeHitOnPairedPawn` with 0x1446BADF0. Its
  call at 0x1446BAEF4 uses slot +0xA48. The VPairedPawn registration
  (name 0x147CF81E2, constructor 0x1446B6040, table 0x147CF9D98) gives
  0x144865C50. Another table at 0x147CDEF88 gives 0x14483E900, which
  calls the same sender at 0x14483E918. It receives two pawns. From
  each, +0x7B8 then +0x120 supplies a pairing entry. The first pawn also
  supplies an action byte through slot +0x778 of a related object, and
  0x144855D60 supplies a fallback for a nonpositive float.
* 0x147CFBEE0 pairs `RunPawnMeleeHitDetection` with 0x1446BA830.
  At 0x1446BA9B2 it calls 0x144864560. This path calls 0x1430035C0 at
  0x144864706 and checks pawn class metadata at 0x14486494F. A later
  query at 0x144865111 uses 0x142FE74E0. The bit test between 0x144865116 and 0x144865146
  gates insertion into an array (count at 0x144865150). Another caller
  at 0x144813749 checks membership at 0x144813793.
* The separate UE `VAnimNotify_HitMelee` registration at 0x14461CD56
  selects constructor 0x14461E580 at 0x14461CD77. Table 0x147BF8DC0
  slots +0x2C0 and +0x2C8 give the “Simple Melee Hit Notify” label
  function 0x1449805D0 and 0x144982450. This route can send a separate
  fatigue event at 0x144982601. It reads a candidate via pawn+0x2D0
  then +0x508, branches away at 0x1449829AA and 0x144982B04 and rejects
  a true result from 0x14485A5A0 at 0x144982B3C. The latter tests a bit
  after the same 0x142FE74E0 query at 0x14485A77F. It selects
  `Combat_hit_Reverse_Pairing` at 0x144982B8C. **Unverified.** Which
  animations use this alternative and the exact geometry of each query.

**Read.** These are distinct from the shield path. The sender retains both
entries before dispatch. Consumers check the first entry's +0x12 via
0x144597640 and can skip the call. They release both entries afterwards.

| Label and record | Producer | Consumer and callback | TES handoff |
|---|---|---|---|
| Combat_Melee_Hit, 0x38 bytes | 0x144865D0E, 0x144865D4B | 0x1448527DA → 0x146557770 | 0x1465578CC → 0x1465A5200 |
| Combat_hit_Reverse_Pairing, 0x38 bytes | 0x144982B8C, 0x144982BCD | Same record table 0x147D76958 and consumer | Same as melee |
| Combat_ShieldBash_Hit, 0x28 bytes | 0x144866236, 0x14486626F | 0x1447FBA27 → 0x146557B30 | 0x146557C5B → 0x1465C8C00 |

**Read.** 0x146557797 and 0x146557B45 reference the same diagnostic.
The melee record consumer unpacks +0x10, +0x30, +0x28, +0x24 and +0x20 in
argument order. The bash consumer uses +0x10 and +0x20. Both look for live entries
and cast TES references to Actor (0x1465577E4 and 0x14655786E for melee,
0x146557B92 and 0x146557C1C for bash).
Only the first cast's result gates the final call at 0x1465578A2 or
0x146557C50. A returning diagnostic on a missing second actor can leave
a null target. **Unverified.** Whether a real invalid record reaches that
point. **Derived.** Do not inject a reconstructed object here.

### Damage and the first health write

**Read.** The short function 0x1465A5200 jumps through +0x868 at
0x1465A520C. Bash calls that slot at 0x1465C8C36 with a different final
flag and then prepares `Pair_ShieldBashAnimCancel` at 0x1465C8C4A.
The primary MSVC RTTI tables for PlayerCharacter (0x14861CBA0) and
Character (0x148649520) both give 0x1465A5160. It invokes slot +0x860
at 0x1465A51AE, then sends its result with `CombatEvent_Hit`. Both
tables map +0x860 to 0x1465A5220.

**Read.** In 0x1465A5220 R14 is the first actor, [RSP+0x58] the second.
The unarmed player path reads values 0, 7 and 17 on the first actor
at 0x1465A58BB, 0x1465A58CF and 0x1465A58E3. At 0x1465A590B it calls 0x146823220 with
two output addresses. Arithmetic at 0x14682324B to 0x1468232BA writes the first
float. See also multipliers at 0x1465A59DF and 0x1465A5ADB, the separate
weapon calls at 0x1465A5B61, 0x1465A5C6D and 0x1465A5C7E, and the Actor.cpp HealthDamage
diagnostic at 0x1465A5CF8. The local at [RBP−0x60] is copied to
[RBP−0x54] at 0x1465A5E41 to 0x1465A5E46. A possible reflected component goes to
the first actor at 0x1465A5EAC. At 0x1465A62C6 to 0x1465A62D4 the second actor
receives the damage in XMM1 and the first actor in R9. This direction
also agrees with the hit text at 0x14472D50F.

**Read.** Slot +0x4B0 on Character is 0x1465A84F0. There are different
player-as-source and player-as-target scaling paths at 0x1465A857A to 0x1465A862A.
The earlier counter writes at 0x1465A8663 and 0x1465A869D are on combat records.
Positive damage reaches 0x1465A86C1 with AV 8 and a negative XMM2.
The call at 0x1465A86E8 is for AV 10. The NPC's +0x5B8 gives
0x1465ADE90. PlayerCharacter has a different +0x5B8. At 0x1465ADF2C
the NPC uses its process (+0x138), slot +0x538. HighProcess table
0x1486261C0 gives 0x146684E40 → 0x146890990. MiddleHighProcess
0x148624F78 gives 0x146890990 directly. LowProcess 0x14864A570 gives
0x146811260, which also handles AV 8. These paths reach 0x146883E20
with process+0xD0 and flag zero. The later negative-health notification
through +0x880 at 0x1465ADF57 occurs after the write.

* **Read.** The lookup at 0x146884420 for index 8 selects 0x146884459.
  A first nonzero modifier is initialized at 0x146883E6B (float +4),
  tagged at 0x146883E73, then linked via 0x146883B50 and 0x146883C6A.
  An existing modifier is summed at 0x146883E8D, capped at zero for
  flag zero and stored at 0x146883EA3. Zero can remove it.
* **Read.** Character +0x580 gives 0x1465AE560. Its process getter at
  0x1465AE65E reaches 0x1468909B0 through HighProcess +0x500
  (0x146684E90). The read at 0x146811302 uses that same process+0xD0
  via 0x146884400. 0x1468112C8 also reads actor+0x200. The getter
  includes base and other terms. **Derived.** The first modifier is
  neither absolute HP nor the final loss visible on the HUD.

### Why Valen is a special case

**Read.** Retail Oblivion.esm SHA-256
`a26e21ea8c3041f8737ffb3a266129dedb7f8a88590625ecfecd5eb7f66b4a70`.
File offsets 0x1E29B5C, 0xB2EB78 and 0x300DAC link placed 0001FC43 to
base 00025200 to ValenDrethScript 00032AE0. The last compiled block
filters on player (second SCRO, 00000014), stops combat, compares AV 8
to 15 and forces it back to 15 if lower. The source text agrees with
the compiled opcodes. [Pinned check](../tools/re/altar/test_hit_script.py).

**Read.** ForceAV opcode 0x110E at 0x146A0A720 reads +0x580 at
0x146A0A7C1 and subtracts it from the requested value at 0x146A0A7CB.
The branch at 0x146A0A7E3 selects +0x5B8 or +0x5A8. On Character,
the latter gives 0x1465C6F00 and calls 0x146883E20 on actor+0x200
with flag one at 0x1465C6F52. **Derived.** A second contribution can
restore HP while leaving the first negative modifier intact. A later
16-to-15 console reading cannot identify the original damage.

### Reaction and displacement

**Read.** 0x1465A51DF to 0x1465A51F0 sends 0x14472D390 through 0x14659ADE0.
At 0x14472D3CC and 0x14472D405 the callback resolves both UE hosts. It sends a
0x38-byte event through each host's +0x7E0, first to 0x1448D1C70 at
0x14472D6FA, then to 0x1448D1CB0 at 0x14472D70B. The first stores at
+0x158 and dispatches at +0xD0. The second stores at +0x120 and
dispatches at +0xE0. Both use 0x14462E810. The reflected fields
OnHitActor and OnHitTaken at 0x147C129E0 and 0x147C12A20 agree.
The binding path at 0x144861581 to 0x1448615AB and 0x144861603 to 0x14486162D associates
those offsets with 0x14485D970 and 0x14485E3C0. The latter has the
OnCombatHitTaken name at 0x147D75E90.

**Read.** One OnCombatHitTaken branch stores state at pawn+0xDF8
through +0xE18 (0x14485E674 to 0x14485E68C). Another checks +0xC5C at
0x14485E69C, constructs a record at 0x14485E98C, names it Pushback
at 0x14485EA30 and passes it via pawn+0x328 to 0x142FCDD10 at
0x14485EBAC or 0x14485EBED. This is distinct from the
[ordinary reverse transform](altar-pairing.md#following-a-transform-back-from-the-host).
For the Character table, the +0x408 call at 0x146554D0A resolves to
0x1465E8790 → 0x14658C620 at 0x1465E87B6. Its alternative calls
0x14658C620 directly at 0x146554D5A. Stores at 0x14658C62C and 0x14658C631
write TES position. The data watch below identifies the first changed X
after the observed push in two swings.

### Independent checks and their limits

**Read.** Decoded the installed PE at its preferred base. REA decoded the
same call sites at 0x1465578CC, 0x146557C5B, 0x1465A62D4 and 0x1465A86C1,
the stores at 0x146883E6B and 0x146883EA3 and the callback address load
at 0x144865D4B. For REA only, used private reduced images with constructed
headers and the original code pages at the same VAs. Checked the page bytes
against the full image. The first analysis missed 0x144982BCD. Starting
at 0x144982450 also decoded 0x1449829AA, 0x144982B04, 0x144982B35 and
the address load at 0x144982BCD. This checks decoding, not execution.

**Derived.** The [offline experiment](../tools/re/altar/hit.py) uses the
installed instructions and synthetic data. With Actor casts and diagnostics
stubbed, the two consumer paths select different arguments at 0x1465A51AE.
The blocked source skips delivery, a missing source stops the final call,
and a missing target with a returning diagnostic can reach it. Skipping
the three-byte indirect call at 0x1448527DA resumes the same cleanup
as the branch at 0x1448527BD. Both releases at 0x1448527E5 and
0x1448527ED receive the expected entry in order. With separate synthetic
objects, stubbed allocation and base access, the post-scaling path updates
and reads back AV 8 for all three process tables. Nonpositive damage skips
that write. No full actor or animation simulation runs in this test.

## Functional captures, 2026-12-21

**Measured.** OBNG base `6c5b33b`, diagnostic sources
[`32e88a1`](../tools/re/altar/README.md#trace-a-single-melee-hit).
Private Steam Remastered mirrors under Proton, fresh prefixes, read-only
content, separate headless displays (1280×720, requested 15 FPS cap).
Shared gate then shared runs lock, releasing the gate after acquisition and
keeping the runs lock through process exit. No performance inference.
An empty private source directory per mirror. No Viblivion process produced
results in these tests. No deployment, real save or persistent world changes.
Each mirror started from the same disposable quicksave, SHA-256
`7ecd171444790cba68447083b2e9e7e2e239b2794227ccda3a1ff10ffa6166f7`.

**Measured.** Entered WeynonPrioryHouse (000260DF), enabled and brought
the existing 0001FC43 to the player. Repositioned before each window and
closed the console. One short primary attack per window. The player stood
at (322.155, 613.210, −147.744). The camera varied between launches.
The control was Brother Piner (0001CB97, base 000223AD, ESM offsets
0x1071347 and 0xB34B39). No commands targeted him. His HP stayed 122 and
his process modifier stayed zero. Private screenshots provided an independent view of the weapon,
positioning and console state.

**Measured.** A nominal 100 ms timer captured the two TES actors. In
parallel, a private debugger on this mirror only rotated up to four x64
hardware breakpoints as the hit advanced. Breaks are before the instruction,
except for a data watch. The recorded tick is the most recent timer sample.
The debugger stops threads and changes scheduling. Counts refer to armed
sites only. Do not infer frame latency, global ordering or the absence of
a callback that was not armed. Linux thread IDs and Windows timer IDs
are separate namespaces.

### Following one hit

**Measured.** In trial2 A5, the UE GameThread (Linux 246245) entered
0x144864560 from 0x1446BA9B7. It then reached 0x144865D4B with entries
for 00000014 and 0001FC43 and a return to 0x14483E91D. Thread 247330
hit 0x1465578CC with those TES identities. At 0x1465A62D4 the target
received 9.676320. At 0x1465A86C1 the same character received −3.870528
for AV 8. Its process table was 0x1486261C0. At 0x146883E6B the destination
container was this process +0xD0, index 8, value −3.870528.

**Measured.** Tick 8871413 still showed 16 HP. Tick 8871514 captured
12.129472 HP and the new modifier at unchanged XYZ. At 0x146A0A7E3 the
target, AV 8, old HP 12.129472, adjustment +2.870528 and zero flag set
agreed with the script. Tick 8871640 showed 15.000001 HP with the
negative modifier still present. On the GameThread, 0x14472D390 carried
the same entries and the original 9.676320, 0x14485E3C0 received the
observed target host, and 0x14485EBAC issued the push. In A5 the force
stop fell between reaction and push. In trial3 B2 it preceded reaction.

**Read and measured.** Trial3 B2 also stopped on the 0x1448527DA consumer
on thread Main (266311). Its byte, integer and float were 0, 0 and 1.0.
The two entries matched the GameThread (265637) producer. The call at
0x1465A5C7E reached 0x14663F4B0 with form 0009DAC5, the player and
a multiplier of 1.0. This is the Akaviri Dai-Katana (WEAP at master
offset 0x90C5A4). The call at 0x14663F61A reached 0x146823460 with
57, 51, 78, 0.961633, 16, 0.976 and 1.0 in the first seven slots.
After the multiplies at 0x14682355B through 0x146823579, XMM0 at
0x146823585 was 9.676320. It still matched the value at 0x1465A62D4.
At 0x1465A85CF XMM6 was −9.676320 and XMM1 was 1.5. The player-source
path adds one at 0x1465A85F6 and divides at 0x1465A861D, giving the
observed −3.870528. This is a weapon swing. The earlier unarmed
observation in [altar-live](altar-live.md) has no such trace.

**Measured.** B2 repeated the new-node store, readback by ForceAV,
forward event, target reaction and push. The push argument matched the
target host's +0x328. A stop at 0x14658C620 returning to 0x1465E87BB
had identical old and incoming X/Y. That stop does not explain the
later change by itself.

### Comparison and intervention

**Measured.** Window endpoints are sampler ticks. Distances are horizontal
net changes in TES units between endpoints, including any autonomous
movement. These are functional controls with different headings and AI
history. Subtracting the distances would not estimate push strength.

| Mirror and window | Conditions | Ticks, rows | GameHour | Valen HP before → after | Valen XY distance | Piner XY distance |
|---|---|---|---|---|---:|---:|
| 2 A4 | Normal, miss | 8856206–8858515, 24 | 15.951780 → 15.971029 | 16 → 16 | 0 | 0 |
| 2 A5 | Normal, hit | 8870910–8873214, 24 | 16.034788 → 16.053968 | 16 → 15.000001 | 38.969 | 191.924 |
| 3 B2 | Freeze, AI on, hit | 9455544–9457845, 20 | 14.574271202 held | 16 → 15.000001 | 82.601 | 270.130 |
| 4 D | Freeze, AI off, matched call skipped | 9712567–9714861, 24 | 14.461545944 held | 16 → 16 | 0 | 240.611 |
| 4 C | Freeze, AI off, retail hit | 9737258–9739563, 23 | 14.597235680 held | 16 → 15.000001 | 48.501 | 0 |
| 4 C2 | Same, second retail hit | 9754567–9756862, 24 | 14.672611237 held | 15.000001 → 14.999998 | 35.418 | 0 |

**Measured.** Normal windows had mode 1, reasons (0, 0). Frozen windows
had mode 2, reasons (4, 0) and unchanged binding. Released each hold after
the window. Both actors stayed linked throughout each listed window.
The console in trial4 beforeD confirmed AI processing off before the first
attack. Piner still moved in D. His intact health is a bystander check,
not evidence that every other actor's AI, physics or damage was unaffected.

**Measured.** After A5 and B2 established the path, trial4 D armed a
single player-to-Valen decision. At 0x1448527DA the private debugger
checked the session marker, observed generation, source and target IDs,
record table and callback, entries, active flags, backlinks, target
base, cell, host, process and live control. Only for this match, it moved
the stopped thread's instruction pointer to 0x1448527DD, the consumer's
own cleanup. No code bytes, global dispatch, source flag, actor values
or pair pointers were changed by this intervention. The marker existed
for that swing only. There was one contact, one consumer, one skip and
no stop at 0x1465578CC. The target stayed at (348, 510, −147.832) with
modifier zero at every sample. The swing was visible. This differs from
A4, where nine calls to detection yielded no contact record.

**Measured.** Removed the marker. In trial4 C the same binding, starting
position, health, camera arrangement and consumer arguments produced
one reverse call, one weapon calculation, one AV 8 store and one forward
event. GameThread was 279489, Main was 280312. At tick 9737890 Valen had
12.129472 HP at the original position. A hardware write watch on target
+0x64 set at 0x14485EBAC stopped on Main at 0x14658C631, immediately
after the X/Y store at 0x14658C62C. The stack return was 0x1465E87BB.
X/Y changed from (348, 510) to (350.6344, 499.4795). They settled at
(359.781, 462.952). C2 used the existing node at 0x146883EA3, changing
the process modifier from −3.870528 to −7.741056. ForceAV saw 11.129473
and requested +3.870527. The same position store ran again.

**Derived.** In this controlled pair the consumer is a useful point to
withhold the retail hit before damage, script compensation and shove.
Suppressing the full call removes several effects together. It does not
prove that suppressing just the UE push would eliminate all local motion.
The two normal hits in C and C2 are separate physical swings.

### What the animation evidence establishes

**Measured.** The private trial4 swingD image shows the attacker already swinging
with the target under the reticle even though delivery was suppressed.
The reactionC image shows follow-through and a shifted target. The return path and movement are traceable separately. A still
frame cannot identify a montage or distinguish a recoil pose from
locomotion and root motion.

**Read.** The hit payload at 0x14472D6A3 through 0x14472D6ED includes
flags beyond the damage amount. 0x14485E3D6, 0x14485E406 and
0x14485E43C inspect +0x28, +0x2A and +0x2B on the target event. The
first two branches call 0x142C73690. Separately, 0x14464F316 names
VHitReactionProceduralAnimInstance (0x147C52E02). Its registration
at 0x14465339F points to 0x147C57770, including OnHitReaction at
0x147C57780 → 0x1446548C0. Dispatch at 0x144654972 uses +0x398 on
the table installed by 0x1446514CB (0x147C573C8), giving 0x1447D9780.
The handler checks +0x350 and +0x3A0 and can defer work via 0x1447D98E8.

**Measured.** No stop at 0x1447D9780 in the short interval armed
from forward delivery through the first position change in C and C2.
**Unverified.** The actual event-to-pose connection may run later or use a different
path. Do not equate OnCombatHitTaken, Pushback or the separate melee
notify with a particular animation starting. The [later split tests](../tools/re/altar/pose-evidence.md)
track the actual listener and the active transforms.

### Exactly once and retirement

**Measured.** In D, the [decision model](../tools/re/altar/hit_gate.py)
received one manually numbered swing on the observed generation. The
first simulated reply was accepted, its identical duplicate rejected.
These decisions ran inside the private observer. The manual ID was
not extracted from a retail attack or assigned by Viblivion. They did not send a
reply into the game. With no marker, C and C2 each took the normal path.

**Measured.** In trial2, generation 3 went invalid at 8915614 and
generation 4 appeared at 8936015 with the same reference and entry
addresses, a different host and a different process. In trial4, after
C2, left for ImperialDungeon01 (0001FBB9) then returned to 000260DF.
Both generations went to zero. At 9764461 neither actor was linked.
By 9771258 both were generation 2. Valen retained his TES reference and
process addresses, with a different entry and host. Replayed D as still
pending in a fresh decision model against these observed lifetimes. The
old result was rejected while away and after return. HP and modifiers
were unchanged between the return snapshot and tick 9782367.

**Derived.** Even checking a reference plus its entry can accept a reused
identity. A production protocol needs explicit retirement on the simulation
thread before reuse. **Unverified.** Complete unload and reuse between
samples, retirement during callback execution, network retries and durable
exactly-once effects. No authoritative Viblivion result was applied in that study. A
synthetic decision and a later independent retail swing cannot prove that.

### Limits and private evidence

**Measured.** Trial1 stopped at the sender but a debugger logging error
ended the trace early. Excluded it. Trial2 also had misses A, A3, B,
B2–B5, C and C2, each with nine detection stops and no matching sender.
An attempted extra setup lost the link before attack. Reload attempts
did not reset the scene. Trial3 B and D missed with seven and five
detection stops. Positioning and continuing motion after combat made
a centered swing unreliable. Used a fresh mirror for trial4. Different
hardware breakpoints were armed during successful hits, so the number
of detection stops across hits is not comparable. Console quit and
window close did not reliably finish teardown. Terminated only the
private wrappers, waited for process exit and verified no mirror remained
running. The sandboxed shader cache reported write failures. No timing
or clean-exit claim.

**Measured.** Private evidence root on this Linux host at capture time
was `/tmp/altar-hit.zV2NmrIP`. Set `ALTAR_HIT` to that directory for
the five capture tests while the temporary files exist. The logs,
screenshots, diagnostic binaries and debugger scripts stay private.
The temporary game copies, prefixes and caches were removed after
checking the copied logs. Paths below are relative to that private root.

| File | SHA-256 |
|---|---|
| trial2/AltarLive.log | `4667d0ecc29245172986da48517ae765021343e8b69293af35027f8c625b63bc` |
| trial2/events.txt | `f8eca0b6b269fac8b5df1a3a5447de4559cf95f7eb410ea6f90929570ee0ceb6` |
| trial3/AltarLive.log | `13fdecaca49dbd1141dea11f9fa0773ba0985c5b3c6ab704bbca3ae4dd6fb4e3` |
| trial3/events.txt | `23eae235a745cd2c22c8ecc2fee8b9189953619d87b768b61ee61aceb4d24ed1` |
| trial4/AltarLive.log | `67ce1aa24d481dd7ff40444dfd6910c35fb5001761ba66e6fb2076b02c4df889` |
| trial4/events.txt | `f7f621096a89b4eeebb4562ca60d70a58d1f7f15b710f02513e225a1ef42e2f9` |

**Measured.** Trial2 used the diagnostic before the unsigned mask spelling
change (DLL SHA-256 `1a6c239a2b40c5c695cbb3393c67bdc84fab56f68c27576a8dbcb63867227ad9`).
Trials 3 and 4 used `c721b72f0cc7d100c6298a6e903f10bb1bff69c068d0ab7c867423482e81e831`.
See [build and test instructions](../tools/re/altar/README.md#trace-a-single-melee-hit).

**Measured.** Local validation with all four private inputs (EXE, ESM,
previous recordings and the new capture set) passed 40 Python tests
with zero skips, four C++ test programs, Ruff checks on the six new
Python files, clang-tidy on the hit sampler test, and warning-as-error
builds of Watch, Live and the hit variant. The earlier capture checksums
and regenerated replay plan matched. No JS or P0 runner changes.

## Recommendation for Viblivion

**Derived.** Let the renderer show the attack immediately. Let Viblivion
decide once who was hit, what changed and what goes into the save.
A component can contribute a calculation without owning the outcome.

| Step | Useful reuse and cost |
|---|---|
| Swing and contact | UE knows the displayed pose and scene collision. Reusing the contact as a request can align the hit with the blade. A different frame rate, stale pose or missing client can change which candidates arrive. Viblivion must validate range, time, world and pair against its swing. Keep a simulation path that works with Vulkan alone. |
| Damage | Prefer Viblivion rules. If retail parity matters, compare intermediate numbers against this trace. A separately validated calculator could propose a value for Viblivion to check. Even the weapon helper reads engine state. Calling 0x1465A5200 as a query would already permit damage, events and scripts. |
| Health and scripts | Only Viblivion commits AV changes, quest rules, death and related effects. Show the authoritative result. Copying a final 15 or subtracting the event's 9.676320 would both be wrong here. Replaying a normal hit to get animation could apply the outcome twice. |
| Displacement | Viblivion owns collision and the final transform. UE can smooth visual motion. Letting it move the capsule can feed new positions back to TES. A presentation-only offset needs a check that it never enters reverse transforms. |
| Reaction | Reuse the artwork and a confirmed visual event if it can be separated from pushback. Local prediction can make the swing responsive. Predicting a target reaction also needs cancellation on rejection. Directly invoking the full retail handler is unsafe for this purpose. |

**Derived.** The original proposal for a one-cell test was to issue one swing ID in Viblivion.
Attach session, cell generation, both reference and instance IDs, simulation
tick and target to the request. Validate on the simulation thread. Repeated
reports for this swing and target must return the same decision without a
second mutation. Retire pending work before unload. Send just the confirmed
pose, effect, HP and movement data back. Verify zero local change while
pending, exactly one simulation change on acceptance and none on a delayed
duplicate, including after reload. Repeat with a freely moving bystander
and an independently targeted non-proxy. Keep Vulkan usable throughout.

**Unverified.** No production hook, general OBSE compatibility, arbitrary
actors, shield execution, full renderer replacement, multiplayer or VR
behavior follows from this test. If the reaction needs a second autonomous
game world, the [separate presentation client](../docs/subsystems/engine-presentation.md#presentation-research)
remains the cleaner experiment.

## One live round trip

2026-12-21 · OBNG `0434eeb` (trial 1) and `cc69565` (trial 2) · Linux
Viblivion `bb00a7d` · private Steam build 19115871 as identified above.
[Protocol and checks](../tools/re/altar/README.md#relay-one-live-contact).

**Measured.** In trial 2 a real Remastered contact reached Viblivion,
which rejected it when the player was facing away. On the next swing
Viblivion selected Valen, ran one attack and returned 15 HP and a
20.812-unit horizontal displacement. Remastered received one host event,
showed the swing and reproduced the final X/Y to within 0.001 units.
Its own target stayed at 16 HP. Repeating the contact and the reply
caused no second native attack call, movement or presentation. This is a
one-cell experiment.

**Derived.** The reply can be authoritative for this attack even though
the retail copy still has a different health value. That difference is
intentional evidence of isolation. It rules out trusting retail health
for the next attack, UI, death or saves. A second simulation still exists
and can diverge independently, as the reload below demonstrates.

```text
Viblivion issues key -> one local input -> UE contact -> matched consumer
                                                       | skip one reverse call
      current pair + age + target selection <-----------+ report actual contact
                       |
           reject or run one native attack
                       |
           sample changed health and pose
                       |
         bound reply -> one host event + absolute XYZ
                        (local TES health remains observable)
```

### Where the decision lives

**Read.** Native Linux source bb00a7d, src/Oblivion/Misc/Main.cpp:2395
calls the harness on the game update path before the frame hook. The
private insertion runs in the RUNNING branch of src/FpsUnlock.cpp
(original line 1231). Its counter measures visits to this point. It is
neither elapsed time nor the number of physics steps.

**Read.** src/Oblivion/AI/Actor.cpp:6803 (classic marker 0x005FEBF0)
will use a supplied target directly. Its ghost case returns early.
The natural selection at 6857–6867 uses current weapon or unarmed reach
and actor scale. src/Oblivion/AI/CombatController.cpp:534 (0x006156C0)
checks strike angle and distance, using the combat target when present
or searching high-process actors and followers. These are source
markers in the fork, not addresses used to call into the Linux executable.

**Read.** The private [source adapter](../tools/re/altar/LoopSource.inl)
therefore repeats selection on the live source thread and requires
the selected actor to be the bound target. It checks the current room,
loaded living actors, native generations, reported pair and age. Each
attacker and victim sample must be within 4 horizontal units and 12
vertical units of its own native position. The latter allows the floor
difference seen in the [movement test](altar-live.md). Health must be
positive. Different builds and saves need not agree on the amount.
Neither the reported HP nor the UE damage float sets native damage.

**Read.** The only commit point in this diagnostic invokes native
AttackHandling with animation scaling disabled, no arrow and the checked
target. Actor.cpp:6999–7004 sets script action flags, 7169 calls DoDamage,
7235 can stagger and 7259–7272 can send HitMe and set a velocity modifier.
AttackedBy follows at 7279. **Derived.** Treat this as a mutating action.
A request for a damage estimate alone would already risk equipment,
script and combat side effects. An explicit target also skips normal
selection, so accepting the supplied reference alone is insufficient.

**Read.** [The decision model](../tools/re/altar/RoundTrip.h) reserves
before entering engine code. It rejects a report older than 135 source
updates. It records the immediate HP change at the call and takes a
separate HP and position snapshot after at least 18 source updates. There is one
outstanding swing at a time, at most eight in a session. A repeated key
returns its retained result. Retirement invalidates all older keys.
References alone do not identify an instance. A change to the native
actor, process or model retires that binding. The display checks its own
observed room and actor lifetimes plus the original source key. Its
dispatch consumes the reservation before entering retail code.

### A return without the normal reverse damage call

**Read.** In the installed PE identified above, 0x1465A51B5–0x1465A51F0
passes the attacker, name (0x148618960), callback (0x14472D390), address
of the target entry field, event data and address of the projectile
entry to 0x14659ADE0. The copies at 0x14659AFF2–0x14659B04F and
0x14659B0D6–0x14659B124 cover seven 16-byte chunks. The private
[receiver](../tools/re/altar/LoopView.inl) follows this forward route
with the immediate loss as the first float, remaining bytes zero and a
null projectile. It also forwards one absolute XYZ via 0x146A06370.
No retail AV setter is part of this adapter. Reply HP is logged separately.

**Read.** 0x14472D6D2–0x14472D6D7 copies payload byte +0x12 into
event +0x2D. In the target host function R14D is cleared at 0x14485E429.
The comparison at 0x14485E5B8 branches to 0x14485E699 on a nonzero
byte. The zero route writes pawn fields and jumps at 0x14485E694 to
0x14485EC0F, past both push calls. **Derived.** This isolates the
known push branch. It does not certify the rest of the callback as
visual only. The first float is a diagnostic signal, not a reconstruction
of the original multi-field event or its pre-scaling damage.

### What crossed the boundary

**Measured.** Each trial used two fresh private directories under
`/tmp/altar-loop.uDLXpXxM`, an independent Proton prefix, private displays,
the earlier disposable quicksave and OBVRHarnessTall (SHA-256
`0fec42bd053fec13c49a42e59d00072b7aad65ea12a7504743229966b6f32fac`).
The private native build compiled the instrumented FpsUnlock unit
and linked matching objects from the Linux build. The Vulkan renderer
ran throughout. Native used the official list and harness god mode.
The two games used their own player, equipment, AI and quest state.
The retail view had a drawn sword, the native HUD showed fists.
Both had player 00000014 and Valen 0001FC43 in cell 000260DF.
Retail ran with the console AI toggle and a held clock in the hit
windows. Native Valen was restrained. No deployment or game save test.

**Measured.** An external controller requested an ID from Viblivion
before one short primary input. A private debugger matched the live
entries and consumer 0x1448527DA, skipped just the call for this pair
as in the earlier isolation test and published the observed IDs and
poses. The contact coordinates came from the live actors. HP and local
lifetimes were timer samples. The controller took a pending sample on
each side before submitting the report. The game decided the result.
Native thread IDs 356790, 371518 and 382267 respectively matched
the process IDs of the three private Linux executables. Trial 2
retail contact was on Main (371370) and forward delivery on GameThread
(370856). The debugger and private files were part of the apparatus.

**Measured.** Trial 2, session 2478205512, source epoch 1, source
instances 1 and 1, retail binding (1, 1, 1) following the session
field. Slots are one-based in the private channel. All counts below
refer to this diagnostic. The native player stayed at 80 HP and
the local player at 201 during the two windows.

| Phase | Native update and observation | Retail observation |
|---|---|---|
| Swing 1 | Issued 2037. At 2065 pending, target 16 HP at (351, 512). At 2079 heading 340°, reach 84.48, no selected actor. Rejected, count 0. | Actual contact at sample 13355824. No host event, HP loss or position change at rejection or replay. |
| Swing 2 | Issued 2193. At 2222 still 16 HP, same position. Heading 160°, reach 84.48, selected 0001FC43. | Contact at 13359319. Sword in motion in Accept-pending.png. Same actor, position, HP and zero modifier. |
| Native attack | Harness.log at 2236 records 16 → 9.055. By 2285, 15 HP at (356.70404, 491.98523, −153.90146). Count 1. | Reply 5 at 13360823 carried 15 and 6.945. One 0x14472D390 → 0x14485E3C0 with Valen's host and flag zero. No 0x14485EBAC stop. |
| Confirmation | Slots 11–14, including duplicate at 2332 and final check at 3074, agree exactly on HP and XYZ. | From 13360914, (356.704, 491.985, −147.832). Same after reply 6. One dispatch in total. Local HP 16. |

**Measured.** All 56 paired rows from 13355324 through the dispatch
row had the starting XYZ. All 175 subsequent rows through 13378314
had the returned X/Y. GameHour was 14.562027931 throughout. The
local floor remained 6.069 units higher. Duplicate reports repeated
the original body including issue tick, and repeated presentation packets
were byte-identical at new file sequence numbers. No extra entry into
the native attack site or dispatch to the host. A moving control,
Brother Piner 0001CB97, went from (518.941, 189.135) to (488.725,
207.077) to (522.374, 213.395) on the source at updates 2193, 2222,
2285. He retained 43 HP. His separately simulated retail copy held
122 HP and stayed in place during this window. No movement command
targeted him.

### Why the first reply was wrong

**Measured.** Trial 1, session 2823702919. The first three attempts
had no matching consumer stop. They were closed with invalid zero
pose reports and do not count as rejected contacts. After adjustment
to 166° and (351, 512) in retail, the native target was still at
(348, 510), within the stated tolerance. Swing 4 at 340° was rejected
and swing 5 at 160° accepted. A fixed sample 18 updates after the call
gave (351.208, 497.190) at 5499. The retail copy held that exact X/Y
to its logged precision across 107 samples. Native motion continued
through (352.609, 491.594) at 5513 and reached (353.053, 489.820)
by 5545. It stayed there at 5963. The cached reply remained unchanged.
The resulting horizontal error was 7.598 units.

**Derived.** The error was already in the first snapshot. Reapplying
an impulse or replacing a cached decision on retry would hide the
cause and break the one-decision rule. **Read.** In cc69565 the source
observes the restrained target for at least 18 updates and requires
four consecutive unchanged comparisons of health and XYZ. After 135
updates without stability it reports an incomplete presentation and
keeps the attack consumed. **Unverified.** This criterion does not
predict later script changes or suit a walking victim. The two trials
also differed in initial placement. Their position errors are observations
of these windows, not a controlled performance comparison.

### Rejection and visible reaction without a position command

**Measured.** Trial 3, session 1576442759, used cc69565 with the
[two private control edits](../tools/re/altar/README.md#relay-one-live-contact)
and capture checks aeee221. The native camera was set to first person
for operation 4 and the display's absolute position command was omitted.
Both targets were in clear view. The camera change also changed the
observed native player instance to 2. Both contacts still referred to
the correct pair. The source selected Valen with reach 84.48 in both.

* **Measured.** Swing 1 was deliberately held from issue 2493 to
  report 2730, 237 updates apart. The source rejected it despite
  valid geometry. No damage, movement or dispatch. Native Source005
  and retail Expire-impact show the standing target after rejection.
* **Measured.** Swing 2 was issued at 2886, sampled pending at 2939,
  applied at 2977 (16 → 9.055) and returned at 3027 with 15 HP at
  (356.706, 491.980). The issue-to-application age was 91 updates.
  Source008 shows Valen facing the player. In SourceMotion, requested
  six updates after the call, his mouth is open. In Source010 he is
  farther back with a changed stance. The sampled native action code was
  0xFFFFFFFF at pending and completion. No particular animation is
  identified by that code.
* **Measured.** Retail Event-pending shows the blade moving. At
  13659177 a single event reached the expected host with value 6.945
  and flag zero. Event-arrival, Event-impact and Event-after show
  Valen still upright under the talk prompt, with no clear recoil in
  the captured frames. Across 284 paired samples from 13647364 to
  13675726, including the duplicate, XYZ stayed (351, 512, −147.832),
  HP stayed 16, modifier zero. No stop at 0x14485EBAC. In contrast,
  trial 1 Front-impact showed a shifting target when the transform was
  included. The initial third-person images partly obscured the actor.

**Derived.** The trace proves host delivery independently of displacement.
**Unverified.** A short flinch between screenshots, a procedural pose
or a particular montage. The [follow-up](#separating-the-visible-reaction-from-gameplay)
measures bone transforms while keeping actor XYZ fixed.

### Unloading and other targets

**Measured.** Both games left for ImperialDungeon01 and reentered
WeynonPrioryHouse. These were cell transitions, not process restarts.
In trial 1 at source update 6308 and retail sample 12865888 both
bindings were invalid. By update 6996 and sample 12881257 the new
epoch and both instance numbers were 2 on both sides. The old report
at 7017 returned invalid. The byte-for-byte accepted packet at
12881855 was consumed without dispatch. Native HP 15, retail HP 16
and both positions were unchanged across this replay. The copies
still disagreed by the earlier snapshot error.

**Measured.** Trial 2 also rejected the old body (update 3784)
and consumed the old packet without dispatch (13394417). The native
target remained at the accepted XYZ and 15 HP. The retail reload
itself was unsafe. Valen still had 16 HP at 13388017. At 13390515
his Z was −972.327 and the player's −1010.295. By 13391425 Valen
read −50.820488, Piner 59.291542 and the player 137.948883, before
the delayed packet. No new contact, forward hit or monitored push
accompanied the change. **Unverified.** The cause of the vertical
excursion and the exact damage writer. **Derived.** The ordering excludes the
delayed packet as its trigger. Do not treat this reload as a clean
world-state test.

**Read.** The independent retail target was Prior Maborel 0001CB99,
base 000223AB (master offsets 0x107129E and 0xB34ECE). **Measured.**
He initially returned GetDead 1 despite a 70 HP reading. An attempt
on the body yielded no contact. Used the console to resurrect him in
the disposable mirror, moved Valen aside and positioned the Prior at
(351, 512). In trial 1 samples 12957359–12959453, a direct swing with
no active marker hit the Prior. The consumer ran normally, returning
9.676320 with flag 1 to a different host and entering 0x14485EBAC.
His HP fell 70 → 66.129471, X/Y changed to (364.331, 465.226), a
48.637-unit displacement. The source attack count stayed 1. After
release, a further event from the Prior to the player carried 5 and
the local player went from 201 to 188.5 across 12961456–12961573.
**Derived.** A health getter alone cannot establish a live target.
An unmarked attack on another actor still ran, including consequences
for the player. The test did not intercept all combat in either game.

### What the prototype costs and leaves open

**Read.** [The master checks](../tools/re/altar/test_hit_script.py)
found the identical compiled Valen script and relevant form links at
the same offsets in both installed masters. **Derived.** The immediate
9.055 followed by 15 agrees with its player-hit rule. **Unverified.**
The exact source script instruction executed in this native build.
Local reverse-call suppression can bypass local OnHit listeners, quest
rules, armor wear, skill progress and mod hooks. Replaying all of them
in retail risks double effects. Keep gameplay scripts on the source
and explicitly map any required UI and audio notifications. No test
with custom scripts, saves shared across games or general OBSE mods.

**Measured.** The settled reply waited 49 source updates after application
in trial 2 and 50 in trial 3. The test deliberately paused for a pending
sample and used a debugger, file relay, screenshots and a nominal
100 ms receiver timer. **Derived.** Waiting for a final transform
adds delay. A real client should separate the confirmed hit cue from
subsequent absolute motion samples, each with a sequence and binding.
Keep only the simulation owner able to commit damage. **Unverified.**
Wall-clock latency and frame cost. These were functional runs under
shared locks, with no benchmark or VR conclusion.

**Unverified.** A full gameplay loop still needs an authoritative
attack start tied to source equipment, input, stamina, cooldown and
animation phase. The lab issues a token before the input and associates
the matching consumer while armed. No swing ID exists in the original
retail record. The lab does not prove that a late physical callback
from another swing could never be attributed to a newly armed ID.
The explicit attack here does not play a second native player swing.
Also open are independent receiver readiness after load, source-only
persistence, death, block and zero-damage presentation, movement with
active retail AI and exactly-once behavior across crashes. The protocol
retains decisions only in memory. An invalidation after native damage
can cancel presentation but cannot undo the native attack.

### Rechecking the round trip

**Measured.** Each functional pair took the shared exclusive-gate lock,
then the shared runs lock, released the gate and held the runs lock
through both exits. Private Vulkan processes quit through the harness.
The Windows sessions used console quit and window close followed by
termination of only their own private timeout wrappers. No clean retail
exit claim. The read-only shader-cache warnings persisted. No shared
installation, real saves, main worktree, sibling source or P0 files
were changed. Temporary retail mirrors and prefixes were removed after
comparing the log copies.

**Measured.** Private evidence root at capture time was
`/tmp/altar-loop.uDLXpXxM`. For [capture checks](../tools/re/altar/test_loop_capture.py)
set `ALTAR_LOOP` to that directory. The table gives SHA-256 per run.
Logs and images are local temporary evidence, outside version control.
The diagnostic DLL hashes identify the loaded builds, not later relinks.

| Trial | Private input | SHA-256 |
|---|---|---|
| 1 | AltarLive.log | `a0a1c6dc892c0a2f3cbf90ac1e9b0b5d4fb83253cd4aea1f1e7790bac6c1970e` |
| 1 | AltarLive.view | `2b7fd13d37463410fe1e79440fb24fe812bec0ae4c891fa0606c913836511f72` |
| 1 | events.txt | `52269b047461948e128a1dba990c98c87120e736718dcb4150c6d08b21be9cec` |
| 1 | operations.jsonl | `576f46f5f63152d9e6f172365eff92a79f00d322b5aff441e6b60431dad2ce3d` |
| 1 | source/bin/AltarLoop.bin | `cddcbb8e27d1fa58ac7f2437ecd0d552a6d000f0e3d1a6412344d44544361641` |
| 1 | source/bin/Harness.log | `fec08b3d71507c8f79ba2bf50d080a841d999727cf4a453240e0f9712c858712` |
| 1 | source/bin/Oblivion | `8c30de986d4ebd5dc90b55bcad18ea7a1302357fe3a681f2a132ba0702a8710f` |
| 1 | AltarHit.dll | `ca5620cfafcdeb77f90159d046d8c8c02d70214d51096a68ab0a6aa2f9ec9f0c` |
| 2 | AltarLive.log | `1c21bc0b907a264bd9e9d0f841f6e5a2a2ac94e5b0d3486f36a78facc2df4318` |
| 2 | AltarLive.view | `9587bb632db6ef760ff723d103b6f4d06a7692c08ad4529110324536f2fb3be6` |
| 2 | events.txt | `cc1e8962d2a42bad9a1d2252754c6c1e7f64527cd3bf1376bd316ab0e3ec2175` |
| 2 | operations.jsonl | `2d1b69ceaf28ad6fc225bbffb11fe4ae7e6da8a7e8fdf6c34404e4f481990490` |
| 2 | source/bin/AltarLoop.bin | `670a69e530d8fdf15f874e24cdb17365d45dbf109644b1cba50d5e919816a02a` |
| 2 | source/bin/Harness.log | `c5e6e27d46b467c39f7d4cc04db07cc0c33ec7a607ab3be1da58eabced1ee2e4` |
| 2 | source/bin/Oblivion | `182bf6e3236b11b9a532cffe2b8ffd3b9fe097e63e5c769af699f16020a2b292` |
| 2 | AltarHit.dll | `28885a52377ce82c3f8bb823b4903d9204a188d33417ed65ad7808a63d0037af` |
| 3 | AltarLive.log | `e250ad8ce91009ef081f1ac2116ad7582d6d0d15f743a592b86247ee3b2d00e0` |
| 3 | AltarLive.view | `ca6a5d85055a3db04da4f0d2cc9ad19b384b7e6decfe7bb048cc3d8938188736` |
| 3 | events.txt | `5b9703106527a4d7f7e68bdfeaeba77c1f62f99372d89b07cdcfaf8af5afde26` |
| 3 | operations.jsonl | `a46ce86745e2106b526e357574f013dd307f3d58a9b223f9b5a65439ebe288e6` |
| 3 | source/bin/AltarLoop.bin | `b8c17902f85f539202d72b2f2e6d87286ae142f50e161786f1235448000a976e` |
| 3 | source/bin/Harness.log | `2db5e95b270554484466414d2b4dab2a1bec61b15c9c1d9f5d173d55e0cd4c7a` |
| 3 | source/bin/Oblivion | `18c12f7bdd110894bfd18a24529af6a365405e937e42ec22d96a943f6ff26e16` |
| 3 | AltarHit.dll | `6d66ce50829bacd23bd8c15b34c3d4c36616bc21a1b834fd5c2a924b4f7d3ad3` |

**Measured.** With all local inputs, 57 Python tests passed without
skips. Five C++ test executables passed, including the C++14 decision
model. Ruff lint and format checks covered the nine hit and loop Python
files. clang-tidy checked HitSample and RoundTrip with their tests.
Warning-as-error builds passed for Watch, Live, ALTAR_HIT and ALTAR_LOOP.
The two earlier capture manifests and regenerated replay plan matched.
The native runs used the linked binaries above.

## Separating the visible reaction from gameplay

**Read.** Same 19115871 image as above. The byte at +0x12 of the
112-byte input becomes +0x2D of the pawn event (0x14472D6D2–0x14472D6D7).
With zero, the attacker's 0x14485DB0D–0x14485DB11 skips to 0x14485E381.
The victim's 0x14485E5B8 takes the state-only path via 0x14485E674
and jumps over push at 0x14485E694. With one the attacker can enter
reaction and the victim can enter push at 0x14485E699. The attacker
also checks ignored tags at 0x14485DB17 and magnitude at 0x14485DB9B.
**Derived.** The previous magnitude-only event missed a necessary
branch. Changing that byte on the shared event opens both paths.

**Read.** Ordinary melee at 0x14485E204 calls 0x1448542C0 with victim,
scratch buffer and attacker. Point, normal and direction are at +0,
+0x18 and +0x30 (writes at 0x14485490C, 0x144854D12 and 0x144854D29).
0x14485E2D3 obtains a weapon tag from attacker+0x7D8 via 0x1448BB6C0.
0x14485E2D8–0x14485E36B constructs a 72-byte cue, matching the fields
at 0x147D10560–0x147D10720. Point, direction, attacker and tag start
at +0, +0x18, +0x30 and +0x38. Flags start at +0x40. Magnitude and
normal are separate arguments to 0x144865960. This function can request
vocalization (0x1448659DD or 0x1448659FE–0x144865A14), walks listeners
on victim+0xAA8 at 0x144865A19–0x144865A7D, then calls the distinct
pawn OnHitReaction at 0x144865AAB → 0x1446B70F0 (name at 0x147CF05C0,
0x140B1CC06). Only the cue goes to the listeners.

**Read.** 0x1447CFC4D stores the pawn at animation instance+0x348.
0x1447D03D7 and 0x1447D0446 bind 0x1447C6758 at pawn+0xAA8 via
0x142AFE530. The listener table 0x14734C0A0 at 0x142AFE599, weak
reference at +0x18 and thunk at +0x20 match 0x144865A59's call
through slot +0x60 → 0x142931EF0. At 0x142931F04 the weak reference
resolves via 0x141126290. 0x142931F28 invokes the thunk, which jumps
through +0x398. The procedural implementation 0x1447D9780 can defer work
or skip the state write at 0x1447D9B77 when the gain check at
0x1447D9B40 fails. A call alone does not establish a rendered pose.

**Measured.** In [the split tests](../tools/re/altar/pose-evidence.md),
the listener path alone produced 57.64° and 77.86° peak joint changes.
The separate pawn event produced 4.55° to 6.85° in the same scene.
The direct receiver below uses only the listener path.

### A direct listener cue after a real decision

**Read.** In [the private receiver](../tools/re/altar/PlayCue.inl)
the existing sender 0x14659ADE0 queues a different callback and 112
bytes of local data. 0x14659B0BB–0x14659B124 installs table 0x148619530,
callback +0x18 and the two entries. Slot +8 → 0x1465AC2A0 copies the
payload and calls through +0x18 at 0x1465AC32A. The private callback
does not send 0x14472D390, call the general pawn event or send a
position. It visits the two checked slots in reverse order and calls only live
listeners using the same point, direction and tag helpers. Only ordinary
non-power melee is represented. No damage field enters this cue.

**Read.** The revised timer checks the held pair and currently observed
local generations and publishes a one-use swing number. An observed
invalidation or release cancels pending delivery. Only the queued
callback can claim it. GameThread checks the two entry backlinks,
hosts, active flags, listener identities and weak animation owners.
It does not run a TES lookup or read the timer's mutable bindings.
**Unverified.** An unload and reuse fully between timer samples
can evade invalidation despite the atomic claim. A later submission
can supersede a pending one. Neither this single-swing experiment nor
the debugger's contact suppression is a production integration.

**Measured.** Trial 5 used separate threads but required two live
listeners. One queue stop, no invocation, 7.14° peak. Piner moved
through 113 positions with unchanged HP. **Unverified.** Which guard
refused this specific submission. **Measured.** Trial 6 resolved
both slots. The first weak reference was null. The second resolved
to 0xF73D0BA0, owned through its outer mesh by Valen (0xC514EEF0).
**Read.** 0x142E2C4C0 follows outer+0xA8. The revised receiver skips
expired slots and refuses a live listener owned by another pawn.

**Measured.** Trial 6, session 962757608, tools 58c860c plus private
logging. No presentation stepping. The debugger still isolated the
two real retail contacts. The first expired (1664 → 1853). No native
attack, queue or listener. Swing 2 issued at 1957, pending at 1987,
applied at 2000 (16 → 9.055) and settled at 2049 with 15 HP at
(356.702, 491.992, −153.901). Repeating the report at 2111 returned
the same decision, attack count one. Exactly one queue stop at
16471482, Windows thread 460 versus timer 1360. One listener passed
0x1447C6758 on that thread, weapon tag 0x1234B, flags zero, actual
slot +0x398 = 0x1447D94F0. No second invocation or 0x14485EBAC stop.
Event-impact shows the torso and head leaning sideways. Joint 286
turned 70.02° with a maximum joint displacement of 46.784 across
the skeleton. Over 234 held samples the UE root stayed
(501.491, −731.520, −123.215), retail XYZ (351, 512, −147.832),
HP 16, modifier zero, player HP 193.075211 and Piner HP 122.

**Read.** This is VHitReactionKeyframeAnimInstance (0x14464F206,
0x14464F227 → 0x144651410, table 0x147C57018 at 0x144651432).
Its state write is 0x1447D9745, separate from the procedural one.
**Derived.** The private path demonstrates visible recoil without
local damage or translation on this pair. Keep the confirmed pose
separate from any authoritative position update. **Unverified.**
Other skeletons, a named clip, simultaneous cues, secondary scripts
and movement between samples. See [private checks and hashes](../tools/re/altar/pose-evidence.md).

## Damage during the cell transition

**Read.** The relevant path starts in UE. 0x144869647 reads movement
component velocity Z at pawn+0x770 → +0xE0 (alternate source at
0x14486963B). 0x144869656 negates it. Subject to the state tests at
0x144869670–0x144869683, 0x144869685 compares it to FallVelocityMin.
0x144869696 adds to the component's +0x11A4 timer. Some branches
clear or retain it. On the send branch, 0x144869713–0x144869741 queues
Send_Fall_Damage_Timer (0x147D75F70) with that float, the entry via
+0x7B8 → +0x120 and callback 0x146556090. 0x14486974D clears it.

**Read.** After the entry check and cast, the bundled engine rejects
times below the setting returned at 0x144593610 (+0x268). For an
unmounted actor 0x14655616A–0x1465561DE multiplies
`(FallTimeBase + FallTimeMult * timer)` by
`(FallDamageBase + FallDamageMult * AV26 / 100)`. See getters at
0x1445935C0, 0x144593660, 0x1445934D0 and 0x144593520, metadata
0x147AF95C8–0x147AF96A8 and slot +0x458 → 0x1465AE0F0.
Rank >= 4 can apply a further factor at 0x1465561D3. Guards at
0x1465561F6–0x146556227 can prevent dispatch. At 0x146556268 it
calls +0x4B0 → 0x1465A84F0 with no attacker (R9=0), joining the
earlier health path at 0x1465A86C1. For the player the distinct
+0x5B8 → 0x1465F7940 updates +0x6B4 at 0x1465F7A70. For an NPC's
first process modifier see 0x146883E6B above. [The bounded test](../tools/re/altar/fall.py)
runs the actual consumer with synthetic getter values and stops
before damage. It exercises threshold equality, skill scaling, rank
and two refusal branches. The synthetic values are not game settings.

**Measured.** Trial 7, session 2412056035, retail only. No attack,
timer hold, source or packet. Valen and Piner read 16 and 122 HP
before leaving (16683355) and after two returns (16713354 and
16734859). The observed generations advanced 1 → 2 → 3. On the third
departure the player reached Z −1180.638 in ImperialDungeon01 at
16740252. The last row, 16741657, had the new room and epoch 4
but both player and target generations zero. No monitored fall
dispatch before a retail crash. The crash report lists a read at
0x20, PC 0x143322D6F, returns 0x14470594E and 0x144590DBB.

**Derived.** The crashing detach used a null receiver. See the
[stack and call path](../tools/re/altar/pose-evidence.md#the-two-detach-failures).
Its connection to the vertical excursion is **unverified**.

**Measured.** Trial 8, session 1189913599, same retail-only setup.
On the second departure the player fell in ImperialDungeon01,
sampled Z −2703.518 at 17017671. At the stop labelled by that last
sample, Z was already −79.092. GameThread 474410 sent 1.954980
from movement+0x11A4 at 0x144869741. Main 474794 used the same
entry 0x5178B3C8 and no attacker at 0x146556268. Damage 161.872360
reached 0x1465A84F0. At 0x1465A86C1 AV 8 received −161.872360 via
0x1465F7940. HP was 201 before departure and 51.733429 at the
first valid return sample (17029691). The sampler gates player HP
outside the test cell. Recovery is visible on reentry. These two
samples cannot measure the immediate loss.

**Measured.** On the next return the controller was idle, both cell
IDs correct and Valen linked. At 17067973 Valen and the player still
reached Z −2165.346 and −2167.640. No additional timer was sent
before leaving again. A second crash had the same read at 0x20 and
the same top three frames. **Derived.** The current link and idle
checks alone are insufficient to resume play or change cell safely.
Falling and a damage dispatch are separate observations.

**Measured.** Trial 9, session 482347088. Two more player sends
in ImperialDungeon01 reached the same callback, no attacker, and
the same AV 8 call. Timer 1.958180 → −162.137283 at 17304950,
1.958642 → −162.175537 at 17353751. At 17347454, before the latter
departure, Valen and Piner still read 16 and 122. The driver stopped
further changes after the second fall. The sampler gates player HP
outside Weynon. No inference about final HP or death. See the
[capture checks](../tools/re/altar/test_fall_capture.py) at 051d84b.

**Derived.** The player took local fall damage without an attack,
freeze or reply. The earlier round-trip trial 2 is consistent with
the same mechanism. **Unverified.** Its exact writer for Valen and
Piner, whether the floor was absent, and the role of streaming,
collision and timer reset order. None of the three traced player
falls proves a timed landing for either NPC. Next, observe floor
queries, collision registration and movement state from map attach
through the first supported update for each actor. Trace the timer
and the actual modifier write on that same return.

**Derived.** Keep fall decisions with Viblivion too. Invalidate
the old binding on exit, keep presentation actors out of autonomous
movement while their destination is unready, and require explicit
world and floor readiness before applying a fresh authoritative
pose. The next isolation test must cover fall reports independently
of melee. A fixed delay, an HP restore and global fall immunity
would all obscure the fault or affect unrelated actors.

**Resolved on 2026-12-22.** The writer for Valen and Piner, the missing floor and
the order of events are measured in [the cell study](altar-cell.md). The cause
is a delayed release of the previous level change.
