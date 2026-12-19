# Reddit posts for OBNG 0.1.0 - drafts

Not posted. Nadi posts them, after the Nexus page is up and the videos have links. Put the Nexus link and one
video link where the brackets are. Reddit likes one video or picture at the top: the flight film shows the most.
Check each subreddit's rules on self-promotion before posting; the rules were not read for these drafts.

## r/oblivion (normal screen first)

**Title:** I rebuilt the slow parts of the original Oblivion's engine: 33-48 % more fps in towns, and 0 stutters on a flight that had 35 to 43 (free, open source)

**Text:**

OBNG is a plugin for the 2006 Oblivion that makes the game itself faster. It does not lower any graphics setting
and it does not touch Oblivion.exe or your saves.

What it does, with 108 mods loaded (Better Cities, Unique Landscapes and more) at 2560 x 1440:

- Anvil harbour at night: 126-150 fps without, 182-214 with.
- Imperial City market: 175-203 fps without, 249-296 with.
- A fast flight round the Imperial City, 90 seconds: 35 to 43 stutters without, 0 with. The longest hitch goes
  from about 840 ms to under 24 ms. Most stutters came from the game stopping to load. OBNG cuts that work into
  small steps and gets files, faces and voices ready before they are needed.

Video, without and with side by side: (video link)

You need Oblivion 1.2.0.416 and xOBSE. Unpack it into Data and play, there is nothing to set up.

Honest limits: the numbers are from scripted runs on my PC (7800X3D, RTX 4090) on Linux, where the game runs
through DXVK. Windows without DXVK is not measured yet. Mods with heavy scripts still add stutters of their own.

Download: https://www.nexusmods.com/oblivion/mods/56922
Source (GPL-3.0), with notes on how the engine works: https://github.com/Naragorn/OBNG

If something breaks, every part has its own switch in OBNG.ini, and I would like to see your OBNG.log.

## r/oblivionmods (the same, a bit more on how)

**Title:** OBNG 0.1.0: an xOBSE plugin that rebuilds Oblivion's hot paths - 33-48 % more fps in towns, travel stutters on a test flight from 35-43 to 0

**Text:**

OBNG reads the code of Oblivion.exe 1.2.0.416 and replaces its slow parts with faster ones. Each rebuilt part was
tested against the original, and each has a line in OBNG.ini to switch it off.

Some of what it does:

- People far away or behind you are updated less often.
- Lights on an object are drawn in one go, not one pass a light.
- Loading while you travel is cut into small steps, and files, faces, voices and music are made ready before they
  are needed.
- Short waits when people come into view, when you leave an area or when a menu opens are spread over frames.
- The game no longer waits for the disk when another plugin writes a log line.

Numbers with 108 plugins at 2560 x 1440: Anvil harbour 126-150 -> 182-214 fps, Imperial City market 175-203 ->
249-296 fps, a 90 second flight round the Imperial City 35-43 stutters -> 0.

Not tested yet: Mod Organizer 2's virtual folders, and Windows without DXVK. With Maskar's Oblivion Overhaul the
flight in VR still had 1 to 3 stutters, because OBNG leaves the scripts of mods alone.

Video: (video link)
Download: https://www.nexusmods.com/oblivion/mods/56922
Source: https://github.com/Naragorn/OBNG

## A VR subreddit (r/virtualreality or r/oblivion, after OBVR 0.3 is out)

**Title:** The original Oblivion in VR now holds 90 fps in busy towns (OBVR + OBNG, free)

**Text:**

OBVR is my VR mod for the 2006 Oblivion. OBNG is the part that makes the game fast enough for it, and it is out
now.

At the picture size of a Pimax Dream Air (4036 x 3376 an eye) at 90 Hz, with 108 mods:

- Anvil harbour at night: 45-49 fps without OBNG, 89-90 with.
- Imperial City market: 60-81 fps without, 89-90 with.
- A fast flight round the Imperial City: 99 % fewer stutters. About 110 in 90 seconds without, usually 1 with (0 to 3 in
  18 flights). Most stutters came from the game stopping to load. OBNG cuts that work into small steps and gets files, faces and
  voices ready before they are needed.

Video, the same walk without and with, as it looked in the headset: (video link)

OBVR 0.3 already comes with OBNG, so VR players only need OBVR: https://www.nexusmods.com/oblivion/mods/56559
OBNG alone, for a normal screen: https://www.nexusmods.com/oblivion/mods/56922

Measured in scripted runs on a 7800X3D and an RTX 4090. Your PC and headset will give other numbers.
