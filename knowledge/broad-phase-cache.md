# The bodies near a sight check: hk3AxisSweep::calcAabbCache 0x008E5950

Read and measured 2026-12-28 on the Steam Deck, with Better Cities and Unique Landscapes. Names from tes4decomp; the
fields and constants below were read in the instructions.

## What the game does

- **Who asks** (**read**): Actor::LineOfSight 0x005F2820 (`__thiscall`, five arguments, RET 0x14) builds one cache per
  target and casts its one to three rays against it; the grouped ray cast does the same. The frame's sight rays are
  counted at 0x00B333BC (compared at 0x005F28FB, one added at 0x005F2DD1).
- **The function** (**read**, 0x008E5950 - 0x008E61D1, `__thiscall (box, cache)`, RET 8):
  1. The box becomes 16-bit values: offsets at +0x10 and +0x20, scale at +0x30, clipped to 0 .. 65532, `>> 7` after the
     bias; bit 0 cleared for the lower corner, set for the upper one.
  2. The x axis' end points are walked from the sentinel up to the box, one bit flipped a point; every body whose bit
     stands is then tested on y and z.
  3. The end points of the bodies left are copied and sorted by a quicksort (0x008E1200), once an axis.
- **The layout** (**read**): the nodes at +0x40 (hkArray, 16 bytes a node: the positions of its six end points in the
  sorted axes at +0 .. +0xA, the handle at +0xC with bit 0 for a marker), the three axes' end points at +0x4C (hkArrays
  of value and node, 16 bits each; bit 0 of a value: the upper end). The cache is three hkArrays, their points behind them.
- **The cost** (**measured**, 25 against 25 in Chorrol): 30 calls a frame, 3 700 bodies in the world, 60 left in a
  cache, 18 - 21 us a call: 0.53 ms a frame, three quarters of all sight checks.

## The rebuild (`[Route] SweepCache`, class B)

`src/engine/havok/SweepCacheLogic.h`, `plugin/src/SweepCache.cpp`, test SweepCacheLogicTest. A node carries the
positions of its end points in the sorted axes. So "overlaps the box" is six comparisons of positions, done for four nodes
at a time, and the order of the cache is the order of the positions: one bit a position is set and the set bits are read
from the lowest up. No walk of the axis, no sort.

- **The same**: the bodies, the values and the places of the values, always.
- **Not the same**: the order of end points that carry one value. The quicksort leaves them in an order of its own, the
  rebuild in the axis' order, which is the order a cast without a cache meets them in. 97 - 99 % of the caches of a fight
  hold such points. Hence class B.
- **Refused**, the original runs: more than 0x7FFF end points an axis, or a box past the last sentinel. Never seen.

## The check, and a trap in it

`SweepCache=2` runs the original, builds the rebuild's cache beside it and compares both. **Measured** in seven fights
and one city: 1 262 436 caches, 0 mismatches, 0 refused.

Whether the order of equal values can change what an actor sees was asked by repeating every sight check:

| run | asked | sight checks | another answer |
|---|---|---:|---:|
| k-c2, Chorrol | the original's cache, then the rebuild's | 93 647 | 28 |
| k-w2, Skingrad countryside | the same | 101 467 | 1 |
| k-c3, Chorrol | the original's twice | 86 843 | 179 |
| | then the rebuild's | 86 843 | 66 |
| k-c4, Chorrol | the third time, the rebuild's | 42 877 | 9 |
| | the third time, the original's | 42 876 | 9 |
| k-w4, Skingrad countryside | the third time, the rebuild's | 60 628 | 4 |
| | the third time, the original's | 60 627 | 1 |

**The first row alone would have condemned the rebuild wrongly**: the game's own answer changes when the same question is
asked again in the same frame, more often at the second asking than at the third. So the third asking was split in turn
between both caches: 13 of 103 505 against 10 of 103 503, no difference that these numbers can show. Why the original's
answer changes was not read (**unverified**).

## What it saves

The same DLL with the switch at 0 and at 1, two fights a side in Chorrol, alone on the machine, by stopwatch around
Actor::LineOfSight (**measured**):

| | off | on |
|---|---:|---:|
| sight checks, ms a frame | 0.760 / 0.718 | 0.365 / 0.364 |
| us a ray, its share of the cache included | 19.8 / 20.1 | 7.1 / 6.9 |

**About 0.37 ms of a fight frame of 20 ms.** The frame times moved the same way (21.2 -> 20.7 and 18.8 -> 16.9 ms), but
two runs of one side differ by more than 0.4 ms, so they prove nothing here.
