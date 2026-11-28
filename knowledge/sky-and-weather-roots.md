# The sky and weather roots: where the sky is placed for each render

Status: knowledge, written 2026-11-28 from OBVR's hand mirror (docs/mirror-spec.md 16 in the OBVR repo).
Read in the decompile export (`re/export/rea-all/functions/0x40c830.c`, `0x406950.c`, `0x406360.c`,
`0x5411d0.c`, `0x53d8f0.c`, `0x49bef0.c`) and in the EXE's bytes; the names are proposals.

Marks: **read** = seen in Oblivion.exe 1.2.0.416, **measured** = seen in the running game, **derived** =
follows from those, **unverified** = not checked.

## The two roots (read)

- `0x00406950` (the world scene graph's construction) makes two NiNodes and attaches both under the node
  `0x007C7340` makes (0x130 bytes, itself under the "World" root [0x00B333CC]): [0x00B333D8] named "Sky"
  (the string at 0x00A30044, read in the EXE's bytes) and [0x00B333DC] named "Weather".
- `0x00406360` (the game's start) gets the Sky singleton (`0x00542EA0`) into 0x00B333B0 and calls
  Sky::Init `0x005411D0([0x00B333D8], [0x00B333E4])`: the Sky keeps [0x00B333D8] as its root (Sky+0x04,
  through the NiPointer assign `0x0075FA90`), sets its local translation to the vector at 0x00B3F9A8 (0 in the image), and
  hangs its parts under it ("Moons Root" read; the atmosphere, clouds, stars and sun not traced one by one).
  It then attaches [[Sky+0x28]+0x0C] under [0x00B333DC]; `0x0053D8F0` takes [0x00B333DC] as the
  precipitation's parent ("Can't find Weather Root Node. Precipitation has no parent on scene graph.").

## Placed on the camera node, every render (read)

`RenderScene` 0x0040C830 at 0x0040C95F-0x0040C9F0, after the water pre-pass and the actor shadows and
before the main scene: the scene graph's first child (the camera node) - its **local** translation
(+0x54..+0x5C) copied into both roots' local translation, then `0x00707370(0.0f, 0)` (the downward update)
on each. Nothing else: no rotation, no scale. The roots and the camera node hang under different parents
(the 0x007C7340 node and the World root), so the copy assumes both parents are at the identity - true in
the running game as far as anyone has seen (unverified by a read of their transforms).

The water reflection does the same for its own camera: `0x0049BEF0` writes its mirrored camera's place into
the Sky root ([[TES+0x5C]+0x04]+0x54), updates it, renders, puts the old place back and updates again.
Since the water pre-pass runs before RenderScene's copy, the Sky root it puts back is the previous render's.

So the sky stands on the camera node of the render that draws it: a dome around the viewer, at infinity
for that viewer whatever its radius. The Weather root's precipitation falls around the viewer too.

## What follows for a second view (derived, and measured through OBVR)

- A render whose camera is moved without the camera node (OBVR's hand mirror moves the NiCamera, the node's
  leaf) draws the sky round the node, not round its camera: for OBVR's mirror 65-95 units off. Two such
  renders for two eyes 4.3 units apart see one dome round one point: the disparity of a thing at the dome's
  radius (4.3 / R radians), not of a thing at infinity. Seen in the headset (2026-11-28, measured as a
  verdict): "the sky much too near against the land".
- OBVR's stereo pass moves the camera node to each eye, so the eyes' sky is right. OBVR's mirror now writes
  the camera node's local translation (only those 12 bytes, the node's world not updated) for its render, so
  the engine's own copy centres both roots on the mirror's camera, and puts it and the roots back after.
- The dome's radius is not read. OBVR logs the Sky root's world bound radius (an upper bound: sun and moons
  hang in it) in its mirror trace.
- Readers of the camera node's local translation in the decompile (a search for `[[0x00B333CC+0xB0]]+0x54`):
  0x0040C830 (the copy) and 0x0053B3F0 (the atmosphere's construction); writers 0x006643A0 and 0x0066EAF0
  (camera updates); the Sky updates 0x0053F4C0, 0x00541DD0, 0x00542F20 read the node's world height (+0x90)
  for the underwater test. A pointer to the node kept elsewhere is not excluded by that search.

## A modern engine

The sky drawn as a background at infinity from the view's own rotation alone (a skybox or sky dome with
the translation removed from its view matrix, depth at the far plane), so no node has to follow any camera
and every view - eyes, mirrors, reflections, probes - gets it right without being told. Weather particles
placed per view or simulated in a volume round the player, not parented to one camera.
