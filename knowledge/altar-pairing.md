# How Remastered pairs a reference with its presentation

2026-12-20, static inspection for the [engine spec](../docs/subsystems/engine-presentation.md).
**Derived.** The installed game's reverse paths require live, typed gameplay objects.
A FormID-to-asset table alone cannot supply them. Whether the renderer can be driven through
a different boundary is **unverified**.

## Scope and reproducibility

**Read.** Local Steam OblivionRemastered-Win64-Shipping.exe, PE32+ x86-64, preferred base
0x140000000, SHA-256 `b7be7e6ebe9424f6fdf274f5e7a59372de103e043ab5b66c60e021c0c89df457`.
All addresses below are preferred VAs in this image only. Subtract the preferred base for
an RVA. No addresses here apply to the 2006 EXE or to Viblivion. No game was run.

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
- **Unverified.** Next follow the target of the virtual call at 0x146586AAF, the writer
  and invalidator of the entry's first pointer and +0x10 byte, and a forward transform
  producer. Check unload during a pending hit before attempting any renderer substitution.
