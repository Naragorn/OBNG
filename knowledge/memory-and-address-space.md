# Memory and the 32-bit address space

Status: knowledge, written 2026-10-30 from one measured run and the two
installs' PE headers. Marks: **read** (file), **measured** (the running
game), **derived**.

- **The two Oblivion.exe differ** (read, md5 2026-10-30): the Linux install's
  is the reference `cdd2f0c5eff198d4f26b7b5b54ce4930` and is **not**
  large-address-aware (PE characteristics without 0x20); the Windows
  install's is `66a6c2ef97ddea75f43d916aca8d164d`, large-address-aware (the
  4 GB patch). Every address OBNG uses is the same in both (the patch only
  flips the header flag - derived from the flag being the only known
  difference; a byte diff of the two files would settle it).
- **Under Proton the game has 4 GB anyway** (measured, OBNG.dll's memory
  probe, `artifacts/shadow/obng-scene-pass/20261030-101556`):
  `GlobalMemoryStatusEx` reports 4095 MB of user address space for the
  non-LAA image, and the process used **2 136 MB at its peak** (52 %) with
  the prison, eighteen Walkers and this install's mod load - above the 2 GB
  a non-LAA process gets on Windows. So on Linux the large-address flag is
  not what bounds the game; Wine grants the space regardless (observed,
  not read in Wine's source).
- Commit charge stayed at 360-470 MB while the working set was 1.5-2.1 GB:
  under Wine `K32GetProcessMemoryInfo`'s PagefileUsage does not count the
  mapped files (BSAs, textures) that make up most of the working set; the
  address-space number is the one to watch for the "4 GB" question.
- What this means for the 64-bit plan (derived): with this mod load the
  Linux game sits at half of its address space; the wall is a Windows,
  non-LAA problem first, and a texture-mod problem second. Before any
  64-bit host work, measure the same probe with Nadi's full Windows mod
  list (the Windows OBNG.dll writes the same `Probe: memory` line).

## The game heap in a crowd: a fill to a ceiling, not a leak (2026-11-11)

Runs: obng-actors-count with the weather pinned (`set timescale to 0`,
`set gamehour to 12`, `fw 00038EEE`), every OBNG route off
(`tools/hand-scripts/obng-measure-heap-plain.ini`), OBNG.dll `521afa48`,
OBVR.dll `f21ff702`, LINK++ (`LINK.esp` `bb847376`), MoreHeap
DefaultHeapSize 1024 MB on Linux. The heap is MemoryHeap 0x00B02020
(+0x10 top, +0x1C blocks), one `Probe: game heap` line every 10 s.

| Run (artifacts/shadow/...) | Variant | At the full count (about 100 placed NPCs) |
| --- | --- | --- |
| heap-a-baseline/20261111-113811 | all on, 60 s at the full count | still +93 000 blocks, +8-9 MB per 10 s at the end (1.79 M blocks, 450 MB) |
| heap-a-long/20261111-114459 | all on, 180 s at the full count | grows on at that rate, then flat from about 2.10 M blocks, 488 MB |
| heap-c-walkers-off/20261111-114130 | Walkers DLL and esp out | faster (up to +286 000 blocks per 10 s), flat from about 2.09 M blocks, 481 MB |
| heap-b2-long/20261111-115020 | OBVR minimal: Hands off, Body off, Stereo none | flat from about 2.05 M blocks, 469 MB |

- **Measured:** in every variant the heap fills to a ceiling and stays
  there: about 2.04-2.10 M blocks and 469-488 MB with about 100 placed
  NPCs. Nothing grows without bound. Yesterday's "95 000 blocks every
  10 s at a constant count" (obng-actors-count/20261110-225506, -225751)
  is the middle of that fill: those runs ended 20 s after the last NPCs
  came, before the ceiling.
- **Derived:** the fill is the engine's, for the crowd it was given. Its
  speed follows the frame: without Walkers the frame is lighter and the
  fill finishes sooner, with all of OBVR it is slowest. OBVR's share of
  the ceiling is about 19 MB and 60 000 blocks (488 against 469 MB, one
  run each, so the size of that difference is not settled). Walkers
  changes the speed, not the ceiling (481 against 488 MB).
- **Derived, for the Windows crashes of 2026-11-10** (heap 91 % and 99 %
  of 512 MB): a ceiling near 470-490 MB in a crowd of about 100 leaves
  almost nothing of a 512 MB heap. 1024 MB has room for it. Whether the
  Windows crowds were that size was not measured.
- Not run: OBVR with only Full VR off ([Hands] Enabled=0 alone); the
  engine without OBVR (OBVR's harness drives the scenario, and
  `[Camera] HookEnabled=0` stops the harness too); which allocation sites
  make up the fill (`[Probe] HeapCalls`).

## The game heap is one run of pages: VirtualQuery there costs milliseconds (2026-11-14)

- **Measured** (Windows 11, Nadi's session of 2026-11-13, OBVR's capture
  `OBVR-performance-1-45` and its sampler; OBVR `docs/performance-spec.md`,
  "The hand fit's read"): OBVR asked `VirtualQuery` whether a bone's first
  twelve bytes are readable, five times in one read of the first-person
  hands (the count measured on Linux), every 15 frames. On Windows that
  read stalled the frame 13 to 19 ms late in the session and 2 to 7 ms
  early in it; 3070 of its 3168 samples sat in the one system call.
- **Read** (Microsoft's VirtualQuery page; WRK `base/ntos/mm/queryvm.c`):
  the call returns the size of the run of pages with the same state and
  protection from the address on, and scans the run to find it.
- **Derived**: the game heap (MemoryHeap 0x00B02020, MoreHeap's 1024 MB)
  is one committed run - `Probe: game heap` had 112 MB carved at the
  session's start and 624 MB near its end - so a question about an object
  low in the heap walks up to 150 000 pages, and the cost grows as the
  heap fills. Under Wine the same five questions cost well under a
  millisecond together (measured: the whole read 0.18 to 0.23 ms).
- **For a plugin**: never ask VirtualQuery about a heap object on the
  frame's path. A read through `ReadProcessMemory` on the own process
  answers "does this fault" without a scan and without an exception
  (OBVR `99c37b4`); `IsBadReadPtr` raises a first-chance fault that a
  vectored handler sees first (CobbCrashLogger.dll and
  OblivionFrameFixes.dll import AddVectoredExceptionHandler). What the
  read costs on Windows after the change is not measured yet.

## Under Proton the 4 GB is nearly full before a mod adds anything (2026-12-17)

Measured (OBVR session, Linux, Proton cachyos-slr, NVIDIA 620.85, headless harness with the stand-in headset 4036x3376, Nadi's full mod list, OBVR's profiler on): `/proc/<pid>/maps` of Oblivion.exe sampled every 0.5 s, summed below 4 GiB.
- Before JALOD: 1.76 GB used at the main menu, 3.50-3.52 GB on the plateau after a `cow Tamriel 7 3`, peak 3.567 GB; the largest free block 213 MB.
- With JALOD - Cyrodiil + slowLODGen's merged LOD (MergedLOD.esm, 206 MB of merged meshes): plateau 3.56 GB, peak 3.58 GB, largest free block 176-180 MB. About 50-65 MB more.
- One dump at the plateau (with JALOD): 1024 MB the game heap (MoreHeap's initial size, one rwx block), 989 MB `nvidiactl` shared mappings (the driver's mapped GPU memory, DXVK's host-visible chunks), 366 MB private rw, 336 MB reserved (---p), 170 MB libLLVM.so, 159 MB libnvidia-gpucomp.so, 54 MB steamclient.so - 64-bit host libraries of the new WoW64 mode loaded below 4 GiB, eating the 32-bit process's room.
- With JALOD and the profiler's GPU timing on, the game ended without a crash log within 40 s after the load in 5 of 8 runs without WINEDEBUG (before JALOD: 0 of 5; GPU timing off, the profiler off, or WINEDEBUG set: 0 of 6). Derived, not proven: an allocation that did not fit; no DXVK error was logged (DXVK_LOG_LEVEL=warn).

What a modern engine does instead: a 64-bit process. Until then every mapped driver chunk and host library is taken out of the game's 4 GB, so a mod's extra 50 MB can be the one that tips it.
- Later the same day, in and out of buildings (OBVR's tools/hand-scripts/jalod-in-out.txt, twelve loads, no profiler): with JALOD the game ended in 7 of 12 runs, before JALOD in 1 of 3. No exception, no crash log, no core dump, and (WINEDEBUG=+process) no NtTerminateProcess from the game's threads; OBVR's hook on Oblivion.exe's ExitProcess import saw no call. The process vanished from outside Windows' view - not explained by the address space alone (unverified which).

## Correction (2026-12-18): the silent ends in harness runs were the runner's own SIGTERM

Every "the game ended during the script" without a crash log named in this file (the GPU-timing exits, the in/out runs with JALOD, the horde runs' early ends) was the harness runner closing a living game: one look at the process list missed the game, the runner took that as its end and sent SIGTERM 10 s later. Measured: the pidfd tools (tools/exit-status.py, exit-order.py) show the game killed by signal 15 first, the rest of the prefix following; OBVR's tools/exit-trace names the sender, `python3 tools/hand-script-run.py`; the runner's end picture was written 11 s before the game died. A slot's game is known by its working folder, which the game leaves for moments in a load (seen: Data/DistantLOD). Fixed in OBVR ebce1416 (a pidfd on the game); jalod-in-out then 6 of 6. None of those ends says anything about the address space. The player's crash on Windows without the 4GB patch is a real game and stays as written.

## Under Wine, VirtualQuery's free count misses the room above 2 GB (2026-12-18)

The question handed over by the Oblivion Walkers session: every harness slot run starts with about 270 MB of address
space free by OBVR's Memory line (a walk with VirtualQuery, MEM_FREE summed), and 5 of their 10 horde runs that day
did not finish. Measured here with `tools/address-space.py` (`/proc/<pid>/maps` below 4 GiB by what is mapped; a
dump every 10 s through a horde run, `artifacts/address-space/base`, the run
`../OblivionWalkers/artifacts/perf-horde/space-base`) and with `[Probe] AddressSpaceTry` (plugin/src/AddressSpaceProbe.cpp:
a thread reserves one block in falling sizes, frees it at once and logs the largest; run `space-probe2`):

- **The host's view of the same process** (Proton cachyos-slr, the slot with JALOD, the stand-in Dream Air,
  OBVR's profiler with GPU timing on): 2.69 GB used at the main menu, 2.94 GB with 200 walkers placed; free 1150 to
  1400 MB through the whole run, the largest block 864 to 1060 MB at 0x80000000. OBVR's line in that run: 274 MB.
- **By band at the end:** below 0x80000000 free 161 MB (largest 86) - anonymous rwx 1317 MB (the game heap's one
  block of 1026 MB at 0x18070000 among it), reserved 238, anonymous rw 124, wine-mappings 101, PE images 68.
  0x80000000 - 0xC0000000 free 866 MB - nvidiactl 142 MB growing down from the top in 2 and 16 MB pieces, host heaps
  15. Above 0xC0000000 free 142 MB - host libraries 540 MB (libLLVM 170, libnvidia-gpucomp 161, steamclient 54,
  libnvidia-glcore 30), host heaps 240, nvidiactl 85.
- **The probe:** at a moment VirtualQuery called 153 MB free with a largest block of 15 MB, VirtualAlloc
  (MEM_RESERVE) got one block of 992 MB at 0x80000000 (912 MB 15 s later; top down 248 MB at 0x9F800000).
- **Derived:** Wine's VirtualQuery reports the gaps outside its own reserved areas as not free (they belong to the
  host's mmap), but VirtualAlloc can take them. A count of MEM_FREE under Wine is roughly "free below 2 GB" and
  understates the room by about 1 GB here. "147 MB left" in a crash line of OBVR's is not the room left.
- **So the address space is not established as what ends the horde runs.** The ends are still there: `ll-check2`
  and `space-probe2` both ended with the mark "ready" as the last one ("the game ended during the script", no crash
  log, no core dump in coredumpctl, nothing in proton.log), like four of the Walkers session's runs. In
  `space-probe2` the probe itself may be the cause - it holds up to 1 GB for a moment, and a host mmap meanwhile
  can fail - so that run says nothing about the game. Unverified what ends them; the next step is the process's
  last signal or exit status from outside (strace of the game's threads for signals and exit_group, or the wait
  status in the runner).
- **Against the dump of 2026-12-17 above:** nvidiactl was 989 MB then and is 209 MB now, the host libraries were
  the 64-bit ones of the new WoW64 mode then and are lib32 now. Not looked into; the two dumps are not the same
  setup.
- **Levers, should the room below 2 GB ever be the limit (not built, not measured):** libLLVM's 170 MB (an NVIDIA
  card does not need it; which Vulkan or GL driver loads it is unverified), MoreHeap's 1024 MB initial block
  (624 MB of it carved late in a long session, measured 2026-11-14).

**What ends those runs (2026-12-18, later): the harness's own runner, not the game.** Measured in three steps:
`tools/exit-status.py` (the game's exit status from a pidfd, without tracing it): in 2 early ends of 8 short runs
the game was killed by SIGTERM about 36 s after its start - no exit of its own, no crash. `tools/exit-order.py` (a
pidfd on every process below the runner; 8 more runs flown alone, 2 early ends,
`artifacts/address-space/end-175312.exit`): the game is the first process to end, the prefix's other processes
follow within 80 ms with exit code 0, then Proton and the container - the same order as at a normal end. The OBNG
LOD session's signal trace loaded into the game (OBVR `tools/exit-trace`; `artifacts/address-space/trace/end-175857`):
the SIGTERM's sender is `python3 tools/hand-script-run.py ...`, the run's own runner. Read there: the script loop
takes one look at the process list that misses the game as "the game ended", and its cleanup (`close_game`) sends
SIGTERM to the game it finds again 10 s later. The miss falls into the load after the mark "ready". A fix (the
game's end taken from a pidfd) is in OBVR's working tree. Fixed in OBVR `ebce1416` (the OBNG LOD session; 6 of 6
JALOD in/out runs pass, the list missing the living game in 4 of them). Why the list misses, measured once by that
session: a slot's game is found by its working folder, and the game leaves that folder for moments in a load (the
cwd read `.../Oblivion/Data/DistantLOD` at the miss) - not an empty cmdline read, which was my guess.
So neither the address space nor JALOD is behind "the game ended during the script" in these runs, and the lever
list above answers a question nobody has at present. The Walkers session's one access violation (kernel32+FCF5 in
the "200" phase) is a separate thing, not looked at.

## Six market returns with full update rates on Deck, 2026-12-29

**Measured.** 4ee22ba group1 DLL b1e9f0df4362a550, frame recorder
a148a14 ea3a743c68de1b75. [Desktop setup](menu-open.md#market-return-with-a-full-rate-desktop-profile-on-deck-2026-12-28),
full-rate profile a41094df7af7635d, LoadingBarWait=0, no cell animation
prefetch. The original omits OBNG. The two OBNG runs differ only in
SoundReserve. Generate the 506 s script 3e50d96396b5ca35 with
`python3 tools/bench/frames/returns.py --cycles 6`. Report with the
same tool at 10b04a6 using --run, --host and --allow-missing-eyes.
All three exclusive slot 1 runs finished every mark at 1280×800.
Each harness verdict is FAIL solely for three absent headset lines
in desktop mode. AC, no swap. Times in ms, slot IDs on 20261229.

| Run | Startup / save / first market | Woods load mean / max | Return load mean / max | Physical reads MiB |
|---|---:|---:|---:|---:|
| 010342 original | 2102.1 / 2677.2 / 2652.0 | 2685.2 / 2805.8 | 2415.2 / 2509.3 | 36.2 |
| 011626 OBNG, reserve off | 498.1 / 2665.8 / 2222.6 | 2491.1 / 2573.6 | 2163.5 / 2244.3 | 7.2 |
| 012523 OBNG, reserve on | 498.3 / 2663.7 / 2224.3 | 2517.5 / 2561.8 | 2164.4 / 2255.2 | 3.3 |

**Measured.** Pooled main-loop intervals after the first three seconds
inside each visit. The first market stands outside both groups.

| Run | Woods mean / p95 / p99 / max | Over 60 Hz | Return mean / p95 / p99 / max | Over 60 Hz |
|---|---|---:|---|---:|
| 010342 | 7.306 / 8.345 / 10.659 / 18.293 | 1/13950 | 6.440 / 7.599 / 9.974 / 30.504 | 13/15831 |
| 011626 | 7.079 / 7.916 / 10.018 / 15.369 | 0/14403 | 6.360 / 7.496 / 10.018 / 38.577 | 3/16028 |
| 012523 | 7.124 / 8.163 / 10.153 / 15.578 | 0/14311 | 6.252 / 7.250 / 9.838 / 23.480 | 3/16304 |

**Measured.** Sample once a second from the process in the slot.
The six columns after the peaks are mean anonymous RSS on each
settled market return, in MiB.

| Run | Peak RSS (VmHWM) | Sampled peak anonymous | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 010342 | 477.5 | 337.0 | 329.7 | 332.2 | 332.5 | 331.6 | 332.8 | 335.8 |
| 011626 | 534.8 | 393.8 | 372.3 | 371.8 | 379.3 | 384.6 | 387.0 | 393.2 |
| 012523 | 531.7 | 389.2 | 364.8 | 364.5 | 375.2 | 381.4 | 384.1 | 388.6 |

**Measured.** Final summaries of the 27 game pools show 46.9 and
46.7 MiB committed, peaks 57.1 and 56.8 MiB. Both ran page release
56 times, totalling 1299.38 and 1308.79 ms with single maxima 209.594
and 206.426 ms. These are inclusive calls and can fall inside loads.
The WAV payload and capacity are [separate counters](menu-open.md#wav-cache-allocation-and-failed-reads-on-deck-2026-12-28).
Across the six market windows, mean device-wide VRAM usage ranged
from 443.2 to 447.8 MiB and GTT usage from 1397.6 to 1420.6 MiB.

**Derived.** The repeat loads were shorter with both OBNG profiles.
Disk cache state differed and the reserve run saw 0–2 active fighters
in the woods against zero in the others. Neither the startup difference
nor the frame extremes isolate the effect of WAV reservation. The
anonymous growth between returns 1 and 6 was 6.1 / 20.9 / 23.8 MiB.
**Unverified.** Its ownership and whether it eventually levels off.
Process RSS, committed pool pages and device-wide GPU counters have
different scopes. None measures free contiguous 32-bit address space.

### Timing the menu boundary

**Read.** [FrameTrace](../tools/bench/frames/FrameTrace.cpp) records a
Swap start and end and the menu result from 0x00578F60 at that exit.
[returns.py](../tools/bench/frames/returns.py) with --transitions
starts at the out or back script mark. Require exactly one observed
entry into menu mode and one return to play before the next mark.
The initial gap runs between the last non-menu and first menu Swap
ends. The tail runs from that menu end to the first non-menu end.
The full duration also includes the time from the mark before the gap.

**Measured.** Reanalysis of the same three runs above. All 12 moves
in each run had the required edges. Means and maxima in milliseconds.

| Profile | Initial gap | Menu tail | Mark to non-menu | OBVR load trace |
|---|---:|---:|---:|---:|
| Original | 2918.14 / 3190.13 | 284.04 / 288.55 | 3224.30 / 3500.02 | 2550.18 / 2805.80 |
| OBNG, reserve off | 2556.82 / 2753.33 | 342.57 / 359.57 | 2921.80 / 3116.08 | 2327.32 / 2573.60 |
| OBNG, reserve on | 2565.46 / 2768.41 | 302.29 / 365.26 | 2889.50 / 3112.35 | 2340.93 / 2561.80 |

**Derived.** The load-trace duration alone misses part of the interval
containing these loads. **Unverified.** Time from actual command
dispatch, the end of the fade, input responsiveness and the cause of
the change in the menu tail. A scripted mark precedes its command.

## Ordering free blocks before decommit, 2026-12-29

**Read.** MemoryPool::FreeUnusedPages at 0x00402640 takes the heap
lock at 0x00402651. The first empty committed page and at least two
free blocks lead to the call at 0x00402697, MemoryPool::MergeSortList
at 0x00402190. It compares unsigned addresses (0x00402215), fixes
both links and returns the head, stored at +0x44 by 0x0040269C.
The allocation path at 0x00402480 and the PC1.2.1 MemoryPool layout
agree on the stride (+0x100), page use table (+0x108) and reservation.
One 16-bit entry per 4096-byte page, 0xFFFF uncommitted. The original
code unlinks whole pages, decommits at 0x004026F2 and updates counts.

**Derived.** Class A, 05bc28c. [PoolOrder](../src/engine/memory/PoolOrderLogic.h)
indexes exact free slots in address order. It reads through the original
links once. A page bitmap and per-page words represent the observed
set. Only set bits emit a block. One 296,960-byte workspace at startup.
Check the full sort and release loops before changing the one call.
Reject reentry, small lists, unsupported shapes, out-of-pool, unaligned,
duplicate or uncommitted blocks, a count mismatch and scratch exhaustion
before writing anything. A refusal calls the original. This changes
neither eviction policy nor the amount or order of pages to release.
[Route] PoolOrder=1 computes the index, uses the original and compares
its returned head and every previous and next link. Mode 2 writes
the ordered links. Absent or 0 leaves the original sort.

**Measured.** The 32-bit mapped EXE test compared 381 orderings and
371,043 blocks across strides 8 through 512 by four, including
ascending, descending and shuffled links. All bytes agreed. The pure
logic tests, also on 64-bit ASan and UBSan, included the 4 GiB boundary,
malformed lists, exact capacity and fallback without writes.

**Measured.** 05bc28c DLL 207b3c788f92d0af. Game shadows
20261229-014843-slot1 (the [actor comparison](../docs/subsystems/scene-update.md#directed-rounding-in-the-bound-root-2026-12-29))
and 015252-slot1 (two market trips) compared 8 lists / 9,608 blocks
and 104 / 1,585,955 respectively, zero mismatches. Seven small lists
took the original. On the trips the four longest release calls
started 0.07–0.19 s after the out and back marks, in intervals
entering the loading menu. During the longest release, committed memory fell from
51.92 to 27.81 MiB. No release this large occurred in the fight.

**Measured.** Exclusive ABBA, same 05bc28c DLL and checked full-rate
INI 9c49edddf44c41ad plus SoundReserve=1, PoolOrderTiming=1, summary
every 5 s. A uses the original sort through the timer, B uses
PoolOrder=2. Same settings in the market shadow except PoolOrder=1.
Use the [six-trip setup](#six-market-returns-with-full-update-rates-on-deck-2026-12-29)
with --cycles 2 (b77a32f3608c18dc), [pools.py](../tools/bench/frames/pools.py)
and returns.py --transitions. All five market runs finished at 202 s,
1280×800. Harness FAIL solely for the three absent headset lines.
Times in milliseconds. Each run had 24 releases including startup.

| Slot 1 on 20261229 | Mode | Sorts / blocks | Sort total / max | Release total / max | Peak RSS MiB |
|---|---|---|---|---|---:|
| 015644 | A | 112 / 1,577,596 | 346.712 / 138.699 | 485.912 / 205.622 | 507.2 |
| 020044 | B | 116 / 1,601,254 | 30.692 / 7.074 | 169.821 / 65.929 | 506.7 |
| 020436 | B | 111 / 1,595,181 | 30.203 / 7.041 | 172.159 / 68.618 | 508.4 |
| 020828 | A | 111 / 1,602,525 | 356.642 / 135.561 | 493.862 / 198.052 | 511.1 |

**Measured.** B indexed 3,196,030 blocks. Thirteen small lists with
405 blocks went to the original. No other fallback. The committed
decreases at the four long events per run summed to about 60–61 MiB
per run in both modes. These before and after counts are unlocked.
The longer menu tail in the first A (351.16 ms mean, second A
189.31) is outside the release. Load averages weight the eight
moves per mode equally. Frames pool complete intervals in the
settled woods and return windows.

| Scope | A mean / max | B mean / max |
|---|---:|---:|
| One sort, including fallback | 3.154 / 138.699 | 0.268 / 7.074 |
| One release, including sort | 20.412 / 205.622 | 7.125 / 68.618 |
| OBVR load trace | 2308.30 / 2441.50 | 2303.74 / 2463.30 |
| Gap into menu | 2546.34 / 2730.77 | 2456.68 / 2601.17 |
| Mark to non-menu | 2839.67 / 3047.66 | 2682.37 / 2830.72 |
| Settled frame | 6.575 / 23.402 | 6.791 / 26.099 |

**Measured.** Settled p95 / p99 7.930 / 9.967 versus 7.975 / 9.902,
over 60 Hz budget 4/20,672 versus 1/20,012. Active combatants zero
on A, zero to two in the woods on B.

**Derived.** Enable PoolOrder=2 in the player example. The sort
and the peak release both fell in both B runs. The mean release
saving summed over a run is 318.9 ms. **Unverified.** Attribution of
the full 157.3 ms per transition difference to sorting. Menu tails and
load traces varied. No frame-rate gain and no measured effect in a
modded heap or in SteamVR.

## Batching adjacent pool pages, 2026-12-29

**Read.** MemoryPool::FreeUnusedPagesForAllPools at 0x00402740 calls
0x00402640 at 0x00402770 with the outer pool lock held from 0x00402765
through 0x0040277A. The constructor at 0x00402324 reserves one contiguous
region per pool. At 0x004026F2 the free list no longer needs the page.
The indirect call through 0x00A28084 agrees with the VirtualFree import
and the destructor at 0x00402412. The next instruction at 0x004026F8
discards the result. The page state at +0x108 and count at +0x118
are updated by the original. Microsoft documents [decommitting a
range](https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-virtualfree)
including pages already decommitted.

**Derived.** Class B, e361922. Delay the decommit until the next gap or
the return from that pool, before the outer lock releases. Combine only
adjacent aligned pages from that reservation. Keep the order and call
the original import directly for an unexpected shape or outside that
call. Retry a failed range one page at a time. Refuse a changed import,
constructor or either release body. The route checks both sites before
installation and reverts a partial write. Each thread has its own
current context. No new thread or background release.

**Measured.** The 32-bit test executed 0x00402740 on 1,016 synthetic
pools. It checked the pool, live payload, ordered addresses after
expanding ranges and lock depth, protecting decommitted pages against
later access. The original issued 11,176 single decommits and the
replacement 4,318 calls. Pure tests included every subset of 14 pages,
range boundaries, failure, retry and reentry, also on 64-bit ASan/UBSan.

**Measured.** Same two-trip setup as [the sort](#ordering-free-blocks-before-decommit-2026-12-29),
PoolOrder=2 on both sides, DLL 25ae1ce20eb3c677. All slot 1,
exclusive flat, no SteamVR, 1280 × 800. Each script finished at 202 s,
runner FAIL only for three absent headset lines. Mode 1 at 023248 kept
the individual calls and predicted 641 for 15,511 pages. Use
[pools.py](../tools/bench/frames/pools.py) with the checks in e731702.
Mode 0 issues individual requests. Mode 2 issued 1,401 calls for 32,991
pages with zero refusals, retries or reported failures. Counts are for
complete summaries only. Each timing run included 24 release calls.
All times in ms. Peak sums are the sum of pool commit decreases during
the large releases, from unlocked counters.

| Slot 1 on 20261229 | Mode | Pages / calls | Release total / max | Peak sums MiB | Peak RSS MiB |
|---|---:|---|---|---:|---:|
| 023642 | 0 | uninstrumented | 171.520 / 64.380 | 60.7 | 512.2 |
| 024034 | 2 | 17,426 / 692 | 53.621 / 14.941 | 67.8 | 515.0 |
| 024426 | 2 | 15,565 / 709 | 47.256 / 14.774 | 60.6 | 512.2 |
| 024818 | 0 | uninstrumented | 178.547 / 67.193 | 62.4 | 516.5 |

**Measured.** The 48 calls per side averaged 7.293 / 2.102 ms, maximum
67.193 / 14.941. Across four moves per run and startup the release
total decreased by 124.6 ms per run. Eight moves per mode, mean / max
in ms from returns.py --transitions. The first menu Swap can include
an entire load.

| PoolBatch | OBVR load | Menu entry interval | Menu tail | Mark to resumed non-menu Swap |
|---|---|---|---|---|
| 0 | 2331.47 / 2482.70 | 2489.87 / 2613.42 | 270.35 / 355.71 | 2781.23 / 2967.92 |
| 2 | 2360.21 / 2561.10 | 2497.66 / 2644.73 | 265.19 / 356.02 | 2784.50 / 3000.38 |

**Measured.** Settled woods and repeat market intervals pooled, after
three seconds, mean / p95 / p99 / worst in ms. A 6.555 / 7.477 /
9.944 / 39.988 (2 of 20,737 over 16.67 ms), B 6.869 / 8.165 /
10.339 / 15.860 (0 of 19,786). A had zero active fighters and B
had 0–2 in the woods. **Derived.** The two B release peaks are each
below either A peak. The same shortening does not appear end to end.
The actor mix, amounts decommitted and variation outside the release
preclude a frame-time or loading win. The player example uses 2 for
the shorter allocator pause. **Unverified.** Real allocation failure,
another OS, player mod packs and SteamVR.

## Which address range grows across revisits (2026-12-29)

**Read** at MemoryHeap 0x00B02020 in Steam 1.2.416 and PC1.2.1
MemoryHeap.h. The wrapper 0x00401F00 supplies the manager to Allocate
0x00401AA0. The base at +18 participates in allocation at 0x00401CE9 and
release at 0x00401D66. The carved end at +10 advances at 0x00401D0C.
The block count at +1C grows at 0x00401CB3 / 0x00401D05 and falls when
blocks merge at 0x00401971 / 0x0040198F or retract at 0x004019F2. The
free count +28 changes at 0x0040164C / 0x00401711. **Derived** in steady
state, subtract the free count to estimate the number of blocks in use.
Neither count gives the number of live payload bytes.

**Measured** on exclusive 1280×800 desktop runs with the same stock DLC,
game settings and stand-in, no SteamVR. All scripts finished. The runner
failed only the three absent headset lines. Linux `host.py --memory-map`
sampled the slot process about eight seconds into each marked visit. Use
`segments.py` and `regions.py` from 1c16e93. These diagnostics include
mapping reads taking tens of milliseconds. Exclude them from speed claims.

**Measured** on the six-return script 3e50d96396b5ca35, 20261229-032125-slot1
without OBNG and 20261229-031229-slot1 with 2d2c25d, DLL 23683ea5615e2ca8,
INI 73d83567723b3444, PaletteRows=2, SummaryEverySeconds=5 and archive
timing. Anonymous resident MiB from first to sixth market return were
330.3 to 336.6 and 368.2 to 378.8 respectively. In the mapping at
18070000..28070000 these were 141.6 to 148.9 and 145.6 to 151.6.
**Unverified** ownership in these two runs. They predate the range probe.

**Measured** on the twelve-return script e4c357e8b2158080, generated with
`returns.py --cycles 12`. Run 20261229-034837-slot1, range probe cfb2e5c
in aa06a5a, DLL 118ed0cf38f3f754, same base INI, PaletteRows=2, Memory=1,
PathQueue=1 and SummaryEverySeconds=3. 327 summaries gave one range
18070000..28070000, fully mapped, no crossing residency at the 25 marks.
The midpoint and nearest summary were within 1.446 seconds. Each summary
is an unlocked sample. Amounts below are MiB. Outside includes anonymous
copies of file pages and memory used by the runtime.

| Market return | Carved | Peak | Blocks | Free | Anonymous inside | Anonymous outside |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 142.92 | 144.55 | 157629 | 6724 | 145.56 | 222.27 |
| 3 | 141.22 | 144.55 | 171436 | 10794 | 145.56 | 221.37 |
| 6 | 152.93 | 154.53 | 190667 | 15716 | 155.56 | 224.68 |
| 9 | 169.91 | 172.35 | 208900 | 19561 | 173.56 | 227.53 |
| 12 | 186.20 | 187.79 | 226596 | 24015 | 189.56 | 231.37 |

**Derived** from returns 1 and 12, 44.00 of 53.10 MiB growth lay inside
the game heap. The count less free rose from 150905 to 202581 (+51676).
The initially stable carved end hid a change in occupancy. **Unverified**
whether the retained allocations are useful cache entries, leaked objects
or a mix. Neither attributing this to the plugin nor reclaiming memory by
age alone follows from these counters.

## Outstanding allocation requests in the unmodified engine, 2026-12-29

**Read** at 0x00401F00 and independently in PC1.2.1 MemoryHeap.
A wrapper caller puts its return address three words above the
one at 0x00401F11 on entry to 0x00401AA0. At 0x00889650 the Havok
allocator adds 16 bytes, calls the jump at 0x00401E20 and returns from
that call at 0x00889664. At 0x0070B9A5 the node clone asks for 220
bytes. At 0x007295D9, 0x007296F0 and 0x00729919 the geometry loader
0x00729450 stores returned arrays at +1C, +20 and +28. The base morph
constructor 0x0055C6E0 stores the buffer at +0C at 0x0055C7AF.
Its destructor 0x0055AFC0 calls the release wrapper at 0x0055AFD1.
Each return address below follows an observed allocation call. Names
use PC1.2.1 as the independent index.

**Measured** on c2ee08e, [OBNGHeap](../tools/bench/frames/README.md#attribute-live-heap-requests)
02e795603cf47a81 plus OBNGFrames fda64c146b060421 and OBVR
16f19d0903a2b857, **without** the OBNG runtime. 20261229-041709-slot1,
exclusive desktop 1280×800, no SteamVR, stock plugins, OBVRHarness,
six trips 3e50d96396b5ca35. Completed, only the three absent headset
checks failed. 177 asynchronous scans (3.193 ms mean / 3.991 max)
with zero lost, overflow or unmatched events. No frame comparison.
These are live requests inside the game heap at the point of observation,
excluding external and pool allocations, allocator padding and headers.

| Return address | Allocation | Change in live blocks, market 1 to 6 | Change in requested bytes |
| --- | --- | ---: | ---: |
| 0x00889664 | bhkMemory::allocateChunk | 9669 | 2109120 |
| 0x0070B9AF | NiNode::CreateClone | 5665 | 1246300 |
| 0x00716AF5 | NiStringExtraData::CopyMembers | 3107 | 908916 |
| 0x007295D6 / 0x007296ED / 0x00729916 | NiGeometryData::LoadBinary | 723 | 5886592 |
| 0x0055C7A7 | BSFaceGenBaseMorphExtraData constructor | 160 | 1433484 |
| 0x007B7A44 / 0x007B7A62 | CreateTangentSpaceSimple | 320 | 1931448 |
| 0x00725FAE | NiAdditionalGeometryData buffer | 64 | 1177296 |
| 0x0072DA2E | NiSkinPartition::Partition::LoadBinary | 110 | 1194928 |
| 0x0071FF70 | triangle data | 60 | 1013700 |
| These twelve sites | | 19878 | 16901784 |
| All sites, net | | 21786 | 22196884 |

**Measured** nine seconds into successive returns, requested MiB
102.177, 105.389, 110.356, 115.133, 118.856, 123.346. The total
matched the separate block count less free at every market mark
and differed by one block at one of six woods marks. At the woods
the same twelve sites account for 18366495 of 23575623 additional
bytes. **Derived** a reproducible retention problem without the OBNG
runtime, with 76.1% of the net market growth at those sites. This
does not identify the last holder of any object. **Unverified**
how much is eventually released, and whether it happens without
the test environment or in another load order.

## Which loads leave requests behind, 2026-12-29

**Read** at 0x00441EF6 and 0x00442406 in TES::AttachModel 0x00441EF0,
at 0x004E4104 and 0x004E4679 in TESObjectREFR::Load3D 0x004E4080
and at 0x00521B21 in TESNPC::Clone3D 0x00521A40, independently
identified in PC1.2.1. The diagnostic uses the reference, not its base
form. A thread-local scope credits nested requests to the innermost
actor call. Other allocations have a separate bucket.

**Measured** on 575a179, 20261229-042655-slot1, same exclusive desktop
settings, script, save and frame trace as 041709, still without OBNG.
OBNGHeap f5a96a82ab94206c with OBNG_HEAP_ACTORS=1. Completed 506 s
at 1280×800. The three absent headset lines were the only failed check.
177 scans. All thirteen visit samples agreed with heap blocks less free.
No timing claim. The table excludes the initial load and compares returns 1 and 6.

| Attribution | Live requests, first to last | Requested bytes, first to last |
| --- | ---: | ---: |
| 35 references | 17447 to 35193 | 14220237 to 21743199 |
| All calls | 151647 to 173191 | 107443270 to 132748747 |

**Measured** fourteen dynamic IDs in FF000BD0..FF000BDF each added
exactly 204, 206, 209 or 212 requests per subsequent return. FF000BD2
left 212, 424, 636, 848, 1060 and 1272 at the market. Its woods counts
were each 66 higher. Two guards matched by ACHR and NPC_ in Oblivion.esm
behaved differently. At the six woods stops, 0001C32D (night patrol)
left 172, 342, 342, 342, 342, 342. At the last four market returns
it also held steady at 342. The day patrol 0001C322 left 1, 1, 172,
343, 513, 683 at those woods stops.

**Derived** actor scopes explain 82.4% of net request growth but only
29.7% of net requested bytes over these five increments. Fourteen
dynamic references alone account for 14595 of 21544 additional requests.
**Unverified** whether each group belongs to the actor, its skeleton,
physics, shared data or an asynchronous job. Allocation context cannot
identify a last owner. Do not free by reference ID or visit count.

## Which models reached the heap release, 2026-12-29

**Read** 0x004E135E..0x004E138A in TESObjectREFR::Set3D 0x004E0F80,
also named in PC1.2.1. ESI holds the old model from reference +3C.
0x004E1368 takes its +4 field and 0x004E136C calls the decrement
through 0x00A2807C (PE imports and LockProbe agree). A nonzero
return skips the virtual call at 0x004E1382. The reference clears
+3C either way. The harness observer 47ff5b6 returns that same result
from the same import. It registers a new generation for a reused
address after an observed free. A free means entry to the original
MemoryHeap::Free 0x00401D40 for that address.

**Measured** on 47ff5b6, 20261229-044838-slot1, same exclusive desktop
settings, unchanged engine, two trips b77a32f3608c18dc. OBNGHeap
f2aacc713c76bddb with OBNG_HEAP_ACTORS=1 and OBNG_HEAP_ROOTS=1.
Completed all 202 s. Only the absent headset check failed. The earlier
044728-slot1 lost its runner to SIGTERM. The token-checked orphan was
stopped and its partial trace excluded.

| At last scan | Static IDs | Dynamic IDs | Total |
| --- | ---: | ---: | ---: |
| No observed drop | 13 | 0 | 13 |
| Dropped to zero and free seen | 25 | 9 | 34 |
| Dropped with 1 to 51 remaining, no free seen | 21 | 40 | 61 |

**Measured** 108 generations across 49 references. Zero missed associations,
duplicate drops or frees preceding the sampled drop. All 34 zero returns
reached the free within 170.6 µs. Night guard 0001C32D left 13, 50 and
36. Its first generation had still not reached the free 167.8 s later.
Day guard 0001C322 reached zero twice and retained one attributed
allocation at both woods marks. FF000BD2 left 12 and 13, with 204 and
408 outstanding requests after return. That dynamic ID showed 212 per
trip in 042655. Do not equate dynamic IDs across processes.

**Derived** a heap decommit policy cannot account for the difference
between these two paths. The old model still had a positive count
at the branch in 61 cases. **Unverified** whether each reference is
legitimate, whether it will be released later and which objects keep
it alive. Never turn a positive result into zero.

## Virtual space and resident pages after twelve trips, 2026-12-29

**Measured** same 962-second market and woods experiment as the
[range probe](#which-address-range-grows-across-revisits-2026-12-29),
script e4c357e8b2158080, original game files and official DLC,
OBVRHarness, 1280×800 desktop, 8000/7000 grass, unthrottled AI and
sound. No SteamVR. Exclusive Deck slots, AC, power cap 15 W.
OBVR 16f19d0903a2b857,
returns.py, segments.py and address-space.py --segments at
f5a616e. Initial entry, twelve departures and twelve returns,
plus the startup and save loads. Both reached all 25 sampling
points. Harness failures limited to the three missing headset
lines when rendering without VR. No process swap observed.
The extra process mapping reads preclude a frame timing claim.

- A, 060431-slot1, used OBNGFrames fda64c146b060421 without
  OBNG. The same 256 MiB mapping was present at 18070000..28070000
  on every return. At initial entry it extended to 28270000. **Unverified** ownership
  of that mapping in A without an internal probe.
- B, 034837-slot1, used OBNGFrames ea3a743c68de1b75 and aa06a5a, DLL 118ed0cf38f3f754, INI 73d83567723b3444
  with PaletteRows=2, Memory=1, PathQueue=1 and three-second
  summaries. The range probe confirmed that mapping as the
  game heap. The anonymous delta below uses source KiB before
  rounding the endpoints to two decimals.

**Measured** 20261229. Per-process MiB from the Linux maps. R1 and
R12 are the first and last returns. The low and high columns give
the range of the largest unmapped interval across all 25 samples
below and above 2 GiB respectively, excluding the first 64 KiB and
addresses beyond 4 GiB. See [the calculation](../tools/bench/frames/README.md#virtual-address-gaps-at-the-same-visits).

| Run | R1 → R12 anonymous | Delta | R1 → R12 anonymous in 18070000..28070000 | Peak VmHWM | Largest low | Largest high |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| A | 326.13 → 371.27 | +45.14 | 139.56 → 181.56 | 510.25 | 243.81 | 1459.50–1478.00 |
| B | 367.84 → 420.93 | +53.10 | 145.56 → 189.56 | 563.34 | 234.00 | 1459.63–1477.50 |

**Derived** the original already exhibits the growth. A steady
largest low mapping gap coexisted with 42 and 44 MiB of additional
resident pages inside an existing address range. The per-visit
read cost was 22.04–28.85 ms in A and 22.85–28.77 in B.
**Unverified** how much Windows would let the process reserve.
The observer DLL hashes differ, even though both are FR01 and
the FrameTrace.cpp code at a148a14 was unchanged between builds.
Do not attribute the difference between A and B to OBNG.

**Measured** [repeat with one observer DLL](deletion-queue.md#twelve-returns-with-the-same-observer-2026-12-29).
The 064434-slot1 control grew 49.93 MiB in anonymous memory,
42.00 MiB inside the game heap. With the same OBNG build and
only Engine Crash Fixes' queue service added, 062111-slot1 grew
1.76 MiB, zero inside the heap across all twelve market returns.
