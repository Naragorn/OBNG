# The queue of models to delete: never emptied, and it breaks at 65,520 entries

Status: knowledge, 2026-12-15/16. The fix is in Engine Crash Fixes (`[Fixes] DeletionQueue`), not in OBNG.
Marks: **read**, **measured**, **derived**, **unverified** as in AGENTS.md.

- **Read**: NiObjectGarbage is a static NiTArray at 0x00B252E8 (entries +4, capacity +8, size +0xA, used +0xC, grow by
  +0xE = 20, all words) under the critical section 0x00B3F400. Add 0x006F9710 has four callers, all in the sound
  manager (0x006AA924, 0x006AAA2A, 0x006AC2B3, 0x006AC502): when a sound that moves with an object ends, the object's
  model goes in, with a reference. The array is touched nowhere else but in ClearAll 0x006F96B0, whose one caller is
  the shutdown (0x0040F4FE). The Xbox build empties some of it every frame (tes4decomp, Main.cpp); the PC build does
  not have that call.
- **Read**: at size 65,520 Add asks SetSize 0x006C4510 for 65,540 places; the capacity is stored as a word, so as 4,
  four are allocated and 65,520 copied into them.
- **Measured** (a test build that fills the queue to 65,500): an access violation under 0x006C4677, called from Add
  (0x006F9793), as soon as 20 more sounds had ended. With the fix 66,236 entries went through without one.
- **Measured**, the growth: the Market District about 170 a minute, the flight round the Imperial City about 1,100 a
  minute (779 after the first minute line, 1,909 after the second). **Derived**: the crash comes after one hour of fast
  travel to about six hours of standing in a town. That it is behind crashes players report after long sessions is
  **unverified**.
- **Measured**: after two minutes of the flight 58 of the models were held by nothing but the queue - memory the game
  never gets back. How many megabytes: not measured.
- With the fix the queue was never longer than 7 and the longest frame's work 0.22 ms.
- Engine Bug Fixes does not mend it: the queue grew with it installed (**measured**).

## Count the references from sound registration to the old model, 2026-12-29

**Read** in Steam 1.2.416, independently named in PC1.2.1
AudioManager.cpp and NiObjectGarbage.cpp. RegisterMovingSound
0x006AC3E0 takes the model at +3C and increments its +4 field at
0x006AC3FF. UpdateSoundPositions 0x006AA730 and DeleteTESGameSound
0x006AA9C0 call Add 0x006F9710 at 0x006AA924 and 0x006AAA2A.
Under the lock at 0x00B3F400, 0x006F975F takes a temporary reference,
0x006F979E calls SetAt 0x006F95E0 with the queue at 0x00B252E8 and
0x006F97B3 drops the temporary reference. The store at 0x006F968E
takes its own reference at 0x006F9696. Growth through 0x006C4510 at
0x006F978E copies pointers and increments at 0x006C469B. The
destructor at 0x007016A0 decrements at 0x007016AB.

**Measured** on 2fa1e2f, [owner trace](../tools/bench/frames/README.md#trace-one-reference-and-the-first-model-it-loaded)
2d4abef70fbb30c9, OBNGFrames fda64c146b060421 and OBVR
16f19d0903a2b857. No OBNG runtime or crash fix. Same two desktop
trips b77a32f3608c18dc as the [release observation](memory-and-address-space.md#which-models-reached-the-heap-release-2026-12-29).
Both reached `done` in the exclusive slot at 1280×800. The harness
failed only on three absent headset lines. First instance per run:

| Observation | Night guard 0001C32D | Dynamic FF000BD2 |
| --- | ---: | ---: |
| 20261229, slot 1 | 045913 | 050308 |
| Events through model release 0x004E1372 | 1924 | 330 |
| Inferred initial count | 0 | 1 |
| Registrations returning at 0x006AC405 | 70 | 15 |
| Temporary increments / decrements in Add | 70 / 70 | 15 / 15 |
| Queue references returning at 0x006F969C | 70 | 15 |
| Count after release / at last observation | 70 / 70 | 15 / 15 |
| Later increments at 0x006C46A1 / decrements at 0x007016B1 | 2100 / 2100 | 435 / 435 |

**Measured** no gaps in the counter sequences. One thread through
the drop. No observed free. All later events came in the two rows
of code associated with resizing and destruction. The live requests
inside the guard's load scopes at woods 1 and 2 included 70 then 140
node clones at 0x0070B9AF, 71 then 142 Havok requests at 0x00889664.
The dynamic reference left 204 then 408 requests at market returns 1
and 2, 104366 then 208732 bytes. Among them 74 then 148 node clones
and 82 then 164 Havok requests. Every visit's live count matched heap
blocks less free. No timing comparison with this instrumentation.

**Derived** subtracting the queue's retained references explains the
entire positive balance in both observed generations. Each old model
appears repeatedly in the same list. A census of objects with reference
count one will miss these cases. **Unverified** how much other memory
is downstream, how much is shared, and whether a late drop would
have taken place in a longer process.

## Two visits with and without queue service, 2026-12-29

**Measured** same two desktop trips and observer builds as [the root
release check](memory-and-address-space.md#which-models-reached-the-heap-release-2026-12-29).
The engine was unmodified by OBNG. Engine Crash Fixes 45e23d8
was built unchanged in the isolated worktree, DLL 3c462f681e1d16dc.
All 13 dependency tests passed. Only `[Fixes] DeletionQueue` varied,
1 (3aecc6fe107517a8) to release, 2 (fd8582fb6f9daf56) to observe.
All other fixes were explicitly off. All runs reached the final mark.
The missing headset check was the only desktop verdict failure.
Read the logs with roots.py at 3a700c4 and heap_sites.py --actors.
All 75 scans per run had zero lost allocations, table overflows or
unmatched frees. Live allocation counts agreed with heap blocks
less free at all five visits in each run. No missing root associations.

| Slot 1 | No extra plugin 044838 | Observe 052346 | Release 051951 |
| --- | ---: | ---: | ---: |
| Generations / reference IDs | 108 / 49 | 98 / 45 | 95 / 43 |
| No observed drop | 13 | 13 | 13 |
| Dropped to zero then freed | 34 | 40 | 75 |
| Positive at drop, freed later | 0 | 0 | 7 |
| Positive at drop, still outstanding | 61 | 45 | 0 |
| Woods 1 / 2 live requests for 0001C32D | 171 / 341 | 172 / 342 | 1 / 1 |
| Market returns 1 / 2, all live requests | 153503 / 159203 | 150244 / 155125 | 143996 / 143003 |
| Market returns 1 / 2, bytes requested | 109199966 / 115843196 | 105826736 / 111284545 | 97510462 / 96515494 |

**Measured** latest reports in 052346 and 051951. In observe mode the
queue held 759 entries, none with a count of one. In fix mode 695
references had been released, seven objects deleted by the release,
queue high water 15. In the latter the observed interval to
MemoryHeap::Free 0x00401D40 for a zero drop averaged 117.02 µs with a
230.9 µs maximum. The seven positive drops took 2.114 to 3.197 seconds,
mean 2.888. Never equate a positive count at the drop with permanent
retention.

**Derived** 14.08 MiB fewer bytes still requested at the second return
with service than with observation. Some objects had different
lifetimes and cell populations varied. The root accounting supports a
specific mechanism. The full byte gap may include other differences.
**Unverified** frame cost from these heavily instrumented runs, return
of physical pages to the OS, or the long-term effect on a modded save.

## Sharing the frame call with Engine Crash Fixes, 2026-12-29

**Read** Steam 1.2.0416 and PC1.2.1 Main.cpp / IOManager.cpp.
Main::OnIdle 0x0040D800 loads ECX at 0x0040D8D2 from 0x00B33A10,
calls IOManager::UpdateQueue 0x00433590 at 0x0040D8D8 and tests
a byte at 0x00B333B8 at 0x0040D8DD. The optional CellEvictionSpread
and Engine Crash Fixes DeletionQueue each used to require the very
same original call. A prior patch precluded the other. The 45e23d8
object built here forwards via a call at OnFrame +0x31D followed by
its own epilogue.

**Derived** 4f62003 / class B changes the hook order. OBNG leaves the
call alone. The entry jump checks the continuation and the bytes on
both sides of the displacement. A direct or tail call from that
frame site can defer ends. A separate outer wrapper which returns
to the other plugin takes the wait path, flushing first. This
conservative fallback sacrifices the experimental spreading in that
configuration. CellEvictSplit is a separate route.

**Measured** CellPumpCallerOracleTest executed the original load,
call and compare with the entry jump for all six direct, tail and
returning-wrapper cases, with and without existing frame scope.
The IO argument and restoration matched throughout. The guard checks
all 13 fixed bytes and accepts a changed displacement. The portable
decision tests also passed on x64 with address and undefined behavior
sanitizers.

**Measured** 052741-slot1, same exclusive script and diagnostic DLLs
as 051951. ECF loaded first with only DeletionQueue=1. OBNG 4f62003
e99503c2108759ea used INI 71e5cabd9321a055 with CellEvictionSpread=1,
CellEvictSplit=0 and ten-second timer summaries. Both hooks installed.
The completed desktop run failed only the missing headset lines.
Across 22 reports all 33011 pumps counted as other. 14570 ends, none
held. 95 root generations from 43 IDs. All 82 dropped roots reached
free, including nine with initial positive balances. The latest
queue report showed 809 releases, nine deletions, high water 13.
**Unverified** opposite plugin order in a game or other wrappers.
Keep CellEvictionSpread off by default given the prior costs in
[background loading](background-loading.md) on 2026-11-20.

**Measured** direct positive control, 054426-slot1 at 4f62003.
Same OBNG e99503c2108759ea and switch overrides without Engine Crash
Fixes or heap observers. One trip with obng-market-return.txt
c2e02ebd45fe2fc2, 1280×800 desktop, exclusive. All marks completed,
only the three stand-in lines missing. In the 14 timer reports
21811 frame calls and 55 other pumps, 8471 ends of which 72 inside
the frame pump. No eligible cell task and no end held. **Derived**
the original caller remains recognizable while the other plugin's
returning wrapper is treated conservatively. **Unverified** a
deferred cell completing through this optional path in this test.
