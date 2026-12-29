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
