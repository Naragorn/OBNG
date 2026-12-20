# AssetOptimizer and missing DDS mipmaps

## Operation

**Read, OBNG `9dd1bf2`.** The player INI enables `AssetOptimizer=1` under
`[Route]`. Set it to 0 to turn off the scanner, converter and hook. A missing
`OBNG-texconv.exe` next to OBNG.dll leaves the original path intact. From
`e90ed6e` onwards an unrecognized owner or a modified import also disables
the route. The verified Engine Refinements beta can share the texture path.
No separate OBSE plugin, ESP or change of mod priority is required.
Only the lower levels go into `%LOCALAPPDATA%\OBNG\DDS-v1`, inside the game's
prefix on Proton. To clear the cache, close the game and remove that folder.
Unused entries can remain on disk until cleared.

**Read.** The worker starts once on the loose listing or first texture creation.
Each launch enumerates `Data\Textures`, reads headers and hashes the complete
eligible inputs. File name, timestamp and size alone cannot identify the winning
mod. SHA-256 covers the entire original including the header. The folder version
fixes the converter and flags. Identical inputs share a result. A changed input
cannot hit the previous entry by its name. No per-frame check.

**Read.** Eligibility requires a single tightly packed 2D level, sides between
64 and 8192, both powers of two, and up to 16 MiB of pixels. Supported layouts
are DXT1/3/5 and selected 32-bit RGB/BGR masks with optional alpha. Cubemaps,
volume textures, DX10, existing mip chains and unexpected lengths pass through.
The low-priority worker passes only disposable copies to Microsoft's x64
[DirectXTex texconv](https://github.com/microsoft/DirectXTex/releases/tag/dec2026)
with `-dx9 -sepalpha -m 0 --single-proc -nogpu`. A batch holds up to 32 files
and 32 MiB. The pinned executable's byte count and hash are checked at launch.
Each output is checked separately for format, dimensions, layout and chain
length. The worker discards the converter's top level and publishes the lower
levels with a checksum over source identity and payload by a same-volume rename.

**Read, Oblivion.exe 1.2.0416.** The argument pushes end at 0x007610D2.
At 0x007610D3, `E8 F0 09 24 00` calls 0x009A1AC8. Its `FF 25 64 83 A2 00`
jumps through import 0x00A28364, D3DXCreateTextureFromFileInMemory. Independent
checks include NiDX9SourceTextureData.cpp line 491 in the matching decompilation
and [ResampleCache.cpp](https://gitlab.com/arafuse/protopluginobse/-/blob/1.0.0b/ProtoPlugin/Refinements/ResampleCache.cpp).
The installer checks both instruction sequences. See the [overlap report](other-plugins-code-patches.md#engine-refinements-alongside-obng-2026-12-20).

**Read.** The hook matches actual source bytes on a texture creation event,
including data from archives or virtual folders. On a hit it attaches the tail
in memory, retaining the original top level. Only flags, level count and caps
change in the header. A failed cached upload retries the exact original.
On a miss the game uses the original immediately. A bounded queue copies
eligible missing inputs for later use. The worker warms previously seen stream
entries after loose files. There is no full archive scan or NIF conversion.
Resident tails are limited to 64 MiB. The pending queue allows 16 MiB plus
one header and tracks up to 4096 unique requests per process. The game can
still spend CPU time hashing and copying at upload. First use can precede
conversion. Cache space and RAM limits can leave a source on its original path.

## Validation on 2026-12-20

**Measured, class C, `9dd1bf2`, DLL SHA-256 prefix `7dfa62d80fa35dd6`.**
Tolerance is zero differing bytes in level zero and between fresh and
reloaded output. Expected mip count, dimensions and byte lengths must match
exactly. New lower levels are the intentional change. In the x86 Windows
integration test under Wine with the real x64 converter, 371 read-only
copies from the Better Cities profile gave 346 distinct entries, 47,598,300
bytes of lower levels and zero rebuilds on the second scan. All 371 full
resolution levels and warm outputs matched exactly. All input hashes still
matched. The corpus included 99 DXT1, 86 DXT3, 125 DXT5 and 61 uncompressed
textures. Five DXT3 headers declared linear size with a zero field. Their
complete block counts matched the file lengths.

**Measured.** The same suite covered replacements preserving size and time,
added and deleted files, identical content moving between stream and loose
data, corrupt cached payloads, a missing or modified converter and a rejected
image in a valid batch. Native tests cover invalid headers, unsupported formats,
top-level preservation and D3DX failure followed by the original. All 107
engine and 76 plugin tests passed in the 32-bit build.

**Measured.** Functional runs used Linux/Proton, the 107-entry profile of
`ef7ac44`, OBVRHarnessMOO, full rendering settings for texture coverage,
`--parallel --headless --no-steamvr --no-jalod` and the Market District then
Anvil in `tools/hand-scripts/obng-dds-cache.txt`. VR used the Dream Air
stand-in at 4036 by 3376 per eye and 90 Hz. The camera log reached both
destinations. Summary interval counts are successful uploads, including
repeat uses. They cover the session, including loading screens.

| Run on 20261220 | Checked loose | Built | Reused | Warm stream | Logged uploads | D3DX retries / errors |
|---|---:|---:|---:|---:|---:|---:|
| OBVR, 185109-slot1 | 7,578 | 0 | 346 | 103 | 115 | 0 / 0 |
| OBVR alongside Engine Refinements, 185251-slot1 | 7,578 | 0 | 346 | 104 | 113 | 0 / 0 |
| Monitor, 185425-slot1 | 7,578 | 0 | 346 | 107 | 116 | 0 / 0 |

**Measured.** Both VR scenarios passed. The monitor run used the Linux
player's INI plus the switch and five-second logging. It set Render Enabled
to 0 and Stereo to none. The runner reported FAIL because the stand-in
headset check still required eye textures and IPD. That was its only
reported failure. The script finished all five marks without a warning.
Screenshots 03 and 05 showed the Market District and Anvil Docks. The
counts above are from OBNG.log. The first three numeric columns refer only
to the startup scan. Streamed sources can still add new entries later.

**Measured.** The preceding development DLL `9e72e78ea24f4708`
(184925-slot1) built the remaining 240 entries when this profile replaced
a smaller one with 106 reusable entries. The final DLL adds independent
validation of mixed batches when texconv exits with code 1.
**Unverified.** Frame-time and startup-time changes, native Windows play,
optical quality in a physical headset and SteamVR behavior. These are
functional checks. No FPS or loading-time gain is inferred.

**Measured.** The Linux and Windows installs received matching copies of
the tested DLL, the converter and its license. Removing the single added
`AssetOptimizer=1` line reproduced each original INI byte for byte.
Both previous DLLs and INIs are in the local backup
`artifacts/backups/obng-before-dds-20261220-185642` with before and after
hashes. Test slots use their own caches. Player caches populate on launch.

## Reproduction

Build with `tools/build-plugin.sh --no-deploy`. Add `-DOBNG_DDS_TESTS=ON`
to the plugin CMake configuration and rebuild for the integration test.
Run `DdsCacheWindowsTest.exe <absolute-path-to-texconv.exe> [fixture-folder]`.
The optional directory should contain only supported single-level DDS files
whose combined mip tails fit the resident budget. The executable's expected
SHA-256 is `0b45ededa2cd2ef99e90bdbbc4c201ed96e1cf6497ce188c8a6aedca91f7fa3c`.
Use `python3 tools/release/package.py --tag -dds-preview --texconv <path>` to
bundle it with the MIT notice. The base package can omit the worker.

## Profile inventory and copy verification

**Read, OBNG `0c25aa7`.** The [offline analyzer](../tools/assets/README.md)
can use a captured Oblivion.ini and Plugins.txt. In Oblivion.exe 1.2.0416,
ArchiveManager::OpenMasterArchives at 0x0042F610 looks for the literal
`.esp` at 0x0042F7DC (string 0x00A3613C) and uses a wildcard archive search.
The inventory preserves the space in `Better Cities .esp`. It reads named
TES4 v103 archives, including per-file compression toggles. A compressed
DDS prefix only establishes header eligibility. The inspector reads full
mesh payloads, limits decompression and never extracts archive paths.

**Derived.** The 107-entry Anvil and Market District profile (Plugins.txt
SHA-256 `cbab68611e861f53d78c66eb17c18b4ae917c59bec54ce0d75c3ccb614251dcd`)
selects 33 distinct BSAs from 40 on disk. Two Enhanced Grabbing plugin
prefixes both match the AI Voices BSA. The 34 matches agree with OBNG's
startup count. This is a selection model. A mod manager, another loader or
asset conflicts may still affect the actual byte stream. There are 56,559
distinct asset paths and 7,786 paths with multiple entries in this model.

**Measured, 2026-12-20, `0c25aa7`.** The full directory included 30,817
NIF entries and 41,037 DDS entries. The filtered pass produced the following
counts, with zero archive I/O or copy verification errors. The last column
excludes all copies of every path that appeared more than once.

| Metric | Selected entries including duplicates | Single-source paths |
|---|---:|---:|
| NIF entries | 27,531 | 22,753 |
| Parsed static NIFs | 21,345 | 18,269 |
| Shapes | 78,302 | 58,193 |
| Vertices considered | 32,544,627 | 22,938,890 |
| Exact duplicate vertices | 36,537 | 31,199 |
| Unreferenced vertices | 1,893 | 783 |
| Smaller in-memory copies | 1,838 | 1,476 |
| Bytes removed before compression | 1,596,656 | 1,217,688 |
| Potential sibling consolidations | 3,150 | 2,822 |
| Direct fixed-body strip shapes | 87 | 85 |
| Triangles on these shapes | 14,809 | 13,816 |
| Existing MOPP blocks | 10,986 | 8,979 |
| DDS entries | 36,829 | 26,020 |
| DDS header candidates | 4,594 | 4,472 |
| Sum of possible lower levels in bytes | 124,351,808 | 121,439,248 |

**Measured.** The largest sibling counts were Better Cities Resources (1,808),
loose files (561), Unique Landscapes (378), Shivering Isles meshes (109)
and Oblivion meshes (83). Ascension had 8,106 direct strip triangles,
loose files 3,425 and Better Cities Resources 2,185. Oblivion's compressed
textures had 3,272 DDS candidates, Better Cities textures 437, Shivering
Isles textures 375 and loose files 371. The inspector keeps unsupported
files out of geometry totals, including 4,645 animated NIF entries.

**Measured, offline experiment.** Changes are made only in a new memory
buffer. The check reparses the buffer and requires the same triangle or
strip order, degeneracy pattern, bounds and identical bytes per indexed
corner across all supported channels, including external tangent data.
On the full-directory scan, a second reader (PyFFI 2.2.3) checked up to
five of the largest reductions per source. All 38 pairs from ten sources
agreed on 254,209 triangles across 367 strip shapes and 44 triangle shapes,
including 358 tangent blocks. The complete unfiltered pass reduced 1,893
copies by 1,743,392 bytes. This sample includes archives outside the profile.

**Derived.** The duplicate rate of 0.112% in the profile and 1.52 MiB of
uncompressed reductions give exact welding a low priority. Better Cities
is the first place to measure actual submissions and culling for compatible
siblings. **Unverified.** In-game mesh replacement, safe merging of named
objects, visibility, collision costs, physics equivalence, actual draw calls
saved and FPS effects. The offline tool ships no game hook. No generated
mesh, collision or archive is used by the plugin.

## DDS cache timing on the 107-entry profile

**Measured, 2026-12-20, commit `6a7fa6e`, DLL `ded133d39f7d9696`.**
One process per configuration, both scenes per process. Engine Refinements
absent, identical OBNG binary in all six runs. This isolates the DDS switch on
the merged VolatilePack build before the water fix and companion handling.
The separate compatibility test used the later binary. The game used Proton
and the headless OBVR runner with the exclusive lock. OBVR used the Dream Air
stand-in at 4036×3376 per eye and 90 Hz, without SteamVR. Monitor mode used
MangoHUD with OBVR rendering disabled. The resolution override was still
active. Oblivion asked for 2560×1440 but all three flat logs report an actual
4036×3376 windowed D3D9 back buffer with two samples. These measurements
do not establish native 1440p performance. No physical headset, SteamVR compositor
or reprojection was measured.

**Read.** Off disables the complete route. Cold starts with no DDS entries
in the slot. Warm starts from that mode's cold cache, including stream entries.
The operating system's file cache was never flushed. Each timed span starts
at game launch and excludes any queue wait. Menu is the first logged request
to load the save. Ready is the start of the hand script. Both were polled
every 20 ms. Upload totals cover the entire session and can omit the last
partial logging interval.

**Measured.** The three OBVR runs passed. Each flat run reported a missing
stand-in headset as its only runner failure. Rendering was disabled for OBVR
in the flat configuration, so the stereo textures were absent. All script
marks, player coordinates, screenshot content, full MangoHUD coverage and
the end of each scene were checked separately. Both cold runs built all
346 unique eligible loose entries from 7,578 DDS files checked. Both warm
runs reused the 346 entries plus 99 previous stream entries. Neither mode
reported conversion failures, retries or preparation errors.

| Mode | Cache | Run | Menu (s) | Ready (s) | Logged uploads |
|---|---|---|---:|---:|---:|
| vr | off | 20261220-193056-slot3 | 17.361 | 19.83 | 0 |
| vr | cold | 20261220-200052-slot3 | 16.417 | 18.947 | 25 |
| vr | warm | 20261220-200906-slot3 | 15.915 | 18.184 | 120 |
| flat | off | 20261220-202313-slot1 | 15.977 | 18.064 | 0 |
| flat | cold | 20261220-201144-slot3 | 15.977 | 18.145 | 25 |
| flat | warm | 20261220-202046-slot1 | 15.633 | 17.6 | 120 |

**Measured.** Each cell is mean / p99 / worst in milliseconds. Lower is
better. Each standing scene spans 18 seconds. Both modes exclude the 0.8 to
2.6 seconds after a mark for the harness screenshot. OBVR intervals include
pacing. Its work column adds update and render time per sample before computing the statistics.

| Scene | Cache | Monitor frame | OBVR interval | OBVR work |
|---|---|---:|---:|---:|
| anvil | off | 5.27 / 6.586 / 15.206 | 11.126 / 11.113 / 22.223 | 7.023 / 8.873 / 15.985 |
| anvil | cold | 5.103 / 6.343 / 13.806 | 11.126 / 11.113 / 22.223 | 7.037 / 9.005 / 16.529 |
| anvil | warm | 5.294 / 6.625 / 17.641 | 11.126 / 11.112 / 22.223 | 7.157 / 8.935 / 15.727 |
| market | off | 6.009 / 8.431 / 18.688 | 11.203 / 11.123 / 22.224 | 8.095 / 10.775 / 17.356 |
| market | cold | 6.74 / 9.164 / 15.812 | 11.172 / 11.113 / 22.224 | 8.413 / 10.486 / 16.697 |
| market | warm | 6.612 / 9.404 / 19.151 | 11.409 / 22.222 / 22.225 | 8.378 / 12.517 / 20.346 |

**Measured.** In the Market District, 12 of 1,445 baseline intervals
exceeded 1.5 periods, compared with 8 of 1,449 cold and 38 of 1,419 warm.
The warm pass had 16, 12 and 10 such intervals across successive six-second
windows. Mean update time rose from 3.641 to 3.894 ms and rendering from
4.455 to 4.484 ms. These measurements do not identify the cause of the
increase. The player remained in the same position while NPC activity varied.

**Measured.** Average FPS over the same fixed windows follows below. In
each mode the captured DLL, plugin settings, save and load order hashes
agreed apart from the OBNG INI switch. The order was off, cold, warm for VR
and cold, warm, off for the monitor. The two modes used the same route
through Anvil harbour at night and the Market District at noon. No other
game appeared in the six-second process samples during the game runs.

| Mode and scene | Off | Cold | Warm |
|---|---:|---:|---:|
| Monitor, Anvil | 189.7 | 195.9 | 188.9 |
| Monitor, Market District | 166.4 | 148.4 | 151.2 |
| OBVR, Anvil | 89.9 | 89.9 | 89.9 |
| OBVR, Market District | 89.3 | 89.5 | 87.7 |

**Derived.** The warm pass reached the loaded save 0.464 seconds earlier
on the monitor and 1.646 seconds earlier in OBVR. In the Market District
the warm monitor pass averaged 0.603 ms longer per frame than off, and the
late OBVR share rose from 0.83% to 2.68%. A repeat comparison with reversed
order would be needed to attribute this to DDS processing. Keep the DDS
route independently switchable. This series provides no reason to market
it as a frame-rate improvement.

**Limitations.** One observation per condition cannot separate run-to-run
variation from a small change. These are scene intervals and process startup
times. They do not measure texture quality or establish general FPS gains.
