# How Remastered pairs a reference with its presentation

2026-12-20, static inspection for the [engine spec](../docs/subsystems/engine-presentation.md).
**Derived.** The installed game's reverse paths require live, typed gameplay objects.
A FormID-to-asset table alone cannot supply them. Whether the renderer can be driven through
a different boundary is **unverified**. The subsequent [one-actor replay and
pause checks](altar-proxy.md) use the installed simulation and track where it
changes the result.

## Scope and reproducibility

**Read.** Local Steam OblivionRemastered-Win64-Shipping.exe, PE32+ x86-64, preferred base
0x140000000, SHA-256 `b7be7e6ebe9424f6fdf274f5e7a59372de103e043ab5b66c60e021c0c89df457`.
All addresses below are preferred VAs in this image only. Subtract the preferred base for
an RVA. No addresses here apply to the 2006 EXE or to Viblivion. This initial
inspection was static.

**Read.** To repeat, check the hash and sections with sha256sum and objdump -h. Locate the
ASCII diagnostics with strings -a -t x. Map file offsets through the containing section
(.rdata starts at file 0x06D94A00, VA 0x146D96000, .data at 0x08DA1400, VA 0x148DA3000).
Follow RIP-relative references in objdump -d -Mintel and check the import with objdump -p.
The names below are diagnostic labels and proposed roles, not public entry points.

## Three links in the installed image

1. **Read. Reference registration at 0x146586690.** The path at 0x1465866CB saves the incoming
   object and checks its eight-byte field at +0x48. The diagnostic at 0x14658671D and
   0x146586731 names a duplicate REFR pairing and pPairingEntry (strings 0x1486167C0
   and 0x148616830). The source path at 0x148615F30 ends in TESObjectREFR.cpp.
   At 0x146586AA9 the object is passed to the virtual call at 0x146586AAF, slot +0x20.
   The result goes into the same field at 0x146586AB3.
2. **Read. ReversePairPositionAndRotation label at 0x148610ED0, referenced at 0x146554BD9.**
   The call at 0x146554C13 reads the first pointer through 0x140EA20E0. The null path
   references a missing original item at 0x148610F38. The path through 0x146554C52
   performs a TESObjectREFR to MobileObject cast (type descriptors 0x148FE4AF0 and
   0x148FE4BA0). **Unverified.** Which transforms ultimately win on a disagreement.
3. **Read. ReversePairCombatHit label at 0x148611848, referenced at 0x146557797 and
   0x146557B45.** On the first path, the two inputs in RBX and RSI have separate null
   checks and byte tests through 0x1416D6750 (+0x10) at 0x1465577AC and 0x146557838.
   Calls at 0x1465577B8 and 0x146557844 read their first pointers through 0x140EA20E0.
   The casts at 0x1465577E4 and 0x14655786E both use TESObjectREFR and Actor descriptors
   (0x148FE4AF0 and 0x148FE4B18). Thunk 0x146BFC4D6 jumps through 0x146D977F0,
   the __RTDynamicCast import. Diagnostics at 0x148610F10, 0x148611C98 and 0x148611CB8
   distinguish an absent or unpaired entry, missing original object and failed cast.
   **Unverified.** Which input is the attacker, who computes damage, and how often
   either path executes. A name reference alone does not establish a call frequency.

**Derived.** Both reverse paths depend on object lifetime and C++ type identity. A native
pointer from another x64 build cannot be assumed compatible. The virtual call in registration
is a candidate boundary to trace. It does not prove that the entire engine is replaceable.

## Cross-checks and open work

- **Read.** At Viblivion bb00a7d, src/TESShared/TESObjectREFR.h:117 declares its reference
  class. A tracked source search for VPairingEntry under src returned no matches.
  **Unverified.** An equivalent facility under another name.
- **Read.** The community [Altar component](https://github.com/Kein/Altar/blob/b958d00c053897e24b707db7e881f41ddcdf4d85/Source/Altar/Private/VTransformPairingComponent.cpp)
  returns a default transform from GetLatestPairedTransform. The SDK supplies vocabulary,
  but this method cannot establish the shipped synchronization algorithm.
- **Read.** [Bethesda's overview](https://bethesda.net/en-US/news/the-elder-scrolls-iv-oblivion-remastered-extended-look)
  describes the retained world logic and reworked animation. [UniMerger](https://www.nexusmods.com/oblivionremastered/mods/3355)
  documents asset mapping. Neither establishes a replaceable runtime interface.
- **Unverified.** Unload during a pending hit and later reuse of the same ID in a live game.

## Follow-up, 2026-12-20. Allocation, retirement and forward motion

Same shipping image and preferred VAs as above. Static findings only.

- **Read.** The getter at 0x144593DE0 returns the global at 0x1492CE738. The construction
  path installs table 0x147B02750 at 0x144590609 and publishes the object at 0x1445906EE.
  Slot +0x20 points to 0x144590720. The registration call at 0x146586AAF therefore has
  a concrete candidate. **Unverified.** Which implementation is live in a given session.
- **Read.** At 0x144590752..0x14459079A an empty free list gets 0x1800 bytes linked in
  24-byte steps, 256 entries. At 0x14459079E..0x1445907D6 one is removed and initialized.
  For a non-null input the first pointer holds that object, +8 is null, +0x10 is set
  to one and the 32-bit count at +0x14 starts at zero. Getter 0x140D890E0 reads +8.
- **Read.** Slot +0x50 at 0x144597010 receives an address of an entry pointer. It clears
  the original pointer at 0x144597032. It places callback 0x140F5E2C0 and the entry in
  a record, increments +0x14 atomically at 0x1445970AE, dispatches through +0xD0 and
  clears the caller's pointer at 0x1445970D1. The callback clears byte +0x10.
  The release helper at 0x14458C0A0 decrements a nonzero count and jumps via slot
  +0x28 at 0x14458C0BE. Target 0x14458F6D0 refuses reclamation while the byte,
  original pointer or count is nonzero. Its branch at 0x14458F87C calls 0x144590880,
  which clears +8 at 0x1445908F8 and relinks the entry at 0x144590915..0x14459091F.
  **Derived.** The original may already be absent while the byte is still set.
  A delayed consumer needs a lifetime check even when it recognizes the entry address.
- **Read.** In the arrow path at 0x14666B0F0, diagnostics at 0x14666B13D and 0x14666B184
  distinguish absent entry and absent host. At 0x14666B241..0x14666B27F the producer
  passes callback 0x14472FC60 and label 0x1486242B8 (Update_ArrowProjectile_Position_Rotation)
  into 0x1465ED480. A second caller at 0x146605E16..0x146605E96 uses the same callback
  with label 0x14861E558 (Player_Teleport_Pairing_For_Reverse). The sender reads +0x48
  at 0x1465ED700, retains through 0x14458C090 at 0x1465ED7A0 and dispatches at 0x1465ED7B1.
  The callback reads the host through 0x140D890E0 at 0x14473040F. After two non-null
  tests it passes a transformed payload to 0x144862500 at 0x14473043B.
  **Unverified.** Normal NPC locomotion and thread order.
- **Read.** Scanning .data for distinct zero-terminated MSVC class names beginning
  `.?AV?$VHandlerClass@PEAVVPairingEntry@@` gives 188 specializations. Examples include
  combat hit data at 0x148FEA990 and AI package data at 0x148FECBD0. This counts types,
  not active handlers, and gives no timing estimate.

**Derived decision.** A narrow transform sender exists for the two traced cases. Replacing
the simulation behind the installed renderer would also have to satisfy the typed reverse
casts above, host creation, pending records and retirement. Reject a drop-in swap based on
FormIDs and poses. Keep the existing renderer for the fork. A separately implemented
presentation adapter remains plausible. Reopen retail integration only after demonstrating
host creation, movement and retirement with the retail simulation inactive and one source
of damage. No such demonstration has run.

## Host assignment and direct writes back to the game (2026-12-20)

**Read, same image.** The two paths meet at the same pair of writers.

| Path | Producer and callback | Host entry and component |
| --- | --- | --- |
| Pre-placed | 0x146586BFC passes 0x14472EFB0 with Pair_Pre_Placed_Actors (0x1486168D8) to the sender at 0x146586C0D | At 0x14472F175..0x14472F187, a field at +0x28 supplies the host to 0x144597470, followed by 0x1448AD870. The other branch calls 0x1447364C0 at 0x14472F25F. |
| Spawned | 0x1465873D4 passes 0x1447364C0 with Spawn_Paired_Actor (0x1486168F0). That callback calls 0x144736040 at 0x1447367F9. | The result of 0x1447A35A0 at 0x1447361CF is kept in RSI. At 0x144736424..0x144736437 the code passes it to 0x144597470 and calls 0x1448AD870 with the same entry. |

**Read.** 0x144597470 rejects a null host, writes the pointer to entry+8 at 0x144597478,
uses the index at host+0xC to select an object record and sets bit 30 with an atomic
compare/exchange at 0x1445974B8. 0x1448AD870 stores the entry in the receiving object's
+0x120 at 0x1448AD87D and copies its +0x10 byte to +0xF8 at 0x1448AD893.
The entry is also read on spawn at 0x144736812,
before a call to the same transform receiver at 0x1447368CF as in the arrow case.

**Read.** The Update_Character_Movement_Metrics label (0x148618388) is passed with
0x14473DA40 at 0x1465CCBAA..0x1465CCBBB. That receiver saves two scalar arguments,
reads entry+8 at 0x14473DA56 and checks class metadata before a virtual call at
0x14473DA8E. **Unverified.** Neither scalar has been established as a world position.
Movement metrics, teleport and continuous NPC poses must be distinguished.

**Read.** ReversePairPositionAndRotation (label 0x148610ED0) takes two paths after
0x146554CB7. The branch at 0x146554D0A calls slot +0x408 on the mobile object.
The other passes the original reference to 0x14658C620 at 0x146554D5A and 0x14658BE30
at 0x146554D7B. Those functions write 12 bytes at +0x64 and +0x58, respectively,
then jump through the reference's virtual slot +0x80 with argument 4. This is a
write to live simulation state and a call through its vtable.

**Read, independent build.** Viblivion fork vr-openxr bb00a7d, Linux x64 build
SHA-256 `bad2b37a29304d3385c6f9bd23e73a74759559e3d6889a0b859eea040fd07df4`.
Reproduce from the unmodified executable's debug information with
`gdb -nx -batch -iex 'set debuginfod enabled off' -ex 'ptype /o TESObjectREFR' ../viblivion/build/linux/Oblivion`.
GDB displays offsets in decimal. The reference is 136 bytes long.

| Offset | Remastered operation | Same bytes in this Viblivion build |
| --- | --- | --- |
| +0x48 | Store 8-byte pairing pointer at 0x146586AB3 | Location.y and Location.z |
| +0x58 | Write 12 bytes at 0x14658BE3C..0x14658BE41 | 3D object pointer and first four bytes of parent cell pointer |
| +0x64 | Write 12 bytes at 0x14658C62C..0x14658C631 | Last four bytes of parent cell pointer and start of extra data |

**Derived decision.** Direct object interchange fails on this build even before checking
RTTI. The two reverse writes would overwrite pointer fields. Matching the pointer width or
translating the FormID cannot fix that. A different Windows build needs its own layout
check. A retail-compatible proxy would need the virtual behavior, callbacks and lifetime
rules as well as storage. This evidence rules out the direct swap, not an independent UE
presentation layer driven by values. **Unverified.** No run disabled the retail simulation
or produced a playable UE scene from Viblivion.

## REA cross-check (2026-12-20)

**Read.** REA's full-image analysis timed out after 300 s. A local analysis image
retained the original VAs and 49,152 bytes checked against the shipping image.
The retained RVA ranges below use exclusive ends. Verify the instructions on the
original image with objdump as above. The reduced image contains no complete set
of callers, data references, type information or virtual dispatch targets.

```
04597000..04598000  0472E000..04730000  04736000..04737000
0473D000..0473E000  048AD000..048AE000  06554000..06555000
06557000..06558000  06586000..06588000  0658B000..0658D000
```

**Read.** REA xrefs give 0x14472F17C and 0x14473642B for 0x144597470,
0x14472F187 and 0x144736437 for 0x1448AD870. The call graph includes the edge
0x1447364C0 to 0x144736040. The reverse path calls 0x14658BE30 at 0x146554D2C
and 0x146554D7B and 0x14658C620 at 0x146554D5A. Reviewed stores at 0x144597478,
0x1448AD87D, 0x14658BE3C and 0x14658C62C agree with disassembly of the full
file. **Derived.** Treat these as positive edges only. The decisive comparison
is with field offsets in the independently built fork.

## Following a transform back from the host

**Read, full image.** Class registration at 0x1446F8100 loads the UTF-16 name
VTransformPairingComponent (0x147D5060A) at 0x1446F8146, the constructor thunk
0x1446F8B10 at 0x1446F8167 and size 0x140 at 0x1446F8195. The thunk branches
to 0x1448A8A20, which installs table 0x147D55100 at 0x1448A8A4B.

- **Read.** Its slot +0x4D0 (0x147D555D0) points to 0x1448D19F0. A call through
  +0x10 at 0x1448D1A3D supplies a local transform. 0x1448D1A50 clears R8D before
  the call at 0x1448D1A5B to 0x1448CCC90.
- **Read.** 0x1448CCC9F and 0x1448CCCBA follow +0xC0 then +0x120 to the entry.
  At 0x1448CCD03..0x1448CCD76 the path converts part of the transform through
  0x140EA7A80 and 0x140E967A0. The zero flag argument selects Transform_Reverse_Pairing
  (0x147D7E108) and 0x146554BA0 at 0x1448CCDD8 and 0x1448CCDF0. The other branch
  selects Teleport_Reverse_Pairing (0x147D7E0E8) and 0x146554E60. Both pass the entry,
  callback and six floats to 0x1448A62C0 at 0x1448CCE31. That sender retains
  the entry at 0x1448A63AC and dispatches through +0xD0 at 0x1448A63D7.
- **Read.** On the forward side 0x14658AB46 sets reference byte +0xE0. The path
  passes 0x14472FC60 with Teleport_ObjectREFR_Position_Rotation (0x148616A18)
  to 0x146576420 at 0x14658ABBB. The host receiver 0x144862500 calls 0x1448B9510
  at 0x144862586. When the flag test at 0x1448B97A6 allows the return path, it
  passes one in R8B to 0x1448CCC90 at 0x1448B97B9..0x1448B97C2. The return
  callback checks the original object's +0xE0 at 0x146554ED6. Zero leads to
  the unexpected teleport completion diagnostic (0x148611040). Otherwise it
  clears the byte at 0x146554EE8 and calls 0x146554BA0 at 0x146554F41.

**Derived.** The teleport exchange includes an acknowledgement with state on the
original reference. A value-based experiment should test duplicate completions and
completion after retirement as well as late hits. **Unverified.** Frequency of the
ordinary virtual call, control of a walking NPC on each tick, and whether a late
completion after two successive teleports can be distinguished in the installed game.
