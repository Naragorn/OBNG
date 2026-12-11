# The control map (which key a control is on)

Source: OBVR work 2026-12-10 (commit a13e25ce), Oblivion.exe 1.2.416.

## Read in the EXE

- `Controls::GetUserAction` (0x00403520, thiscall on OSInputGlobals, control index and read kind, `ret 8`) loops three devices: for device d in 0..2 it reads the byte at `this + 0x1B7E + d * 0x1D + control` and, when it is not 0xFF, asks 0x00403490 for that device's button state. So the map is three arrays of 29 bytes from +0x1B7E: keyboard (DirectInput scan code), mouse (button index, 0 left, 1 right), joystick. 0xFF is unbound.
- OSInputGlobals is at `*(*(0x00B33398) + 0x20)` (OSGlobals' input member; xOBSE GameOSDepend.h).
- Control order (29): Forward, Back, Slide Left, Slide Right, Use, Activate, Block, Cast, Ready Item, Crouch, Run, Always Run, Auto Move, Jump, Toggle POV, Menu Mode, Rest, Quick Menu, Quick1..Quick8, QuickSave, QuickLoad, Grab.
- `Actor::CheckCast` (tes4decomp) refuses a bound-item spell while a matching bound effect runs (NOCAST_MULTIPLEBOUNDEFFECTS): the same bound weapon cannot be cast twice.

## Measured in the game

- xOBSE's console `SetControl <control> <scan>` changes the keyboard array at once; OBVR read the change in the same session (harness run keys-from-game, 2026-12-10).

## What a modern engine does instead

- Actions with a binding table that every consumer queries by action, never by key; synthetic input (VR controllers, accessibility) injects actions, not key codes, so a rebinding cannot misroute it.
