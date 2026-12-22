# Altar: where the work stands

Written 2026-12-22, when Nadi paused the work. Start here. Branch `codex/altar-hit`,
never merged into main. Findings carry the marks from AGENTS.md.

## Goal

Viblivion runs the game logic. Unreal (Oblivion Remastered) shows it and reports
possible contacts. So far this holds for one pair, the player and Valen Dreth, in one
room of Weynon Priory, while Remastered's own clock is held.

## What works

| Step | State | Where |
|---|---|---|
| One swing of the player, decided by Viblivion | measured | [altar-hit](altar-hit.md), [altar-cell](altar-cell.md) |
| Cell changes without false falls | measured | [altar-cell](altar-cell.md) |
| Positions, headings, walking | measured, trials 11 to 21 | altar-cell |
| Valen's own swings | measured, trials 22 and 23 | [section](altar-cell.md#the-targets-own-swings) |
| Health bar and hit reaction of the player | measured, trials 24 and 25 | [section](altar-cell.md#what-the-player-lost) |
| Blows on the player's guard | measured, trial 28, one open fault | [section](altar-cell.md#blows-on-a-guard) |
| The player's blows on Valen's guard | built, never exercised | same section |

## Next steps, in this order

1. Hold the player in his place while the shaken guard plays. Up to 4.9 units off now.
2. Get Valen's guard up under test control and strike it. Expect a row `guard` that ends
   in 2 and no `enqueue` reaction for that swing.
3. Couple twice in one session with a guard up at the release. The tag must be gone.
4. Death of the player and of Valen, then the first-person view.
5. More than one pair, more than one room. Nothing here has been tried with either.

## Code

All in [tools/re/altar](../tools/re/altar/README.md). `*.h` are rules without an engine,
each with a `*Test.cpp`. `LoopSource.inl` is Viblivion's side, compiled into a private
copy of its FpsUnlock.cpp. `Live.cpp` with `*.inl` is the OBSE64 plugin. `loop.py` and
`relay.py` carry commands and swings between the games. A changed `Frame` in Stream.h
needs the size in loop.py and test_loop.py and **both** programs rebuilt.

| Change | Rules | Viblivion | Remastered |
|---|---|---|---|
| Movement | Stream.h, Place.h, Gait.h | `publish` | Place.inl |
| Valen's swings | Swing.h | `keeps`, `settleBlow` | `strike` in Place.inl |
| Health and reaction | Harm.h | `land`, `bar` | Harm.inl |
| Guard | Guard.h | `exchange`, `guards`, `ward` | Guard.inl, `parried` in PlayCue.inl |

## Private lab

`~/.local/share/altar-lab` on the Linux machine, not in Git: mirrors of both games, own
prefixes, builds and recordings. Its README.md lists the scripts and how to run a trial.
Recordings of every trial named here are in `evidence/trialN`. Never commit them, nor
game files or screenshots.

## Rules for a run

- Shared locks of the OBVR harness, taken by the lab's scripts. Ask the other sessions
  first: one of them may be measuring.
- No deployment, no real saves, no change to another checkout. `~/Projects/viblivion` is
  only read.
- Close only your own processes, then tell the waiting sessions.
