# Combat AI and blocking: who asks "is this actor blocking", and what the answer changes

Status: knowledge, written 2026-11-27 for OBVR's block by contact (`[Hands] ShieldBlockByContact`: the
player's Block action is no longer held while guarding; the hit handler and the projectile impact are
answered per blow). Read-only study; nothing built in OBNG or OBVR from it. Companion to `blocking.md`
(the hit handler's block path) and `player-movement-pace.md` (the walk).

Marks: **read** = read in Oblivion.exe 1.2.0.416 (dumpbin disassembly, the rea-all Ghidra decompile,
bytes read from the file), **derived** = follows from what was read, **unverified** = a name or meaning
not checked against the code (most of them from xOBSE's headers or the CS wiki).

Sources: `../OBNG/re/export/rea-all/functions/0x*.c`; dumpbin `/disasm` of each function named below;
a byte scan of `.text` for every `E8`/`E9` rel32 that lands on 0x005E5670 (27 sites, all listed here);
GMST names from their constructor calls (`push value; push name; mov ecx,setting; call 0x00419A70`).
Nothing was measured in the game for this file.

## The question and its helpers (read)

- **0x005E5670** "is blocking": thiscall(actor), `process(+0x58)->vtable+0x2D0() == 6`. Action 6 is
  Block (OBVR GameAddresses.h kAction list: Attack 2, AttackFollowThrough 3, AttackBow 4,
  AttackBowArrowAttached 5, Block 6; Recoil 7 and Stagger 8 by xOBSE's enum - unverified).
- 0x005E5640 "is attacking": action 2..5. 0x005E0EE0 returns the action itself (-1 without a process).
- **0x005F4AE0** SetBlocking(bool): thiscall(actor). `true` starts the Block action (0x005EFFD0(6, ..))
  with animation group 0x1B; `false` ends it (action -1; for the player also 0x0065D750(1)). Either way
  it mirrors the result into the combat controller's byte **+0x49** ("this actor blocks").
- **The combat controller** is the actor's vtable +0x330: 0x005E6190 for Character and Creature returns
  the process's package (+0x58 -> +0x08) when its type byte (+0x20) is 0x0C (the combat package), else 0.
  **The player's +0x330 is 0x006F7070: `xor eax,eax; ret`** - the player never has one (read; vtables
  0x00A73A0C player, 0x00A6FC9C character, 0x00A710F4 creature).
- Inside the controller (`this` of every 0x0061xxxx/0x0062xxxx function below): +0x3C the actor; +0x40
  the target list, **0x006135F0** returns its first live entry (the target); +0x44 the clock; +0x49 the
  own-block mirror; +0x6C the mode (switch in the update at 0x006248xx..0x00624Cxx); +0x70 the
  maneuver; +0x74/+0x78 the decision state and the previous one (1 block, 2 hold, 3 decide).

## Every call of 0x005E5670 (read)

"NPC" = any actor with a combat controller (NPCs and creatures). "Self" = the actor asks about itself.

| Call | Function (what it is) | Who is asked (ecx) | What the answer changes |
|---|---|---|---|
| 0x00524832 | 0x00524660 (Ghidra missed it; `sub esp,214h`, `ret 14h`): activation / talk to an actor (esi = the one activated) | **the player**: `mov ecx,[0x00B333C4]` | If the activated actor's running package (process vtable +0x184) is type 0x10 (0x005E6CD0) and its controller targets the player (0x00613670): player blocking -> the message `sNoTalkFleeing` (" is fleeing for their life."); not blocking -> on to 0x00524846. Without a controller or with another target the message comes regardless. Meaning of type 0x10 (flee) unverified. |
| 0x005F4B22, 0x005F4BBE | 0x005F4AE0 SetBlocking | self (`mov ecx,esi`, esi = this) | Only mirrored into controller +0x49. For the player nothing (no controller). |
| 0x005FF7DF | 0x005FEBF0 hit handler (this = attacker edi, target esi) | **the target** (`mov ecx,esi`) | The block itself (`blocking.md`). OBVR reroutes it. |
| 0x005FFC3F | 0x005FEBF0, the wear branch | **the attacker** (`mov ecx,edi`; edi = this from 0x005FEC3B, never reassigned; esi = the target from 0x005FF005/0x005FF01A) | After 0x005E5A00 picks an item of the target (esi) and its form passes flag 0x0D (0x00468FF0): the item is damaged (target vtable +0x2C4) unless the attacker blocks with Block (0x0F) at Journeyman or more (0x005F23B0 >= 2). Not asked about the struck player. What the item and the flag are is unverified. This corrects `blocking.md`, which reads it as the target. |
| 0x00603F9D | 0x00603CA0 the actor's per-frame update | self (ebp = this); skipped for the player (`cmp ebp,[0x00B333C4]; je`) | An NPC not in combat (vtable +0x334(1) false) and not running package type 8 stops blocking. |
| 0x0060AD01 | 0x0060A640 projectile impact | the target | The shield's or the body's impact node (`blocking.md`). OBVR reroutes it. |
| 0x0061542C | 0x00615420, maneuver 6 update | self ([esi+3Ch]) | Ends the NPC's own block, then its timer. |
| **0x00618B06** | **0x006189E0** attack decision, the one without a block choice (called from 0x00621475/0x00621497 when the maneuver passes 0x00612690, the second time with the item at +0x80) | **the target**: `call 006135F0; mov ecx,eax` | Becomes argument 8 ("target blocks") of the attack chance 0x00546800 at 0x00618C51 (see below). The second chance at 0x00618CEF (the item at +0x80, skill via 0x00415360 - a spell, derived) passes 0. |
| 0x00619363, 0x0061936F, 0x0061939F | 0x006191B0 "keep blocking?" (state 1) | self ([esi+3Ch]) | Stops the NPC's own block (5% a tick when the target does not attack, at once when the target is down, follows through, or its controller's +0x49 is set). |
| 0x0061965C, 0x0061975C | 0x00619640 maneuver 5, the yield ("%.20s wants to yield to %.20s!") | self | Stops its own block before yielding / after. |
| 0x0061C18A | 0x0061C130 controller destructor (vtable 0x00A70A14) | self | Stops its own block. |
| 0x0061C560 | 0x0061C550 state-1 update | self | Not blocking any more -> state 3; target in Recoil (7) -> stop and attack (0x006213D0). |
| 0x0061DBDA | 0x0061DB00 target removed / switched ("%.20s is now fighting %s!") | self | Stops its own block. |
| **0x0061E6F0** | **0x0061E5A0** attack while closing in (only caller 0x006239B6 in mode 4, the approach: 0x00623480) | **the target** (`call 006135F0; mov ecx,eax`) | Argument 8 of the attack chance at 0x0061E7BB. Gate first: the actor faces the target (0x006131D0), `rand%100 < style vtable +0x160` (style +0x88, by xOBSE's layout the rushing attack chance - unverified). Then it attacks (0x00612BD0) only if the attack chance beats its own block chance (0x00546D40) and the rest. |
| **0x00620414** | **0x00620290** the melee decision: attack, block or hold (callers 0x00620CFD, 0x00621456) | **the target** (`call 006135F0; mov ecx,eax`) | Argument 8 of the attack chance at 0x006204E4. The second chance at 0x00620584 (the item at +0x7C) passes 0. |
| 0x00620FBE | 0x00620E80 mode 8 update | self | Stops its own block. |
| 0x0062340C | 0x006231E0 mode 0x0C update | self (edi = [esi+3Ch]) | Stops its own block. |
| 0x0062378D | 0x00623480 mode 4 update (approach; "pathing failed, entering combat alert state.") | self (ebp = [esi+3Ch]) | Stops its own block. |
| 0x00623EBF | 0x00623C00 mode 0 update | self | Own +0x49 set -> stop its block, state 3. |
| 0x0063D61B, 0x0063E2AD, 0x0063E2D1 | 0x0063D0C0 a process's package procedure (switch on process +0xE0) | self (edi = the actor, the argument) | Case 3 starts blocking when the package's target has flag 0x0D and the actor does not block yet; 0x0063E2AD starts an attack (0x005F48D0) only when not blocking; 0x0063E2D1 stops the block. Package-driven NPCs, not combat. |
| 0x006729F3 | 0x00671620 the player's control handler, the jump | the player (ebx = this) | Block control held (0x00403520(6,0)): Acrobatics Journeyman or more (0x005F23B0(0x1A) >= 2) and a direction -> the dodge (0x005F5050); else **in the Block action -> no jump**; else jump (vtable +0x1B8). Control not held: jump without asking. |

### The attack chance and its "target blocks" argument (read)

`0x00546800` is cdecl, 8 arguments (`add esp,20h` at all five callers):

`chance = (style.attackChance(+0x3D) + b5 + b6 + b7 + skillMod) x (p4 ? UnderAttackMult : NotUnderAttackMult)`,
then `x AttackDuringBlockMult` when p8.

- p1 the style (Actor::GetCombatStyle 0x005E0F50); p2 the weapon's skill value (0x00613780: vtable
  +0x284 GetActorValue of the weapon's skill, Hand to Hand 0x11 without); p3 Luck (+0x284(7));
  0x00547B90(p2, p3) is the luck-modified skill; skillMod = that / 100 x style 0x004AA030 + 0x004AA070
  (advanced +0x38 / +0x3C, defaults `fAIDefaultAttackSkillMult` 0xB35710, AttackSkillBase).
- p4 "under attack" (the target attacks, 0x005E5640) picks 0x004AA0B0 (advanced +0x40,
  `fAIDefaultAttackDuringAttackMult` 0xB35718) or 0x004AA130 (+0x44, AttackNoAttackMult 0xB35728).
- p5/p6/p7 add the style's +0x48/+0x40/+0x44 floats (vtable +0x118/+0x110/+0x114). p6 = the target in
  Recoil or Stagger (action 7 or 8), p7 = the target knocked (vtable +0x19C = 0x005E04F0, process
  +0x2E4 != 0). The CS names (recoil/stagger bonus, unconscious bonus, hand-to-hand bonus) follow
  xOBSE's TESCombatStyle layout and the defaults `fAIDefaultAttackDuringRecoilStaggerBonus` (0xB355F8)
  and `...UnconsciousBonus` (0xB35600) - unverified which float is which.
- **p8 "the target blocks" multiplies by 0x004AA0F0**: the style's advanced data +0x48 if it has one
  (vtable +0x16C(1) and +0x94), else the setting at 0xB35720, **`fAIDefaultAttackDuringBlockMult`,
  default 0.5** (constructor at 0x009E0FE0 pushes the float at 0x00A3D65C = 0.5). 0x004AA0F0 is called
  only from 0x005468EC (and 0x004AC623/0x004AC62E, outside combat - not read). Oblivion.esm holds no
  record of that name (the string does not occur in it); styles with advanced data (CSAD) may set their
  own - not read; other plugins - not checked.
- What follows the chance (0x00620290, read): a roll of `rand % 100` (0x009828C0 the divisor) against
  attack, block (0x00546D40: style block chance +0x3C, Block skill, Luck, x
  BlockUnderAttack/NoAttack, x `fBlockScoreNoShieldMult` 0xB36F10 without a shield) and the rest:
  attack -> 0x0061F8F0 picks the attack, 0x00612BD0 starts it; block -> SetBlocking(1), state 1; else
  hold (state 2) for `0x00546B20(style hold min, max)` seconds (OBVR's AttackTempo detours this draw).

## The walk of a blocking actor (read) - the site to leave alone

- **0x005FDBC6 in 0x005FCAB0** (the attack/animation update, OBVR's `kAttackUpdate`, called for the
  player at 0x00672E0D): `if action == 6 && movementFlags(process +0x2C0) & 0x200 { +0x2C4(0x200, 0);
  +0x2C4(0x100, 1) }` - run cleared, walk set. It reads the action through the process vtable +0x2D0
  directly, not through 0x005E5670, so the byte scan above does not list it.
- Derived: it runs after SetMovementFlags (0x006725A5) and before UpdateMovement (0x00672EFD) in the
  same frame, so a blocking player moves at the walk speed (0x00547C00) - which fits the walk measured
  in `player-movement-pace.md` (107 units a second, the character's walk 114.5). That this site and no
  other caused that measurement is not measured.

## Other readers of the Block action (read, not through 0x005E5670)

Found by grepping the decompile for `+0x2d0))()` and 0x005E0EE0 compared with 6; a switch over the
action (jump tables) would not show, so this list may be incomplete.

- 0x004DC8F0 (the actor's 3D reset; Bip01 L ForearmTwist), 0x00612240, 0x005FC090/0x005FC2B0 (equip
  changes), 0x0065E960 (the player's attack input), 0x00660760, 0x0066CC40 (player): each ends a running
  block (SetBlocking(0) or action -1). Self only.
- 0x005F4AE0 itself, 0x005FCAB0 (also at its start: a Block action whose animation group is not 0x1B
  is reset), 0x0063D0C0 (an attack may start from action -1 or 6), 0x00671620 (the Block control
  pressed or released starts or ends the player's block).
- **The yield reads the control, not the action**: activating an NPC whose controller targets the
  player with the Block control held (0x00403520(6,0) at 0x00525249) asks it to accept the yield
  (vtable +0x370, then +0x36C ends the fight); for a creature the same control gives
  `sCreaturesDontYield` (0x0051D708). The fleeing case at 0x00524832 above is the only part of the
  talk path that asks the action.

## Which sites see the player's block (derived from the above)

1. **The NPC asks about its target** - three sites, one effect: the melee attack chance x 0.5 (default)
   while the target blocks. Ranked by how much they plausibly change a fight (frequency not measured):
   1. 0x00620414 in 0x00620290, the ordinary melee decision. Against a blocking player an NPC attacks
      about half as often; the lost share goes to its own block or to holds of 0.5-1.5 s.
   2. 0x00618B06 in 0x006189E0, the decision without a block choice (bow or spell users, derived from
      the second, spell-like chance). Its weapon attack chance halves; the lost share goes to holds.
   3. 0x0061E6F0 in 0x0061E5A0, the attack on the way in. It attacks less often when it reaches a
      blocking player (the halved chance must still beat its own block chance).
   4. 0x00524832, the talk path: only whether a fleeing NPC fighting the player answers with
      "is fleeing for their life". Not combat.
   - Not for the player: 0x006191B0 reads the *target's controller* +0x49, which the player never has.
     No site makes an NPC power-attack, circle, or feint because the target blocks. Where the block
     perks (iPerkBlockStaggerChance 0xB37238, iPerkBlockDisarmChance 0xB37230) are rolled was not
     read - presumably the hit handler's block path, which OBVR already answers (unverified).
2. **The blocking actor itself (the player)**:
   - Not wanted back: the walk (0x005FDBC6) and the refused jump (0x006729F3, only with the Block
     control held). Both follow the action, so they stay gone while the action is not set.
   - Possibly wanted: whatever the hit handler does with a block (the share, the Block skill use
     through 0x005F5B70 per `hit-reactions.md`) follows the forced answer at 0x005FF7DF and stays.
     Where the fFatigueBlock* settings (0xB37000, 0xB37008 for the skill pair) and the block perks are
     used was not read; if outside the hit handler, they are lost (unverified). The raise animation (group 0x1B) and any sound of raising
     the shield come from SetBlocking, which is no longer called - no other site gives them.
   - The wear call 0x005FFC3F asks the attacker; when the player is the one struck it does not see the
     player's block at all, forced or not.

## What OBVR would have to supply to answer the three AI sites honestly (derived)

- The question at each site is "does my target guard against me right now" - asked by one NPC about
  the player, once per decision tick, not per blow. An honest answer without the Block action: the
  player's shield disc (or a blade held across) stands between the asking NPC and the player's chest,
  i.e. the segment from the asker's chest or weapon to the player's chest crosses the disc - the same
  test ShieldBlockByContact already makes per blow, taken with the asker instead of a blade.
- The asker is at hand at all three calls: esi is the controller (`this`) at 0x00618B06, 0x00620414
  and 0x0061E6F0 (each preceded by `mov ecx,esi; call 006135F0`), so the asker is `[esi+3Ch]`; ecx is
  the target. A 5-byte call-site stub: save ecx, call 0x005E5670, and if it says no and ecx is the
  player, return OBVR's guard verdict for `[esi+3Ch]`. The answer is consumed only as argument 8 of
  0x00546800 at these sites (the byte is pushed once and not read again - read for 0x006189E0 from the
  stack offsets, derived for the other two).
- At 0x00524832 the asker is esi (the activated NPC); there the honest answer is "is the player's
  guard up" (the yield gesture), which OBVR's YieldDrive already gives by holding the Block control
  (OBVR memory note; not re-read in OBVR's code for this file).
- All run on the main thread inside the process manager's update (`threading.md`), so OBVR's
  per-frame guard state can be read without locks (derived).

## Recommendation (derived; nothing built)

- Answer the three AI sites (0x00620414, 0x00618B06, 0x0061E6F0) with one shared stub and one guard
  test. Cost: small - three 5-byte call patches, one pure decision unit (segment against disc, reusing
  the disc ShieldBlockByContact builds), its flow tests, and one harness scenario: a bandit against a
  player who guards with the shield versus one who does not, counting attack starts (OBVR logs every
  swing of anyone fighting the player). Model and effort for the build: Sonnet 5.5, medium (ordinary
  code on read addresses; the risk is in the feel, not the code).
- Risks: (1) the effect is the vanilla AI's halved attack rate while guarded - together with OBVR's
  EnemyAttackFrequency (default 100) and the slower attack tempo it may make guarded fights feel
  passive; whether it is wanted at all is a design call for the headset; (2) a guard held up all the
  time halves every attacker's rate, which a shield in VR makes easy - a cap (guard counted only while
  the disc faces that NPC) is part of the honest answer, not an extra; (3) the per-site stack reading
  for 0x00620290 and 0x0061E5A0 is derived, so the harness count is the proof.
- Leave: the walk (0x005FDBC6), the jump (0x006729F3), all self sites (they only end an NPC's own
  block), 0x0061542C/0x00603F9D (NPC only), the package procedure 0x0063D0C0. 0x00524832 needs no
  answer while OBVR's yield holds the Block control.

## What a modern engine does instead (derived, no source looked up)

The AI here polls a single defender state at decision time and scales one probability; there is no
notion of where the guard points. A contact-driven combat model (Blade & Sorcery's, OBVR's) would
publish the defender's guard as data - the guard's collider and which attackers it covers - and let
each attacker's decision read its own line to the target, the same query the hit uses. That keeps the
AI and the hit consistent, which the polled Block action cannot be once the block is decided per blow.

## A held NPC's movement flags, written from outside its update (measured, Walkers 2026-12-07)

Walkers roots a person a walker holds by clearing the step, walk and run bits of the movement flags (high
process +0x1FC) once a frame in xOBSE's task queue, as it does for the player. Traced per tick in a town fight
(Walkers' `[Grab] TraceHeld=1`, run `OblivionWalkers/artifacts/hand-script/grab-town/20261207-101144-slot1`,
Linux harness, no SteamVR; Walkers' docs/walkers-spec.md 4.29):

- **The combat AI writes the flags again before the actor moves.** In 170 of 524 traced ticks of held people
  the flags read 0x0101 (walk forward) or 0x0201 (run forward) at the next tick, though the tick before had
  cleared them; those ticks moved the person 1 to 13 units each. Derived: the AI's write (inside
  `Actor::Update`'s package step, `actor-frame-map.md`) comes after the task queue and before the movement, so
  a clear from outside the actor's update never reaches the movement. CombatController sets these modes at many
  sites (tes4decomp `CombatController.cpp`, `SetMoveMode(0x101/0x201/2/0x200, ...)`; read).
- **Without any step asked for the actor still moves.** With the flags at 0 a person kept the speed it had at
  the grab and slowed over about 0.7 s (25 to 40 units); a stagger (`sAnimAction` 8, high process +0x1F4)
  carried one about 70 units, up to 8.7 in a tick. So the flags are not the only input of NPC movement.
- **Putting the actor back each tick fights the engine** (DirectSetPos to a fixed spot from the task queue):
  a held bandit who attacked was found 6 to 7 units off the spot at every tick and put back every tick, where
  without it he stood still; the film's frame-to-frame change rose (40 to 73 frames over 0.1 % per 2 s film
  against 0 to 22). Derived: the controller is pushed back out (collision or the attack's own motion) inside
  the actor's update, after the task queue.

What a modern engine does instead (derived): a grab is a constraint in the physics step - the held body's
velocity from its own locomotion is zeroed or blended out by the constraint, collision still resolves, and the
animation's root motion is not applied while it holds. In Oblivion that place is the actor's movement step
(read since, below).

**The movement step (read in tes4decomp 2026-12-07, not yet in the shipped bytes).** `HighProcess::Move`
(0x0063C730) takes the animation's root motion for the frame (`Animation::GetDelta`), zeroes it while the
controller is stuck to someone, bends it for strafing by the move mode (+0x1FC), and hands it to the actor's
virtual `Move` (slot 0x6D): `Actor::Move` (0x005EFAE0) -> `MobileObject::Move` (0x0065AF30), which builds the
controller's MoveData (time, angle, displacement, move direction) and calls `bhkCharacterController::Move`. A
knocked-out or dead actor gets no root motion there (the bip transform instead). So an actor's self-propelled
step is one displacement in one call per frame; a hold that zeroes it there leaves collision and gravity to the
controller.

**Measured since (Walkers 4.31, 2026-12-08, `grab-town/20261208-122250-slot1` and `-122624-slot1`).**
Walkers wraps Character's vtable slot of `Actor::Move` (0x00A6FE50) and zeroes a held person's step there.
That alone did not hold it: with the step at zero and the move flags clear the person still moved 25 to 197
units a hold, all of it inside `Actor::Move` - the controller gives way to the actors pressing on it. So the
section above overstates the AI's part: most of a held person's drift in a crowd is that push. Taking the
position back right after the engine's Move (SetPos to the hold's spot, inside the actor's own update) holds
it within half a unit. The call of `Actor::PickAnimations` at 0x0063AD74 (`HighProcess::Update`'s last) rarely
sees step flags once the task queue clears them each frame: the combat controller writes them after it.

## An attack's root motion and how the engine cuts an attack (read and measured, Walkers 2026-12-07)

- **Only some attacks move the actor (measured in the KFs).** The zombie's (`meshes\creatures\zombie\`, read
  with pyffi from Oblivion - Meshes.bsa): HandToHandAttackForwardPower.kf carries Bip01 123 units forward by
  its "hit" key at 0.83 s and 139 by its end; HandToHandAttackBackPower.kf 59 back by its first hit, 166 by its
  end. Every other zombie attack (the special anims Left/Right, A/B/C, the power swings in place) has no Bip01
  translation at all; its NonAccum leans 3 to 13 units forward at the hit and comes back. A melee hit is
  decided at the "hit" key by reach and angle, not by contact, so an actor that lands a hit can stand well
  off its target (Walkers measured 31 to 91 units from the walker's shoulder to the point it grabbed).
- **Every attack plays in the right arm's section** (tes4decomp `TESAnimGroup.cpp`: AttackLeft, AttackRight,
  AttackPower, AttackForwardPower ... all `AGS_RIGHT_ARM`, 3), the creatures' whole-body KFs too.
- **`Actor::StopAttack` (0x005F8460; read in tes4decomp and the shipped decompile)** cuts an attack in action
  2..5 (attack, follow-through, bow drawn, arrow): `Animation::ClearGroup` (0x00470FC0, thiscall section, ease
  out in seconds) on sections 3 and 1 with an ease of 0, then the process's `SetAnimAction(-1, 0)` (virtual
  +0x2D8). ClearGroup deactivates the section's sequence (and its partner) over the ease and resets the
  section's group, next group and action (Animation +0x3C, +0x70, +0x48; the sequence at +0xA0; read in the
  shipped bytes). Walkers 4.30 does the same with an ease of 0.2 s to end a walker's swing where its hit
  grabbed; the measured effect is in Walkers' spec 4.30.

## Not read

- 0x0061E0F0 and 0x0061F8F0 (the attack pickers) beyond their arguments; whether either reads the
  target's action itself.
- Jump-table switches over the action (0x005FCAB0's, others): a case 6 there would not show in the grep.
- What the item and flag 0x0D in the wear branch are; whether package type 0x10 is the flee package.
- Which styles in Oblivion.esm carry advanced data with their own attack-during-block multiplier.
- How often 0x00620290, 0x006189E0 and 0x0061E5A0 run per NPC per second (the frequency that decides
  the ranking above); a harness count would settle it.
