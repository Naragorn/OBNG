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
