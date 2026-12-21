# One Viblivion actor in Remastered

2026-12-20 to 2026-12-21, OBNG base `677bd9a`. See the [presentation
decision](../docs/subsystems/engine-presentation.md#what-the-installed-renderer-would-require)
and [binary layout](altar-pairing.md).

**Measured.** A recording from Viblivion drove an existing Remastered NPC through
the retail console. The NPC appeared in two places, disappeared, returned and
survived a cell round trip. Remastered changed position and resolved a local hit
while Viblivion was closed. The console reported “All AI Processing is Off”.

**Derived decision.** This supports a visual replay experiment. The tested route
fails the single-authority requirement for a playable client. Keep Vulkan as the
working renderer. Do not send Viblivion pointers to Altar or replay damage deltas
into an independently fighting retail actor.

## What ran

```text
Viblivion x64 -> Harness.log -> replay.py -> fixed console steps
                                                   |
                                     Remastered TES actor <-> Altar <-> UE scene
                                               |                            |
                                         AltarWatch.txt                screenshots
```

**Measured.** The two games ran sequentially in private environments. The source
was `artifacts/viblivion/altar-20261220-c`, using the Linux fork at `bb00a7d`
with the local settings build `OblivionSettings`, official plugin list,
`OBVRHarnessTall`, no audio, 65 FPS limit and a 28 s script. The destination
was Steam build 19115871, OBSE64 0.2.2 reporting runtime `12000690`, in a separate
Proton prefix and game mirror with read-only content, a test quicksave and only
the diagnostic DLL in OBSE/Plugins. Its headless window was 1280 × 720, limited
to 15 FPS. These were functional checks. There is no comparable timing result.

**Read.** Both local Oblivion.esm files identify ValenDrethRef `0001FC43`,
base `00025200`, in ImperialDungeon01. The test moved this existing reference
to WeynonPrioryHouse (`000260DF` in Remastered). The player positions read
(322.16, 613.21, −154.41) and (322.155, 613.210, −147.744) respectively.
**Derived.** Equal identities and similar player X/Y do not establish equal floors,
collision or asset coverage in other cells.

## Replay and controls

**Measured.** These are TES coordinates. Tick pairs are the Windows millisecond
values in the local log for a matching sample while entering the commands and
the changed sample after resuming. They include operator time. No UE transform
or round-trip latency was measured. A match requires the correct actor, base,
cell and link flags, no pending teleport and at most 0.1 unit error per axis.

| Target from Viblivion | Remastered after resuming | Sample ticks | 3D error |
|---|---|---|---|
| 428.860, 616.720, −153.900 | 428.860, 616.720, −147.832 | 31559332 → 31561085 | 6.068 |
| 347.180, 476.090, −152.230 | 347.180, 476.090, −147.744 | 31587833 → 31608082 | 4.486 |
| 322.160, 784.330, −180.770 | 426.947, 636.920, −147.832 | 31671086 → 31680081 | 183.834 |

- **Measured.** At tick 31541827 the reference and player shared the cell,
  the pairing entry pointed back to the reference, its host pointer was nonzero
  and its active byte was one. `Position-1-Blick.png` and `Position-2.png` show
  Valen Dreth with a talk prompt. The command `modav health -5` changed 16 to
  11 on each side. The two retail reads after the command both returned 11
  (`Leben.png`). This was an explicit health edit.
- **Measured.** Disable cleared all three link indicators at 31629333 and the
  figure disappeared from the same view (`Ausblenden.png`). Enable restored them
  at 31644333. Both games then reported 16 health. The first attempt at the third
  target never yielded a complete matching sample. The table uses the retry with
  NPC collision toggled off (`Kollisionstest.png`, flags 0x40B → 0x41B).
- **Measured.** With collision still off, using −147.832 at the third X/Y
  reproduced the 180.859-unit horizontal displacement (31923828 → 31926577).
  Using −180.770 at the second X/Y preserved those horizontal coordinates
  (31939083 → 31940582). A separate −60.000 at the first X/Y returned to −147.832.
  **Derived.** One vertical offset cannot reconcile these placements.
  **Unverified.** Which writer moved the actor and whether geometry, navigation,
  a controller or another system selected the destination.
- **Measured.** After restoring collision, two console casts (`00009EFB`,
  `00009EFD`) left health at 16. One normal attack input in Remastered produced
  a visible reaction and health 15, GetDead 0 (`Angriff.png`, `Angriff-Kontrolle.png`).
  The displacement reached 54.552 horizontal units by 32033076. No health edit
  accompanied the attack. This establishes local gameplay with AI switched off.
  **Unverified.** Which hit callback ran and how many times it ran.
- **Measured.** Moving the player to ImperialDungeon01 dropped all three links
  at 32054141 while Valen stayed enabled in Weynon. Returning restored them
  at 32066899. Health remained 15 (`Wiederkehr-Leben.png`). A final disable
  dropped them at 32100330. **Unverified.** Destruction, allocator reuse, or
  creation of a different reference with the same ID. All 2,470 samples had a
  zero pending byte. A 250 ms timer can miss an entire acknowledgement.

## What the pause does

**Read.** Preferred VAs refer to the [pinned shipping image](altar-pairing.md#scope-and-reproducibility).
The branch at 0x14495879A optionally sends `Freeze_Original_Game` (0x147D8A5D0)
with 0x146571D70. Its counterpart at 0x144975A80 sends `Unfreeze_Original_Game`
(0x147D8A5E8) with 0x146571DE0. Both use 0x144702A70, which dispatches via
slot +0xD0 at 0x144702B2B. The [teleport sender](altar-pairing.md#following-a-transform-back-from-the-host)
also reaches +0xD0 at 0x1465767B1 after taking the entry at 0x146576700.
Sharing the slot establishes neither dispatch order nor delivery during pause.

**Read.** The pause callbacks look up the object at 0x14941F808 via 0x1465DA4D0.
0x1465DA530 searches ten 32-bit slots from +0x178 for reason 4. 0x1465D5480
adds it and 0x1465DAB30 handles removal. Mode at +0x10 and reason 4 are
different fields. A path at 0x1465DB200..0x1465DB22F changes mode 3 to 5,
subject to +0x18. At 0x1465DB312..0x1465DB316 mode 5 changes to 2.

**Read.** Stopping the loop is a separate operation. `Force_Stop_Oblivion`
at 0x144880A2D selects 0x1465546A0. Its store at 0x1465546B8 sets the first
byte of the object at 0x14941F740. The loop checks that byte at 0x1465D3648
and exits instead of jumping back at 0x1465D365D. Cleanup from 0x1465D3670
calls 0x1468B23A0, which can clear the global at 0x14948C200 after a virtual call.
**Derived.** Do not use loop shutdown to pause gameplay.

## Isolated callback tests

**Read, checked by emulation.** [The tests](../tools/re/altar/test_callbacks.py)
execute selected original instructions with synthetic data in Unicorn 2.1.4.
They stop at diagnostics, the first cast, the pending exit or the pause return.
They do not construct game objects, execute casts, run the queue or render.

| Input to the installed code | Observed boundary |
|---|---|
| Freeze with empty reasons, then unfreeze | Adds reason 4 and sets mode 3. Removes it and sets mode 4. Duplicates reach the corresponding diagnostics. |
| Another reason already present | The test with reason 1 retained it and mode 2 after unfreeze. With ten occupied slots the add path returned without inserting reason 4. |
| Direct transform and hit with reason 4 and modes 3, 5 or 2 | Still reach the MobileObject and Actor casts at 0x146554C52 and 0x1465577E4. The tests supply modes 5 and 2 explicitly. |
| Teleport pending | Ordinary reverse transform branches out at 0x146554C33. Completion clears +0xE0 and reaches the MobileObject cast. A second identical completion reaches the unexpected-completion diagnostic. |
| Identical completion after setting +0xE0 again | Reaches the cast again. The tested guard cannot distinguish an old completion from a new one. Earlier queue filtering remains unverified. |
| Null or inactive entry, or missing original | All three paths stop at the respective diagnostics. With only the host absent the first hit input still reaches the Actor cast, while transform and teleport stop. |

## Decision for the next experiment

**Measured follow-up, 2026-12-21.** [Live movement during freeze](altar-live.md)
confirmed a stationary clock and visible movement from a running Viblivion
fight. The retail game could still apply a local hit with AI off.

**Derived.** The existing actor supplies identity, type and lifetime services.
An external client needs a durable instance ID in addition to the FormID, a
sequence number for moves and a single owner of damage. A local hit should be
an input to Viblivion. Only its resolved outcome should update the display.

**Unverified.** Check explicit acknowledgements, a late hit and an old
completion after retirement and ID reuse. If presentation still requires a
second gameplay simulation, keep the
installed route out of the playable architecture. This test makes no claim about
arbitrary ESP actors, OBSE plugins, concurrent streaming, animation fidelity or VR.

See the [lab instructions and build fingerprints](../tools/re/altar/README.md).
