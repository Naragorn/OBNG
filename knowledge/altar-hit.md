# One melee hit in Oblivion Remastered

2026-12-21 · Steam 19115871 · OBNG `6c5b33b` → diagnostics `32e88a1`
and [capture checks](../tools/re/altar/test_hit_capture.py) `d7202e0`.
Follow-up to [live movement](altar-live.md).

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
ready to run freely for a proxy. The experiment isolates one contact.
It does not yet show a confirmed Viblivion hit on a retail pawn.

| Step | Evidence in this build | Confidence |
|---|---|---|
| Swing and contact | **Measured** visible swing even on misses and suppression. UE detection 0x144864560 and sender 0x144865C50. | High for delivery. **Unverified** link inside the animation graph from query result to selection. |
| Damage | **Measured** TES weapon calculation 0x146823460 and handoff 0x1465A62D4. | High for this player, weapon and target. |
| Health | **Measured** AV 8 stores 0x146883E6B and 0x146883EA3, then ForceAV 0x146A0A7E3. | High. **Derived** script attribution from the actor's compiled block and matching runtime values. |
| Displacement | **Measured** UE 0x14485EBAC followed by a TES position write at 0x14658C62C. | High for the endpoints. **Unverified** exact contribution of each motion source. |
| Target response | **Measured** return 0x14472D390, paired host 0x14485E3C0 and visible change in the scene. | High for event delivery. **Unverified** exact pose driver. |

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
notify with a particular animation starting. The next animation check
needs the target instance and an animation update trace across frames,
including a comparison with the same delivery suppressed.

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
exactly-once effects. No authoritative Viblivion result was applied. A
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

**Derived.** For the next one-cell test, issue one swing ID in Viblivion.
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
