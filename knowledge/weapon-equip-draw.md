# Weapon equip and draw: when the weapon reaches the hand

Status: knowledge, written 2026-10-25 (probe and timings added the same day) from OBVR (`../OBVR`,
`src/game/WeaponTimeline.h`, `src/game/WeaponDrawSpeed.h`,
docs/free-weapons-spec.md 5.6). Nothing of it is built in OBNG.

Marks: **read** = read in Oblivion.exe 1.2.0.416 or the game's own files,
**measured** = measured in the game (OBVR's hand-script harness),
**derived** = follows from the two, **unverified** = not checked.

## The pipeline (read in OBVR's code, the engine parts as cited)

A weapon equipped while sheathed is first on the sheath. Drawing plays the
Equip animation group (group code 17; Unequip is 18, at TESAnimGroup +0x08),
and the weapon changes from the sheath to the hand at the group's **Attach**
text key; sheathing moves it back at **Detach**. The player's action stays
Equip or Unequip until the group's sequence is inactive again
(OBVR `WeaponDrawSpeed.h`, measured 2026-09-28).

The key names sit in Oblivion.exe's .rdata as "Attach" (0x00A527A8) and
"Detach" (0x00A527A0), referenced from a pointer table at 0x00B10928 and
0x00B1093C (read). The key handler TESAnimGroup 0x0051AF70 handles the sound
kinds 0 to 15 - 9 and 10 play the Equip and Unequip sounds, 14 and 15 the
horse's FSTHorseSoft and FSTHorseRide, 11 and 12 read a name or a number from
the key's own text - and no case of it reparents a weapon (read, Ghidra's
pseudo-code of 0x0051AF70). Where Attach is acted on was not found
(unverified).

## The authored times (read, pyffi on Oblivion - Meshes.bsa, 2026-10-25)

First-person files, `meshes/characters/_1stperson/`:

| File | Attach | Length | Other keys |
|---|---|---|---|
| onehandequip.kf | 0.300 s | 0.633 s | Enum: Equip at 0.300 |
| twohandequip.kf | 0.367 s | 0.933 s | Enum: Equip at 0.367 |
| staffequip.kf | 0.367 s | 0.933 s | |
| bowequip.kf | 0.500 s | 0.800 s | Enum: Equip at 0.500 |
| handtohandequip.kf | 0.100 s | 0.200 s | Blend: 6 at 0.033, Enum: Equip at 0.100 |

| File | Detach | Length | Other keys |
|---|---|---|---|
| onehandunequip.kf | 0.467 s | 0.867 s | Enum: Unequip at 0.200 |
| twohandunequip.kf | 0.267 s | 0.733 s | Enum: Unequip at 0.233 |

So at the game's speed a one-hander is out of sight between the sheath and
the hand for 0.3 s of animation plus the blend in (0.25 s for the fists,
measured 2026-09-28) - the draw is a wait by design (derived).

## For a VR or physics-first engine (derived)

A hand that takes a weapon from the world wants it in the hand the frame it
is taken. The engine's way - into the inventory, equip to the sheath, draw by
animation, attach at a key - costs about five to eight frames even with the
animation's time run ten times faster (OBVR: the Attach in the draw's third
frame at 0.12 s of animation a frame, measured in weapon-pull.txt
2026-10-25; the other frames are the equip shown and the ready click,
derived). OBNG should let an equip put the weapon straight on the hand's
node when the hand already holds it, and keep the draw animation for the
keyboard's ready key only.

## Equipping with the weapon out (measured 2026-10-25, OBVR harness)

- The fists out by the game's own draw, then a sword equipped by the
  console: the sword hangs on the hand in the same frame and no Equip group
  plays (weapon-equip-drawn-probe.txt, `[Debug] WeaponNodeTrace`).
- The weapon-out flag set by hand (HighProcess +0x114) with nothing drawn,
  then the equip: the engine plays the Equip group by itself at once, and
  the weapon still waits for the Attach key - 5 frames instead of 7. So the
  flag is not the whole "out" state; the fists' drawn idle is part of it
  (derived).
- The flag's accessors (read in the binary): HighProcess vtable 0x00A71814,
  MiddleHighProcess 0x00A72684; slot 0xBF 0x0064AD10 `mov al,[ecx+0x114];
  ret`, slot 0xC0 0x0064AD20 `mov al,[esp+4]; mov [ecx+0x114],al; ret 4`.
  xOBSE's numbering of the two is one lower.
- A sequence's text keys (read in 0x0051AF70 and xOBSE NiNodes.h):
  NiControllerSequence +0x20 is its NiTextKeyExtraData, which holds the key
  count at +0x0C and the keys at +0x10, eight bytes each - the time, then the
  text pointer at +4. OBVR moves a taken weapon's draw on to its Attach key
  in its first playing frame by this, and the weapon is on the hand 3 frames
  after the take (39 to 44 ms at 75 Hz, one-hander, claymore and bow alike).

## The release (measured 2026-10-25)

Unequip and drop in one frame (UnequipItem, then the player's RemoveItem
with the drop flag and a position): the weapon is off the hand's bone in
that frame and the dropped reference's model is loaded the next, its Havok
body with it - one frame with no weapon anywhere. A sheathe by the Unequip
group leaves the hand only at the Detach key: 9 frames at OBVR's ten-fold
draw speed.

## A model attached this frame has no world data yet (derived 2026-11-15, OBVR's log)

A weapon equipped while the weapon state is already Drawn (OBVR: the fists
up, then the claymore taken from the shoulder) has its model under the
first-person "Weapon" node in the same frame, with its local transforms as
authored - but its geometries' world transforms and the node's world bound
are not updated until the scene graph's next update. Read in OBVR.log of
2026-11-15 (line 11694): the same sword's 780 vertices, taken through each
geometry's world transform and back through the node's inverse, lay 1016
units from the node (78.6 in a later frame), about the camera's distance from
the world's origin, and "the bound's ball said 0.0". (derived: the new
geometries' world transforms still stood at the origin; the engine's attach
and update order is not read in the EXE - unverified)

For a rebuild: anything that reads a freshly attached model in the frame of
its attach must go through the local transforms from a node it trusts, or
wait for the update; a derived cache (world transform, bound) needs a
"valid since" the reader can ask.

## The engine's hang from the sheath to the hand (read and measured 2026-11-18, OBVR)

Read in Oblivion.exe 1.2.0.416: HighProcess's virtual +0x150 (0x00656270,
the same entry in MiddleHighProcess's vtable) is the hang - thiscall
(toHand, biped, animData, actor), ret 10h. It gets the hand's node (+0x118,
0x0064B110: HighProcess +0xFC "Weapon", or the left hand's "Torch" node
through +0x11C while byte +0xF4 is set - the bow) and the sheath's (+0x124),
takes the sheath's first child (NiNode GetAt 0x00405790) and AttachChild's
it (vtable +0x84) to the hand, sets its local turn by weapon type, then
calls into the anim data (0x00476410) and the actor (0x005EF9B0). HighProcess
+0x115 is the "on the hand" byte (setter +0x308 0x0064AD40); the re-hang
after a model change (slot +0x400, 0x00656C90) hangs by it. The node cache
0x006541A0: +0xFC Weapon, +0x100 Torch, +0x104 Bip01 L ForearmTwist, +0x108
sheath (Back/SideWeapon by type), +0x10C Quiver, +0x110 ArrowBone. The
player passes biped 0x006600D0 (+0x5C8 first person, +0x104 third) and anim
data 0x0065D750 (+0x5CC first, 0x004D8370 third).

Measured (OBVR harness): equip, set +0x115, call the hang for both persons
in the same frame - the weapon is on the hand in the take's frame (3 frames
before), and the engine plays no Equip group for it. A scabbard ("Scb", the
sheath's second child) stays on the hip. For a rebuild: the attach is one
call; the draw animation is optional.

## The hang back to the sheath (read and measured 2026-11-18, OBVR)

The same hang with toHand 0 takes the hand node's first child onto the sheath
(0x00656270 at 0x0065630C; nothing on the hand, nothing done at 0x00656345)
[R]. Called with the on-hand byte +0x115 cleared in the frame a weapon is let
go at a holster, first and third person, the weapon is off the hand in that
frame (it was 7 frames later, at the Unequip group's Detach key) and the
group's own hang at Detach finds the hand empty [M, OBVR
weapon-release-holster.txt]. For a rebuild: the sheathe, like the draw, is
one call; the animation is optional.

### Correction 2026-11-22: the hang back before the Unequip makes the engine draw again (read and seen, OBVR)

[R] The actor's anim update 0x005FCAB0 (re/export/rea-all/functions/0x5fcab0.c,
lines 585-600): the weapon out (HighProcess +0x114) but not on the hand
(+0x115) with no action running (-1) plays group 0x11 Equip. Clearing +0x115
and hanging the weapon on the sheath in the let go's frame, before the
Unequip action has begun (the 2026-11-18 measurement above), leaves exactly
that state for a frame: the engine answers with a draw.
[M, Nadi's Windows run 2026-11-22, OBVR.log] every holstering: hung back in
the let go's frame, then the Equip ("the draw animation's time runs 10x
faster"), only then the ready click and the sheathe - seen as "equipped,
then put away over several seconds". On 2026-11-16, without the early hang,
the sheathe was done in 0.13-0.15 s with no draw.
OBVR now hangs it back the frame the player's action reads the Unequip (1),
when neither branch of the rule fires (game/WeaponRelease.h StepSheathHang)
[D from the rule; not yet run in the game].
For a rebuild: "out" and "on the hand" are two flags the anim update reads
every frame; a sheathe that clears one without the action that explains it
is read as a request to draw. A modern engine keeps one state (sheathed /
drawing / drawn / sheathing) so no frame can sit between.

## The draw's and the sheathe's sound (read 2026-11-28, OBVR)

[R, Oblivion.exe 1.2.416] The weapon's WPN<type>Equip / Unequip is played
only from the draw's and the sheathe's animation: the key handler
0x0051AF70 (TESAnimGroup, keys over (from, to]) calls 0x006B07F0(actor, 9)
for an "Enum: Equip" key at 0x0051B390 and (actor, 10) for "Enum: Unequip"
at 0x0051B39D - `push 9 / push edi / call 0x006B07F0 / add esp,8`;
0x006B07F0 is cdecl (ends in a plain `ret`). It builds the name from the
equipped weapon's type (TESObjectWEAP +0x90: WPNBlade1Hand, WPNBlade2Hand,
WPNBlunt1Hand, WPNBlunt2Hand, WPNStaff, WPNBow) plus "Equip"/"Unequip", looks
the sound up (0x006ADE50, flags 0x4102) and plays it at the actor. It returns
quietly when a count of such live sounds (DAT_00B3C20C) has reached a cap
(DAT_00B16304; which setting is not read), when the actor is farther from the
listener than a range, when the process has no weapon equipped, and for a type
past 5.
[D] So every way a weapon reaches the hand without its Equip group is silent:
an equip with the weapon out (above: "no Equip group plays"), and the hang
straight onto the hand (0x00656270). [M, OBVR.log 2026-11-28 13:55, Nadi's
headset] two holster draws with the fists up (lines 24275, 28480) and four
grabs straight into the hand came with no Equip group - the run's "manchmal
keine equip sounds". OBVR now calls 0x006B07F0(player, 9) itself for those,
and reroutes the two calls to count them and keep a second one of the same
draw quiet (OBVR game/DrawSound.cpp) [built, not yet run in the game].
For a rebuild: the sound belongs to the state change (sheathed to drawn),
not to the animation that usually carries it; any way to the hand plays it
once.
