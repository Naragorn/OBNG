# Crashes of the original game (OBNG not loaded)

Status: knowledge, started 2026-12-06. Crashes seen in runs without OBNG.dll (the "alone" side of a comparison,
tools/measure-fight.sh ALONE=1), so that a crash with OBNG at the same place is not taken for OBNG's at once.

Marks: **read** (seen in the binary or the decomp, with the address), **measured** (seen in a run, with the run),
**derived**, **unverified**.

## HighProcess::RunDetection 0x006411E0, reading 0x3B0 (measured once)

- Run `artifacts/shadow/obng-release-film-harbour-alone/20261206-141631` (OBVR alone, no OBNG; Windows mod list
  without the Walkers DLL, save OBNGAnvilHarbourNadi with its inventory emptied by `player.removeallitems`, the time
  stopped): `access violation reading 000003B0 at Oblivion.exe+242793` (0x00642793), thread 436, in the film's run
  along Anvil's quay at full stick, the player's character controller just "in the air" (OBVR.log "Kick: ... state 2").
  [measured]
- 0x00642793 is RunDetection +0x15B3 (tes4decomp's markers, `tools/re/tes4decomp-symbols.py --lookup`) [read]; on the
  stack LowProcess::GetActorValue +0x8E (0x006433CE) and g_processManager (0x00B3BD00) [read]. ecx and edi hold
  620C8420, an actor the run's dismemberment lines name as an NPC near the player [measured]. edx is 0 [measured].
- The same film with OBNG (20261206-141830) and the same film alone again (round 3) ran clean [measured]; the probe
  of the same save (obng-harbour-walk-probe/20261206-135410) ran at full stick without a crash [measured].
- What is null at +0x3B0 and whether the emptied inventory or the player's fall matters: unverified.
