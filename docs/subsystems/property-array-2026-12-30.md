# Property handles during exterior cell changes

## Why this path

**Measured.** The [first trial](cell-attachment-2026-12-30.md)
found no benefit from replacing synchronous transforms. Leave
AttachWorld off throughout. Start again from B, code 0bafa79
(DLL 745b347bed38bb63 and INI 2aa95650719312da). Same full-detail
coastal flight in an exclusive, headless harness mirror. No
SteamVR, no deploy. See the [route and settings](terrain-ride-2026-12-30.md#route-and-controls).
All run IDs below use 20261230-HHMMSS.

**Measured.** 140530 desktop and 140750 dual, slot 3, diagnostic
preset d76e0cef45463a74. The eight grid timers plus F9–14
on the six entries below. Ticks between entry and return at
the nine-cell crossing near 35 s. Total at right covers all
seven crossings. Timers nest. Per-object instrumentation
inflates the parent times. Never compare these with frame runs.

| Address | Scope | Desktop calls / ms | Dual calls / ms | Trip ms desktop / dual |
|---|---|---:|---:|---:|
| 0x00707610 | Update properties | 28 / 3.670 | 28 / 7.612 | 12.753 / 24.622 |
| 0x007077D0 | Inherit | 6,668 / 1.908 | 6,668 / 3.894 | 6.437 / 12.647 |
| 0x00731620 | Copy | 4,177 / 0.446 | 4,173 / 1.063 | 1.609 / 3.194 |
| 0x00731700 | Destroy | 4,212 / 0.763 | 4,208 / 1.525 | 2.607 / 4.815 |
| 0x007319E0 | Default state | 28 / 0.009 | 28 / 0.021 | 0.031 / 0.078 |
| 0x0070A3E0 | Parent | 84 / 0.092 | 84 / 0.239 | 0.384 / 0.870 |

**Read.** Steam EXE cdd2f0c5eff198d4f26b7b5b54ce4930.
The scene update at 0x00707610 takes a lock at 0x00B3FA00
and dispatches virtual slot +0x6C. NiNode 0x00A7E38C points
to 0x0070A840 which propagates to live children. Geometry
at 0x00722B30 can replace the state at +0xAC. Both call
0x007077D0. For a nonempty local list with the copy flag,
0x00707856 requests 48 bytes and 0x00707874 calls 0x00731620.
The property list then replaces individual pointers with
reference counting, virtual calls and potential final release.

**Read.** Both the copy constructor and default constructor
0x007319E0 initialize ten four-byte handles at offset 8.
See also DrawKindCensus.cpp. The copy calls the generic
array constructor 0x00984BCF at 0x0073167D. Each callback
0x007C88A0 just writes a zero word and returns. The destructor
0x00731700 releases and clears the ten handles in forward order
at 0x00731741–0x0073176F. The call at 0x00731783 then visits
the array in reverse with 0x0098124F. For a null entry,
0x007016A0 jumps to 0x007016C3 with no action. A destructor
can reenter the game, so the first pass does not by itself
prove all entries are still null.

## Scope of the class A change

**Read.** Replace only 0x0073167D and 0x00731783. Leave the
default constructor and the shared CRT helpers unchanged.
Zero exactly 40 bytes at construction. At destruction read
all ten slots and skip only the all-zero reverse pass. Keep
the original release order, object identity, allocation,
locks, reference accounting and callbacks. Validate call
sites before patching, check the shape, callbacks and helper
entry bytes at each invocation. Unknown input or a single
live handle keeps the original helper. This applies to
property states throughout the game, not just at crossings.

**Read.** PropertyArray=0 disables both redirects. Mode 1
uses the original helper and checks all 40 bytes for each
eligible call. Fallback calls are counted separately. Mode
2 reports first use of each replacement as a bit to avoid
per-object atomic increments. The two bits are activation
evidence only. No timing run compares outputs.

**Measured.** Code 0de1d6a, DLL dd0c4b93c2cec901, shadow
preset 243bc2b64326a209. Cumulative last summary per run,
including load and setup. Slot 1.

| Run | Checked initializations | Checked empty releases | Native fallback | Differences |
|---|---:|---:|---:|---:|
| Desktop 142622 | 286,622 | 301,010 | 0 | 0 |
| Dual 143430 | 285,632 | 300,863 | 0 | 0 |

**Derived.** Class A verified for the two array operations.
The nonempty release path was not reached on these rides.
Unit tests exercise all ten positions, changed output,
invalid shapes and refusal before touching storage in both
modes. The logic test ran as 32-bit and native 64-bit code.

## Measurement method

**Read.** Use [the crossing procedure](cell-attachment-2026-12-30.md#reproducing-the-measurements)
with `--arrays` on both invocations. Add only `PropertyArray=2`
after `[Route]` in C. For CPU runs add
`F9=00707610 6AFF687B969C00 property:Update`
to the eight-timer profile. B 05503cfbabcd4b51, C
09e878894692b2ca. Require 16 updates at every straight
crossing and 28 at the diagonal move. All frame runs omit
these timers. C frame preset 36f0a2619116bdc8.

## Timed grid results

**Measured.** Seven crossings per ride. Slot 1 except
150013 slot 2. Exclude 145414 because of a 2.881 s host
sampling gap ending 8.596 s before the first mark. Repeat
with 150013. Timers measure elapsed CPU path time. The
property scope is included in the grid.

| Mode | Run | Arm | Total grid | Total properties | Grid at 35 s | Properties at 35 s |
|---|---|---|---:|---:|---:|---:|
| Desktop | 144200 | B | 27.457 | 8.488 | 8.187 | 2.460 |
| Desktop | 144420 | C | 26.293 | 8.234 | 7.171 | 2.261 |
| Desktop | 145154 | C | 25.684 | 7.995 | 7.708 | 2.256 |
| Desktop | 150013 | B | 26.614 | 8.208 | 7.684 | 2.309 |
| Dual | 144641 | C | 47.943 | 14.435 | 11.271 | 3.402 |
| Dual | 144918 | B | 41.622 | 12.345 | 10.451 | 3.061 |
| Dual | 145635 | B | 46.422 | 14.233 | 10.088 | 3.146 |
| Dual | 145913 | C | 45.129 | 13.918 | 10.209 | 3.044 |

**Measured.** Mean / worst ms per crossing, 14 per arm.

| Mode | Grid B | Grid C | Properties B | Properties C | Mean diagonal grid B → C |
|---|---:|---:|---:|---:|---:|
| Desktop | 3.862 / 8.187 | 3.713 / 7.708 | 1.193 / 2.460 | 1.159 / 2.261 | 7.935 → 7.439 |
| Dual | 6.289 / 10.551 | 6.648 / 11.463 | 1.898 / 3.546 | 2.025 / 3.566 | 10.269 → 10.740 |

**Derived.** Desktop property time fell in both orders,
by 0.034 ms per crossing on average. At 35 s the mean
property time fell by 0.126 ms. Other code also changed
in elapsed time, including the distant grid, so attributing
the entire grid reduction to this patch is unwarranted.
Dual property time went in opposite directions between
pairs and increased on average.
