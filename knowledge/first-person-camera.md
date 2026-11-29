# The first-person camera: where its place comes from, and when

Oblivion.exe 1.2.0.416. Found while reading for OBVR's "the view steps back as
the inventory opens" (OBVR docs/inventory-tablet-spec.md, section 28,
2026-11-28).

## Read in the EXE

- **The camera update is `0x0066B710`** (thiscall on the player). It writes
  the scene camera node's local translation (+0x54..+0x5C) and rotation
  (+0x30) and updates the node (`0x00707370`).
- **It is called from the render path**, `0x00411B70` (one call site, right
  after the frame's aspect is taken from `0x00B06C50 / 0x00B06C4C`), not from
  the player's own update. [R: the only caller found by grepping the
  decompiled functions for `FUN_0066b710()`.]
- **First person** (player+0x588 zero and `[0x00B3BB04]` zero): the position
  is the WORLD translation (+0x88..+0x90) of the node `[0x00B3BB0C]` - the
  first-person skeleton's `Camera01` (filled at `0x00667BE0` through the
  first-person node's vtable +0x58, a find-by-name). Nothing is added on
  foot. A second node `[0x00B3BB10]` is blended in while
  `0x004710B0(...) < 1.0` (a minimum taken up a node chain; what it measures
  was not read).
- **Third person / vanity**: the position comes from `0x00612220()`'s node
  (+0x88..) plus the chase offset, collided with the world (`0x0065F080`).
- **The first-person skeleton is placed elsewhere**: the actor's update
  `0x00603CA0` writes the actor's 3D node translation - for the player its
  position plus the eye height at player+0x5D4 (index 0x175) - and then calls
  `0x00660130`, which writes the first-person node's (player+0x5D0) local
  rotation from the player's heading and pitch. [R; the decompile of
  `0x00603CA0` is partly garbled around the node pointer - the node written
  is derived to be the first-person root in first person, not read off a
  clean line.]

## What follows [D]

- The camera's place in first person is a frame's read of a scene node's
  world transform, taken at render time. The skeleton that carries the node
  is re-placed by the actor's update. A frame that renders without the
  player's update (menu mode with the world kept running by a plugin) reads
  `Camera01` wherever the skeleton was last left - by the animation, or by
  anything else that wrote the first-person root in between.
- OBVR places the first-person root with the right hand every frame
  (`game::PlaceFirstPersonArms`) after the camera is read. In a world frame
  the actor's update undoes that before the next read; under a running-world
  menu it would not. Suspected cause of a view that steps as such a menu
  opens and closes. **Not measured** - OBVR's log line "Camera: under a menu
  with the world running ..." (2026-11-28) takes the measurement.

## Measured in the game (OBVR log, Windows headset run 2026-11-28 ~21:30)

- After a knockdown that began in first person (the engine to third person,
  up again and put back into first person by OBVR), the scene camera node on
  frames where OBVR's camera hook did not run stood **9.2 units above the
  third-person skeleton's root** (Bip01 at the feet), the head bone 109 above
  it - the eye height of a body lying down. On every OBVR-posed frame between
  them it stood 112-113 above, the standing eye. Seen on the first frames back
  and on the first frame of each container opened afterwards (OBVR log lines
  16319, 16423, 16514, 16605, 16696, 16788: "the camera 9.2 units above the
  body's root as the engine has it", each on a frame the menu trace reads
  "camera pass=0"). [Measured; one session, one knockdown.]
- Fits "What follows" above if such a frame reads `Camera01` where the
  first-person skeleton was last left: that the knockdown left that skeleton
  in a lying pose is **guessed** - its pose, and whether the camera update ran
  on those frames at all, were not read.

## Not verified

- That `0x00603CA0` is skipped for the player in menu mode when only the
  update step's own IsMenuMode sites are redirected.
- What `[0x00B3BB10]` and `[0x00B3BB14]` are (the blend at `0x004710B0 < 1`).

## What a modern engine does instead

- The view's pose is an explicit value owned by the camera system and written
  once per frame from the simulation's state (the character's eye point), not
  read back out of a render-scene node that animation and attachments share.
  A late-latched head pose is added to it at submit time.
- First-person arms are a child of the view, never the view a child of the
  arms: nothing that moves the arms can move the eye.

## A conversation gives back the view it began in (2026-11-29)

Read in the decompiled functions while tracing "the view stays in third person after a
knockdown" for OBVR (docs/controls-spec.md, 2026-11-29; OBVR commit d0adfc3).

- [R] The Dialog menu's creation `0x0059ED30` copies the player's +0x588 (third person) into
  the menu's +0x7C, then calls SetDialogCamera `0x0066C6F0`, which calls ToggleCamera
  `0x0066C580` with 1 (first person).
- [R] The menu's destructor `0x0059E580` calls ToggleCamera with (+0x7C == 0): the view the
  conversation began in comes back as it closes.
- [R] The POV key's handler at `0x00671620` flips +0x588 directly; the mouse wheel's zoom
  goes through ToggleCamera.
- [M, OBVR log of 2026-11-28 23:07] A conversation begun while the player gets up from a
  knockdown (the view still third person) restored third person at its close, 730 to 1214
  frames after the get-up, with nothing of the engine holding it (sit/mount bytes 0, sit/sleep
  state 0, knock state 0). Three episodes.
- Not established: which of the two restores (the menu's own, OBVR's dialogue shim) ran first.

A modern engine keeps the view mode as one owned state with a stack of requests (a
conversation pushes "first person" and pops it), so a request that began in a transient
state cannot restore that state after it has ended.
