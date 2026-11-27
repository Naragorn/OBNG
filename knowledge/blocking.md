# Blocking: the hit handler's block path, and what stops a blow whole

Status: knowledge, written 2026-10-25 from OBVR (`../OBVR`: `src/game/ParryLogic.h`, `src/game/Parry.cpp`,
`src/game/BlockCone.cpp`, docs/combat-comfort-spec.md "How vanilla decides a block",
docs/weapon-collision-spec.md sections 11 and 22). OBVR parries by touch: the player's blade, shield or
torch meeting an attacker's blade in their swing. None of it is built in OBNG.

Marks: **read** = read in Oblivion.exe 1.2.0.416 (objdump, dumpbin), **measured** = measured in the game
(OBVR's hand-script harness), **derived** = follows from the two, **unverified** = not checked.

## The block in the hit handler 0x005FEBF0 (read)

The handler is a thiscall on the attacker (`edi`); the target is `esi`.

| Site | What | Answer |
|---|---|---|
| 0x005FF7DF | `call 005E5670`, thiscall(target): is the target in the Block action (6) | `al` |
| 0x005FF7F5..0x005FF824 | the target's process vtable +0xF8 (equipped shield) and +0xEC (equipped weapon) | `[esp+74h]` = blocking with neither: a hand-to-hand block |
| 0x005FF83E | `call 006131D0`, cdecl(target, attacker or the arrow, angle*): the attacker in front | `al` |
| 0x005FF84E..0x005FF879 | the same two slots again | `[esp+20h]` = a weapon and no shield: a weapon block |
| 0x005FF87E | `cmp byte [esp+74h], 0` / `je 005FF894` | not hand to hand: to the share |
| 0x005FF885..0x005FF892 | `[esp+2Ch]` (the attacker's equipped weapon's form, set at 0x005FEFA9) or `ebp` (an arrow) | either: `fldz`, nothing blocked |
| 0x005FF8A0 | `call 005F4880`(weapon block, hand to hand): the item factor | st0 |
| 0x005FF8C7 | `call 005474A0`, cdecl(Block 0x0F, Luck 7, the factor, two flags): the share blocked | st0 |

The share is min(fBlockMax 0.75, (base + mult x the luck-modified Block / 100) x item x the fatigue factor);
the item is 1 with a shield, fBlockAmountWeaponMult (0.5) with a weapon and no shield, and
fBlockAmountHandToHandMult with neither (combat-comfort-spec). A blow is never stopped whole in vanilla,
and a hand-to-hand block against a weapon or an arrow stops nothing (UESP, Oblivion:Block).

- A torch is neither a shield nor a weapon (read: it is the process's light, vtable +0xF0), so a player
  with a torch and bare fists blocks hand to hand. Derived: in vanilla, such a block stops nothing against
  an armed attacker.

## What OBVR changes (read in its code)

- The block check answers yes for the player while a parried attacker's blow is in its 0.8 s window, or
  while the off hand holds the attacker by the head, neck or weapon arm.
- The cone answers "in front" for that attacker, and "not in front" for any other attacker during the
  forced block.
- The share is 1 for a stopped blow, with ParryStopsAll on.
- Since 2026-10-25 the compare at 0x005FF87E goes through an 18-byte stub. With a stopped blow it answers
  "equal", so the handler goes on to the share; otherwise it compares the handler's own byte, one return
  address further down the stack. Without the stub, a stopped blow at a player with no weapon and no
  shield equipped landed whole against an armed attacker. That held for the torch with the fists, and for
  someone held while the weapon slot is empty (derived from the read above; the harness runs are in
  OBVR's weapon-collision-spec section 22).

## Measured (OBVR harness, 2026-10-25, torch-parry.txt and torch-parry-sword.txt)

- Nothing in the weapon slot, a torch in the left hand, an armed bandit: one blow parried by the torch,
  and with the stub "blocked 1.00 of it". The engine's own share for it was 0.01, at Block 10. The share
  function was reached, which a hand-to-hand block against a weapon never does without the stub.
- With a sword equipped, four blows were parried by the torch, each stopped whole the same way.
- Torch02's shaft as read off its model: 368 vertices, 47.9 units along the hand's y axis.

## For OBNG (derived)

The block is three questions asked in one function, each answered from a different place: the action,
the facing, and the item via two virtual calls. A stopped blow has no way in except through all three.
A block should take one answer from whatever met the blow: the item, its share, and the reaction. Whether
an attacker was parried belongs to the contact, not to the target's action.

## Who else asks the Block action (read 2026-11-27, rea-all decompile; OBVR's shield by contact)

- 0x005E5670 is only `process(+0x58)->vtable+0x2D0() == 6` - the current action is Block. Nothing else of
  the action is asked there (read, 0x5e5670.c).
- The hit handler asks it twice: at 0x005FF7DF (the block, rerouted by OBVR) and again in the wear branch
  after the damage - `!flag13(item) || (blocking && level(Block AV 0x0F) < 2)` damages the item that
  0x005E5A00 picks (a random armour slot loop) through the target's vtable +0x2C4 (read; which item a
  held shield block wears, and what flag 13 is, are not read - unverified). A block forced at the first
  call is "not blocking" at the second (derived).
- The projectile impact 0x0060A640 asks Block, a shield (process vtable +0xF8(1)) and the cone 0x006131D0
  to pick the shield's impact effect (`0x008AFB50(..., 7)`) over the body's (read; the effect's meaning
  from the arguments only - unverified).
- Other callers, not read further: 0x005F4AE0 (stores the answer at +0x49 of a struct from vtable
  +0x330), 0x00603CA0 and 0x00615420 (the action's own update; 0x00615420 runs only for action 6),
  0x006189E0 to 0x006231E0 (combat AI), 0x0063D0C0, 0x00671620.
- OBVR (2026-11-27, `[Hands] ShieldBlockByContact`): with a shield read as a disc, nothing holds Block;
  the first call is forced for the player at every blow and the cone answers from the disc's place
  against the attacker's blade or body (Blade & Sorcery's rule: no block state). What that loses is the
  list above (derived).

For OBNG (derived): the Block action is a state other systems poll - movement pace, AI, wear, the
projectile's effect. A contact-based block (B&S) has no such state; a modern engine would let the
contact publish a "blocked" event with the item and the share, and let the AI and the effects listen to
that instead of polling an action.

## The projectile's impact with an actor, 0x0060A640 (read 2026-11-27, dumpbin + rea-all 0x60a640.c, 0x60d950.c, 0x8afb50.c)

- Called from the Havok contact callback 0x0060D950 (a projectile's body against an actor's): thiscall, ecx
  the projectile; [ebp+8] the contact point in game units (scaled by 1/7, 0.14287673, for the effect),
  [ebp+0Ch] the normal, [ebp+10h] the actor (read).
- It allocates the projectile's hit record (0x54 bytes at projectile+0x5C: kind 0 an actor, the point +4,
  the normal +0x10, the target +0x28, the node the arrow hangs on +0x2C, its local turn +0x30) and sets the
  state +0x60 to 1 (read). It never calls the hit handler: the blow comes later, through the shooter's
  AttackHandling 0x005FEBF0 (derived from OBVR's earlier reading).
- A ray of 512 units along the projectile's axis refines the point and reads the material struck
  (0x00609DF0, 0x00480340) (read; what the ray is cast against is unverified).
- Shield or body: `call 005E5670` at 0x0060AD01 (Block action), the process's shield (vtable +0xF8(1)), the
  cone 0x006131D0(target, projectile, 0) at 0x0060AD25, the point's z >= target z + height/2 (0x005E0660):
  all yes - 0x008AFB50(root, 7), the first node whose collision filter has 7 in bits 8-12; else 0x008AFD70,
  the node nearest the point (read). Both meet at 0x0060AD8B (al, edi = the point). That part 7 is the left
  hand is unverified (Bethesda's ragdoll part list, not read).
- Then 0x006088F0 (the impact's effect, with the node), and for a node of a hard material (a switch over
  0, 3, 5, 10, 11, 13, 15, 18, 20, 25, 26, 28, 30) 0x00608DA0 instead of hanging (derived: a bounce).
- OBVR (2026-11-27): the call at 0x0060AD01 goes through a stub that judges the arrow against the
  player's shield disc (the point on it, or the segment from the projectile's position to the point
  crossing it) and jumps to the shield's branch (0x0060AD80) or the body's (0x0060AD84); the verdict is kept
  per projectile and the hit handler's cone takes it for the same arrow.

For OBNG (derived): the shield decision for a projectile is made twice in vanilla - once for where the arrow
hangs (this function), once for the damage (the hit handler) - from the same four questions asked at two
times. A modern engine decides the contact once, with the collider actually struck (the shield's own
collider, not a ragdoll part number found by search), and hands the result to both the effect and the
damage.

## The wear after a blow, and its Block check (read 2026-11-27, dumpbin 0x005FFB9D..0x005FFC6D)

- The damage left after a block: 0x005FFBA1..0x005FFBDB take the blow's damage less the blocked share
  ([esp+30h] the share; [esp+34h] the damage that lands, clamped at 0) (read).
- No wear on a creature: 0x005FFBEF `cmp byte [base+4], 24h` (the target's base form type) skips it (read;
  0x24 being the creature type is unverified).
- No wear when nothing lands: 0x005FFBF9..0x005FFC13 (read).
- The item: 0x005E5A00 (ecx = esi, the target) picks one of the target's equipped armour pieces at random -
  `rand % 100` against running sums of game settings (DAT_00B36EC8, DAT_00B36EB8, DAT_00B36EC0, DAT_00B36ED0,
  ... - the slots' chances), each slot's item through 0x00486790(slot, 1) (read; which setting is which slot
  unverified).
- The gate: `[item+8]+0x64` (the form's biped model, its slot mask at +0x68) tested for bit 13 by 0x00468FF0
  (read); bit 13 is the shield slot in xOBSE's biped slot list (from memory, not re-read). Not the shield:
  the piece is worn by the damage that landed (target vtable +0x2C4(item, damage, 0)). The shield: worn only
  when `call 005E5670` at 0x005FFC3F with ecx = EDI says blocking AND 0x005F23B0(0x0F) on EDI (the Block
  skill's mastery) is under 2 (read).
- EDI is the handler's `this`, the ATTACKER (OBVR's reading: the cone at 0x005FF83E gets [esp+20h] = the
  arrow if any else EDI as its attacker; ESI is the target, the first block check's ecx) (read). So the
  target's shield is worn only when the attacker is blocking below Journeyman Block - the attacker's state
  decides the defender's shield wear (derived; looks like a vanilla slip of register, not confirmed).
- For OBVR: a block forced at 0x005FF7DF changes nothing here - the second check never asks the player as
  the target, and the wear's amount is the damage after the block's share, which the forced block applies
  as a held one does (derived).

For OBNG (derived): wear should follow the contact - the item that took the blow (the shield or the blade
that stopped it, or the armour piece where it landed) loses condition by what it absorbed, by the
defender's skill; not a random slot and never the attacker's block state.
