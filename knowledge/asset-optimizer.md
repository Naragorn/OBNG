# AssetOptimizer and missing DDS mipmaps

## Operation

**Read, OBNG `9dd1bf2`.** The player INI enables `AssetOptimizer=1` under
`[Route]`. Set it to 0 to turn off the scanner, converter and hook. A missing
`OBNG-texconv.exe` next to OBNG.dll leaves the original path intact. A modified
thunk or import also disables the route. Since 2026-12-31 the hook sits on the
import alone, so [any build of Engine Refinements](other-plugins-code-patches.md#engine-refinements-110-beta-2026-12-31)
or another plugin may own the call before it.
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
The installer checks the thunk and its import (until 2026-12-31 the call too). See the [overlap report](other-plugins-code-patches.md#engine-refinements-alongside-obng-2026-12-20).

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

## Better Cities shape merging, phase 3, 2026-12-20

**Read, OBNG `4091a27`, class C.** OBNG owns this optional route.
`BetterCitiesShapes=0` installs no hook. Mode 1 audits selected payloads.
Mode 2 builds and checks a temporary NIF only on model load. It requires a
[local index](../tools/assets/README.md#better-cities-preview). It neither
requires nor edits Engine Refinements. No scene scans or conversions run
in the draw loop. The index is read at launch. A changed record must match
its offset, size and SHA-256 before processing. New records need a new
index. Loose files and compressed records keep the game's loader.

**Read, Oblivion.exe 1.2.0416.** The call at 0x00439517 in QueuedModel::Run
(0x00439400) enters BSStream::Load (0x006F9980). The game resolves the file
before 0x006F99D4 (`E8 17 87 01 00`) calls NiStream::Load (0x007120F0).
OBNG checks and replaces this single call. BSStream keeps file ownership.
The buffer overload at 0x00712070 constructs a non-owning NiMemStream
(0x00748820) and dispatches to the same stream reader. Independent checks
against the matching sources used ModelLoader.cpp, BSStream.cpp line 148
and NiStream.cpp line 313.

**Read.** ArchiveFile construction at 0x0042D57C sets vtable 0x00A35DE4.
The file position, length, archive and data offset are at +0x148, +0x150,
+0x154 and +0x158. The full NiFile buffer can be read directly at cursor
zero. Otherwise ReadFromArchive (0x0042C3E0) reads at offset zero under
the archive lock without consuming the stream. See Archive.cpp lines 321
and 2082, BSFile.h and NiFile.h. Unrecognized code, a missing index,
unsupported data or a failed copy load preserves or retries the original
path. The retry branch is covered by a unit test.

**Read, tolerance.** Only opaque sibling shapes with matching transforms,
flags, render properties and stream layouts qualify. Reparse the result
and require zero differences in the vertex streams and oriented triangles
after index rebasing and removal of index-degenerate bridges. The new
sphere must enclose every original sphere. Larger bounds and the loss of
individual shape identities are deliberate. No collision shapes are merged.

**Measured, offline.** The selected Better Cities archive yielded 460
candidate paths, one contested path and 457 distinct uncompressed records
after alias removal. On that set 453 copies merged and four stayed intact.
The 5,259 shapes became 3,464. These are counts of shapes in models.
They do not measure draws saved per frame.

**Measured, loaded assets.** Audit `20261220-204055-slot2` found 14 model
loads on the route. Anvil loaded ten models (183 to 118 shapes), including
ships, houses and warehouse sections. The Market District loaded four
(38 to 30), including balconies and stairs. Using PyFFI 2.2.3 independently
on both versions of those 14 records matched all 159,071 nondegenerate
oriented triangles with vertex attributes, transforms and material/base
texture keys. A second check compared 377 retained blocks, including
70 physics blocks, after normalizing reference indices and removing visual
children from node lists. All matched. This checks stored data, not simulated
behavior.

### Before and after with the active benchmark profile

**Measured, Proton.** Same `OBVRHarnessMOO` save and 107-entry benchmark
profile (Plugins.txt SHA-256 prefix `cbab68611e861f53`, including Better
Cities Full and Better Imperial City). Both sides used OBNG
`4ded0c64861eac70`, OBVR `8bc039e9cb9f4050` and index `6ff2f523132c927a`.
The switch changed from 0 to 2. DDS processing was off, Engine Refinements
absent, and trace and summary settings identical. Each run used an
exclusive headless slot with `--no-steamvr --hz 90 --no-jalod`.
The Anvil harbor view at 22:00 and ICMarketDistrict01 at noon each had
18 seconds between marks. The release tools exclude 0.8 to 2.6 seconds
after each mark for screenshot overhead.

**Measured.** Monitor figures use MangoHud on the 2560×1440 flat backbuffer
with OBVR rendering disabled. The runner flags the missing stereo display
in this mode. This was the sole failed assertion in each monitor run.
VR uses OBVR single pass with the Dream Air stand-in at 4036×3376 per eye.
VR work sums update and render time outside the pose wait. A late beat
exceeds 1.5 periods. No SteamVR compositor or reprojection was measured.

**Measured.** Two runs per setting, reversing order on repetition. FPS,
frame time, VR work and late share are means of the two run values.
Maxima are the longest observations across both runs. Times are in ms.
Each pair is original load → OBNG merge.

| Mode | Scene | FPS | Mean | Worst | Work | Worst work | Late % |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Monitor | Anvil | 193.30 → 191.45 | 5.174 → 5.224 | 18.091 → 11.047 | – | – | – |
| Monitor | Market | 158.70 → 172.50 | 6.313 → 5.821 | 20.687 → 18.346 | – | – | – |
| OBVR | Anvil | 89.85 → 89.65 | 11.130 → 11.154 | 22.224 → 22.223 | 7.024 → 7.034 | 18.796 → 19.127 | 0.18 → 0.38 |
| OBVR | Market | 89.35 → 88.95 | 11.195 → 11.242 | 22.223 → 22.231 | 8.400 → 8.437 | 20.754 → 21.139 | 0.76 → 1.18 |

| Run on 2026-12-20 | Mode | Switch | Anvil FPS | Market FPS | Anvil worst | Market worst |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 204756-slot1 | flat | 0 | 191.5 | 165.8 | 18.091 | 20.687 |
| 205046-slot1 | flat | 2 | 189.9 | 183.5 | 9.909 | 9.693 |
| 205417-slot1 | vr | 2 | 89.4 | 89.1 | 22.223 | 22.223 |
| 210302-slot1 | vr | 0 | 89.8 | 89.4 | 22.224 | 22.223 |
| 210820-slot1 | vr | 0 | 89.9 | 89.3 | 22.222 | 22.223 |
| 211157-slot1 | vr | 2 | 89.9 | 88.8 | 22.223 | 22.231 |
| 211441-slot1 | flat | 2 | 193.0 | 161.5 | 11.047 | 18.346 |
| 211706-slot1 | flat | 0 | 195.1 | 151.6 | 8.757 | 14.752 |

**Measured.** Per process, preparing all 14 models took 48.2–48.9 ms summed
over the load events, before the corresponding scene marks. The timer
covers reading, hashing, merging and checking. It excludes game decoding.
This is not a measurement of net loading time. All four enabled runs
reported 14 successful merges, no mismatches, errors or retries.

**Derived.** The Market District monitor pairs gained 17.7 and 9.9 FPS.
The mean rose by 8.7%. The two enabled runs themselves differed by 22 FPS.
Anvil lost 1.6 and 2.1 FPS on the monitor (about 1.0% on average). The
longest monitor frame improved in each first pair and worsened in each
reversed pair. On OBVR the Market District lost 0.3 and 0.5 FPS and had
more late beats both times. Anvil tied in the second OBVR pair. Two pairs
with moving NPCs cannot establish a general speedup or a cause for any one
long frame. Leave the feature off by default. A useful next test would
count the actual draws and culled triangles for these models and restrict
merging where it increases work outside the visible area.

**Measured.** The flat captures showed the same camera views with different
NPC traffic. A message visible in the first baseline's final Market image
opened after the end mark. No menu opening was logged in the timed windows.
The OBVR stand-in supplied timing data. Its black desktop mirror during play
provided no stereo image comparison.

### Engine Refinements companion check

**Measured, separate OBVR run `20261220-211721-slot2`.** With both OBNG
features on, the same Better Cities index and profile, a private warm DDS
cache and Engine Refinements 1.0.0-beta (`128053d80e989c2e`, INI
`a7b2ef07426102fe`), both scenes completed. xOBSE reported OBNG first.
OBNG handled stereo, merged all 14 models, removed 73 shapes without error
or retry and logged 122 cached DDS uploads with no preparation errors or
D3DX retries. Engine Refinements named OBNG as the owner of 0x0077ACB8
and 0x00444FB0 and left both alone. It chained ResampleCache to 0x009A1AC8,
installed StripJoin and HavokStripCache and reported 140,025 EnableChildIndex
adds. The overlapping empty stream site was also skipped, with no named
owner in its log. This was a coexistence check excluded from the FPS table.

**Measured, source integrity.** The regenerated index, including hashes
of all 457 payloads, matched byte for byte. The archive remained 838,437,585
bytes with the same modification time. A native AddressSanitizer and
UndefinedBehaviorSanitizer pass produced the same corpus counts and
identical copies of the 14 loaded models. The preview DLL was used only
in isolated slots. The two installed DLLs at the end had matching SHA-256
prefix `89981def461e4548`, distinct from the test binary.

**Unverified.** Alternate plugin load orders, different peer builds, scripts
that look up retired shape names, lighting and visibility across viewpoints,
long sessions, a physical headset and native Windows remain outside this
test. The benchmark binary predates the subsequent combat and animation
changes on the main branch.

## Visibility when merging Better Cities shapes, 2026-12-20

**Read, OBNG `bfe32f3`, class C.** The previous planner grouped by
render compatibility and 16-bit limits. Positions within the same local
coordinate system did not influence membership. The new planner keeps
those requirements and splits a batch into local groups. It uses no
camera data, frame callbacks, engine patches or additional files beyond
the existing load route. The existing switch and index format still apply.

**Read, tolerance.** At model load the planner considers up to eight
candidate groups at a time in source order. The group with the lowest
admissible projected-area estimate wins. When none fits and all eight
are occupied the oldest group is finalized. Singletons stay untouched.
Combining two spheres uses the line between their centers and rounds
the radius outwards after storing the new center as floats. A source
sphere expands to contain outlying vertices before any join.

Each group must satisfy both limits. With declared triangle counts
`n_i`, original local radii `r_i` and proposed radius `R`, require
`R <= 1.5 min(r_i)` and `R² sum(n_i) <= 1.25 sum(n_i r_i²)`.
The first protects small details alongside a large mesh. The second
bounds the growth of a triangle-weighted area estimate at equal depth.
These are experimental thresholds. Neither describes a GPU measurement.
The copy check still requires identical vertex attributes and oriented
nondegenerate triangles, plus containment of all original spheres.

**Measured, offline.** The previous planner produced 47 groups in the
14 models from the route. Of these, 37 would exceed one or both new
limits. The maximum ratios of combined to smallest radius and weighted
area were 172.04 and 13.95 respectively. After regrouping there were
11 groups with maxima 1.135 and 1.119. A separate check found no source
sphere or vertex outside the result in either version. PyFFI 2.2.3
matched all 159,071 oriented faces with their vertex attributes, transforms
and material/base texture keys, and all 377 retained blocks after link
normalization, including 70 physics blocks. Counts refer to stored data.

| Scope | Original shapes | Previous | Spatial |
| --- | ---: | ---: | ---: |
| 457 indexed records | 5,259 | 3,464 | 4,924 |
| Ten loads on entry to Anvil | 183 | 118 | 178 |
| Four loads on entry to the Market District | 38 | 30 | 32 |

**Measured.** The spatial route merged 199 of 457 records offline. In
game it changed two Anvil models and three Market models, passing nine
other matched records through unchanged. Shape counts alone do not tell
us how many of their draws were submitted or culled in these views.

### Repeating the benchmark

**Measured, Proton.** The same save, camera placements, 107-entry profile,
index and timing method as the preceding phase 3 comparison. Unmerged
uses the spatial build with `BetterCitiesShapes=0`. Previous and spatial
both set it to 2 on DLLs `4ded0c64861eac70` and `d28e68755795a711`.
Engine Refinements and DDS processing were off. The games ran in private
exclusive slots. Full rendering settings were needed for timing, so
`--light` was omitted. The monitor used MangoHud at 2560×1440. In flat
mode the sole failed harness assertion concerned the absent stereo display.
OBVR used the 4036×3376 per-eye Dream Air stand-in at 90 Hz with single
pass. This excludes SteamVR compositor costs and reprojection.

**Measured.** Two runs per condition. Each cell lists unmerged / previous / spatial.
FPS, frame time, work and late share average the two run values. Worst
is the maximum across the pair. Times are in ms. Work is update plus render.
Late means a beat longer than 1.5 periods.

| Mode | Scene | FPS | Mean | Worst | Work | Worst work | Late % |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Monitor | Anvil | 185.15 / 189.05 / 187.3 | 5.408 / 5.29 / 5.338 | 18.148 / 15.59 / 10.058 | – | – | – |
| Monitor | Market | 152.45 / 169.8 / 158.55 | 6.56 / 5.89 / 6.329 | 18.888 / 18.869 / 19.858 | – | – | – |
| OBVR | Anvil | 89.9 / 89.75 / 89.6 | 11.119 / 11.142 / 11.165 | 22.222 / 22.223 / 22.223 | 7.12 / 7.12 / 6.95 | 15.269 / 19.051 / 18.698 | 0.07 / 0.28 / 0.48 |
| OBVR | Market | 89.15 / 89.7 / 89.6 | 11.215 / 11.153 / 11.165 | 22.225 / 22.224 / 22.224 | 8.433 / 8.148 / 8.027 | 21.195 / 17.279 / 18.831 | 0.94 / 0.38 / 0.48 |

| Run on 2026-12-20 | Mode | Case | Anvil FPS | Market FPS | Anvil worst | Market worst | Anvil late % | Market late % |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 213207-slot2 | flat | Spatial | 188.6 | 149.5 | 10.058 | 19.858 | – | – |
| 213438-slot2 | flat | Previous | 188.7 | 171.2 | 15.59 | 18.869 | – | – |
| 213958-slot2 | flat | Unmerged | 191.0 | 152.7 | 9.841 | 18.888 | – | – |
| 215010-slot2 | vr | Previous | 89.7 | 89.6 | 22.223 | 22.223 | 0.34 | 0.48 |
| 215549-slot2 | vr | Spatial | 89.8 | 89.8 | 22.222 | 22.224 | 0.28 | 0.28 |
| 220013-slot2 | vr | Unmerged | 89.9 | 89.4 | 22.221 | 22.223 | 0.07 | 0.62 |
| 220550-slot2 | vr | Unmerged | 89.9 | 88.9 | 22.222 | 22.225 | 0.07 | 1.25 |
| 221523-slot1 | vr | Spatial | 89.4 | 89.4 | 22.223 | 22.223 | 0.69 | 0.69 |
| 221805-slot1 | vr | Previous | 89.8 | 89.8 | 22.223 | 22.224 | 0.21 | 0.28 |
| 222048-slot1 | flat | Unmerged | 179.3 | 152.2 | 18.148 | 10.983 | – | – |
| 222554-slot1 | flat | Previous | 189.4 | 168.4 | 10.422 | 12.328 | – | – |
| 222825-slot1 | flat | Spatial | 186.0 | 167.6 | 8.882 | 9.956 | – | – |

**Measured.** Preparation of all 14 records totaled 47.2–59.7 ms per process
for the previous version and 45.5–54.9 ms for the spatial version.
This includes source checks and model processing before the scene marks.
It excludes game decoding. All eight enabled runs had zero hash refusals,
errors or retries.

**Measured, quality checks.** Reversed each three-way sequence on
repetition. Script marks, camera position, mode, binary hashes, game
configuration, save and load order were checked before scoring. The
actual launch order follows the run IDs in the table. Two full monitor
attempts (`212857-slot2`, `222319-slot1`) opened a mod dialog inside
the Market window. Both were excluded as a whole. Two interrupted VR
attempts (`214522-slot2`, `221132-slot2`) never produced complete runs
and were repeated. The timing table contains only complete clean runs.

**Derived.** Compared with the previous planner, spatial lost 0.9% in
Anvil and 6.6% in the Market District on the monitor. The Anvil maximum
fell from 15.590 to 10.058 ms. Market FPS fell in both pairs, by 21.7
and 0.8 respectively. The two spatial Market runs themselves differed
by 18.1 FPS. Compared with unmerged, spatial gained 1.2% and 4.0% on
average on the monitor, with the sign changing on repetition in each
scene. There is no consistent monitor win over unmerged.

**Derived.** Compared with the previous planner, average OBVR work fell
by about 0.17 ms in Anvil and 0.12 ms in the Market District. Only the
Market work reduction recurred in both pairs. Average delivered FPS was
slightly lower in both views. The late share rose against the previous
version but stayed below unmerged in the Market District. There is no
reliable overall performance gain here. Keep this experiment off by
default. The component-level reduction in bound growth is established.
Attributing timing changes to specific culling decisions would require
tracking actual visible and rejected geometry per model.

**Unverified.** Camera paths beyond these two poses, lighting changes,
script references to retired shape names, physical headset effects, native
Windows and long sessions are outside these tests.

**Measured, integrity.** Before and after the tests the full archive
had SHA-256 `8adb651f03a09e85ff022ff9b3e406c1bf74bfc513db82194cacaaa3c78bb390`.
The index regenerated identically. Both installed OBNG DLLs and both
installed OBNG INIs matched their respective starting hashes. All tested
changes ran in the private slots. AddressSanitizer and UndefinedBehaviorSanitizer
covered the visibility and merge tests and the 457-record corpus, with
identical corpus counts and active output bytes.

See the [OBNG-first companion profile](other-plugins-code-patches.md#obng-first-profile-for-engine-refinements-100-beta) for the separate coexistence check.

## Native strip and child routes

**Read, OBNG `d193b4e`, Oblivion 1.2.0416.** The three independent `[Route]`
keys take `0` for off, `1` for comparison (inspection for StripJoin) and
`2` for use. A missing key leaves that route off. Each installer checks
the original instructions or vtable entries it relies on. None edits
a NIF, a BSA, a plugin file or a save. They work with the DDS scanner
and the Better Cities merger switched off. Their only shared resource
with the latter is the loaded geometry. See also the
[separate companion profile](other-plugins-code-patches.md#native-strip-and-child-routes-with-engine-refinements).

**Read, EnableChildIndex, class A.** The two sites 0x004067C7 and
0x004645B0 call TESDataHandler::CompileFiles (0x0044F3D0). The game
adds children at 0x0042657D via 0x00424A70 and removes them at 0x004E29CC
via 0x00424B10. The extra lookup at 0x00424A9D uses 0x0041E210 with type
0x40. The check and insertion at 0x00424ADD..0x00424AF7 use the list
at extra + 12 and AddHead at 0x00446CB0. Cross-checks in TESDataHandler.cpp
and ExtraDataList.cpp. The index lives on the loading thread for this call
only. A new extra goes through the game. Existing lists seed lazily.
Removal drops the entry. A changed head triggers a rescan. The original
allocator and linked-list order remain in use. A nested call, a failed
update or allocation disables indexing for that load. The development
probe `[Probe] NativeLoadTiming=1` times the same calls including index
cleanup with the feature both off and on.

**Read, HavokStripCache, class A.** hkNiTriStripsShape::getChildShape
at 0x00915D00 reads the strip count, lengths and points at +44h, +48h
and +4Ch. The walk at 0x00915D3F..0x00915DA1 subtracts length minus two
triangles for each strip crossed. Cross-checks in hkNiTriStripsShape.cpp
and NiTriStripsData.cpp. A binary search over cumulative triangle counts
gives the strip number. The absolute point offset is the low 20 bits
of the key plus twice that number. The game reads the three indices and
builds the collision shape itself. Meshes with 8 to 4,096 strips are eligible. The
128 fixed slots need no frame allocation and never wait for another
worker. Occupied or invalid slots take the game walk. SetStripArrays at
0x00719F40, Replace at 0x0071A040 and destruction at 0x0071A113 calling
0x00719F80 invalidate the slot, including reuse of the same addresses.
The data vtable at 0x00A7F32C is visible at 0x00719FA9.

**Read, StripJoin, class C.** NiTriStrips constructors 0x007199F0 and
0x00719A2D supply vtable 0x00A7F27C. NiStream's two passes at 0x007144A6
and 0x00714506 agree with NiStream.cpp. Use +3Ch at 0x00A7F2B8
(NiGeometry::PostLinkObject, 0x007232B0) after all links resolve.
Require the earlier +20h link at 0x00A7F29C to still target 0x00719AB0.
Require static NiTriStripsData with exactly the stream and geometry
references, no skin or controller, no live renderer, locked, pooled or
extra data, valid vertices and a result that fits 16 bits. Check the
ordered, oriented, nondegenerate triangles for exact equality on each
candidate. Only degenerate bridges may change. Allocate both arrays
through 0x00401F00, release on failure via 0x00401F20, then hand both
to the game's Replace at 0x0071A040. Its stores at 0x0071A0D0..0x0071A0F7
reset the arrays and triangle count. Cross-checks in NiGeometry.h,
NiTriStripsData.cpp and OBNG's existing allocator use in VoiceDecode.cpp.

**Measured, 20261220-225239-slot1.** With all three keys at 1, all
1,685,743 resolved point addresses agreed with the live walk at 0x00915DA1.
Of 140,025 adds, the index predicted 136,070 insertions, 3,955 requests
used the original path and the game produced zero discrepancies. No
duplicate or removal occurred here. Those branches, invalid buffers,
reused addresses, thread contention, limits and winding changes are
covered by NativeCacheTest. StripJoin inspected two candidates, 74 strips,
899 input and 1,080 output indices. No buffers were replaced in this run.
Earlier probes 224608 and 224957 are excluded from the timing set. The latter showed that
an installer-thread check excluded real physics queries. The tested
build uses per-slot arbitration instead.

**Unverified.** Independent modifications of a live length array outside
the observed invalidation sites, or of a list tail behind the engine's
back, are outside this model. Degenerate bridges can increase index
traffic. The per-mesh check does not establish a draw-call reduction,
pixel identity or equivalence to the companion's eligibility rules.

### Anvil and Market District comparison, 2026-12-20/21

**Measured, `d193b4e`.** In the full comparison the same DLL
`f94285c2a6c18d7ecf8927ade873b66f93b248390b36c8896529486dfd6fc478`
ran with all three keys at 0 or all three at 2. Both used
`[Probe] NativeLoadTiming=1`, five-second summaries and
`AssetOptimizer=0`. BetterCitiesShapes,
Engine Refinements and Engine Tweaks were off. The save was OBVRHarnessMOO
and the load order was the 107-entry Better Cities and Unique Landscapes
benchmark profile (`Plugins.txt` SHA-256 `cbab68611e861f53d78c66eb17c18b4ae917c59bec54ce0d75c3ccb614251dcd`).
OBVR DLL `f8b603559aa38c4d` was fixed. The stand-in was pinned
to `ffb7669bb2ad79a9` for the VR tests. Both sides had the same executable, plugins, list files,
save and game settings within each display mode.

**Measured, setup.** Private Proton slots with `--exclusive`, `--parallel`,
`--headless`, `--no-steamvr`, `--hz 90` and `--no-jalod`. Same Anvil at 22:00 and
ICMarketDistrict01 at noon as the preceding comparison. Each scoring
window spans 18 seconds. The harness screenshot interval from 0.8 to
2.6 seconds after each mark is omitted. Both scores require complete
capture coverage, fixed camera poses and no menu inside the window.
The monitor used MangoHud at 2560×1440 with stereo disabled. The runner
marks flat mode as failed for missing headset textures and refresh rate.
Only this single expected assertion was allowed, after verifying the
flat renderer and the frame log. VR used single-pass stereo with two
4036×3376 eyes, the Dream Air stand-in at 90 Hz. SteamVR compositing,
reprojection and physical headset behavior remain unverified.

**Measured, aggregation.** Two runs per condition in reversed order.
Average the two run values for FPS, mean frame time, p99, work and
late share. Worst is the longest individual sample in either run.
VR work is update plus render. A late beat exceeds 1.5 refresh periods.
Compile time covers CompileFiles including index cleanup, one sample
per process. The cache and join counts are the last summaries across
the entire run. A resolved offset includes initial construction.
A joined mesh ends with one strip.

| Display | Scene | Routes | FPS | Mean ms | p99 ms | Worst ms | Work ms | Worst work ms | Late % |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| monitor | Anvil | off | 194.80 | 5.133 | 6.583 | 17.112 | – | – | – |
| monitor | Anvil | on | 181.65 | 5.516 | 7.721 | 11.997 | – | – | – |
| monitor | Market | off | 162.35 | 6.170 | 8.216 | 10.643 | – | – | – |
| monitor | Market | on | 157.15 | 6.364 | 8.457 | 12.727 | – | – | – |
| VR | Anvil | off | 89.80 | 11.138 | 11.114 | 22.223 | 7.564 | 16.563 | 0.24 |
| VR | Anvil | on | 89.50 | 11.172 | 11.114 | 22.224 | 7.219 | 16.837 | 0.55 |
| VR | Market | off | 89.55 | 11.165 | 11.119 | 22.225 | 8.177 | 16.248 | 0.48 |
| VR | Market | on | 83.35 | 12.012 | 22.223 | 22.244 | 9.005 | 21.148 | 8.11 |

| Run | Display | Routes | Compile ms | Anvil FPS | Market FPS | Cached offsets | Meshes | Strips | Input indices | Output indices |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 20261220-234428-slot2 | monitor | on | 2512.948 | 190.0 | 156.0 | 2633598 | 2 | 74 | 899 | 1080 |
| 20261220-234759-slot1 | monitor | off | 7591.714 | 195.4 | 168.9 | 0 | 0 | 0 | 0 | 0 |
| 20261221-082442-slot1 | VR | on | 2579.804 | 89.5 | 85.9 | 2236416 | 2 | 74 | 899 | 1080 |
| 20261221-082722-slot1 | VR | off | 7821.439 | 89.8 | 89.7 | 0 | 0 | 0 | 0 | 0 |
| 20261221-083008-slot1 | VR | off | 7967.027 | 89.8 | 89.4 | 0 | 0 | 0 | 0 | 0 |
| 20261221-083745-slot1 | VR | on | 2639.255 | 89.5 | 80.8 | 1672249 | 2 | 74 | 899 | 1080 |
| 20261221-084646-slot1 | monitor | off | 8188.624 | 194.2 | 155.8 | 0 | 0 | 0 | 0 | 0 |
| 20261221-090028-slot1 | monitor | on | 2712.376 | 173.3 | 158.3 | 1718992 | 2 | 74 | 899 | 1080 |

**Measured.** Average duration of CompileFiles by display mode.

| Display | Off (ms) | All on (ms) | Seconds saved | Reduction |
| --- | ---: | ---: | ---: | ---: |
| Monitor | 7890.169 | 2612.662 | 5.278 | 66.89% |
| VR | 7894.233 | 2609.530 | 5.285 | 66.94% |
| Both | 7892.201 | 2611.096 | 5.281 | 66.92% |

**Measured, excluded attempts.** Flat 20261220-225524-slot1 opened a
menu in Anvil. 225800-slot1 used an earlier OBVR build and 230714-slot1
was interrupted. The VR attempt at 235111-slot1 did not reach gameplay and
20261221-000433-slot1 stopped before Anvil. The previous boot's VR
baseline (20261220-235637-slot1, 89.6 / 89.9 FPS) is shown separately
to avoid pairing across a reboot. Monitor attempts 084917 and 085054 on 2026-12-21 did not acquire
the machine. Within each monitor pair both runs share one boot.

**Measured, CPU saturation.** The first VR run after reboot
(20261221-082203-slot1, all three routes active) produced 31.5 / 78.5 FPS,
31.771 / 12.737 ms mean, 100.858 / 44.446 ms worst and 62.30 / 12.98%
late beats. Six consecutive two-second machine-wide CPU load samples
in Anvil were 99.5–99.8%. After observing this, the same filter was
applied to all runs. Three consecutive samples of at least 90% in
either window exclude the entire process from the paired table.
The saturated run is retained here. The responsible process is unverified.

**Derived.** The mod compilation step fell by 5.281 s (66.92%) across
the eight scored runs. The measured interval excludes game launch, save
loading and later cell loads. The same 140,025 add calls in every
enabled run produced 136,070 indexed insertions, 3,955 original calls
and zero errors. OBNG joined 74 strips into two on two meshes in each
run. Index count rose by 20.1%. This is a more selective operation
than the companion's earlier 15-object measurement. It does not show
that 72 draw calls disappeared in either view.

**Derived.** Monitor FPS changed by −6.75% in Anvil and −3.20% in
the Market District. The direction in the Market District reversed
between the pairs. The worst monitor frame improved in Anvil and
worsened in the Market District. VR in Anvil stayed close to 90 Hz
with a slightly lower mean work time. In the Market District, both
VR repeats got slower. Mean work rose from 8.177 to 9.005 ms and
late beats rose from 0.48% to 8.11%. This combined run cannot assign
the frame-time change to a specific hook. The two samples also
vary in NPC activity and total machine load. In particular, average
CPU use in the second enabled monitor Anvil window was 20.0%
versus 11.9% in its paired baseline. These figures describe this
profile and route. They do not establish an overall FPS win.

### EnableChildIndex alone

**Measured, `d193b4e`.** One additional run per display mode kept
EnableChildIndex at 2 with HavokStripCache and StripJoin at 0. The same
save, launch inputs, timing and checks applied. The attempt at 090927
lost its runner during the scenario and was dropped.

| Run | Scene | Compile ms | FPS | Mean ms | Worst ms | Work ms | Worst work ms | Late % |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 20261221-091536-slot1 (VR) | Anvil | 2594.237 | 88.0 | 11.361 | 22.224 | 7.895 | 20.311 | 2.25 |
| 20261221-091536-slot1 (VR) | Market | 2594.237 | 88.0 | 11.361 | 22.228 | 9.047 | 17.423 | 2.25 |
| 20261221-091819-slot1 (monitor) | Anvil | 2506.312 | 196.0 | 5.102 | 10.741 | – | – | – |
| 20261221-091819-slot1 (monitor) | Market | 2506.312 | 147.2 | 6.795 | 27.050 | – | – | – |

**Derived.** The child index alone reproduced the startup improvement
on both displays. Prefer just that route for a loading-time trial.
All three are individually selectable in the native preview. Keep
the two strip routes experimental pending isolated timings. In particular,
a single child-only sample with a 27.050 ms monitor frame in the Market
District does not establish a smoother frame rate. The measured VR
slowdown for the full set also warrants further isolation.

**Measured, integrity.** The initial and final SHA-256 values matched for
both installed OBNG DLLs and INIs, the Linux game's Oblivion.exe and the
Better Cities resources archive (`8adb651f03a09e85ff022ff9b3e406c1bf74bfc513db82194cacaaa3c78bb390`).
The tests used private copies. No change was deployed.

## Isolating HavokStripCache and StripJoin

**Measured, 2026-12-21.** The previous all-off versus all-on test changed
three settings at once. In the two VR Market pairs above, average update
time rose from 3.597 to 4.213 ms, render time from 4.580 to 4.792 ms and
GPU scene pass time from 4.798 to 4.953 ms. GPU time overlaps CPU work.
Do not add it. In the enabled runs, 189 of 216 late beats fell into
two-second samples with total machine CPU use over 15% (1,632 of
2,698 beats). Only 55 of 2,900 baseline beats fell into such samples.

**Derived.** The update interval accounted for about 74% of the
0.828 ms of extra work. At 90 Hz, missing one 11.11 ms deadline adds
another beat. Total machine CPU use includes the game. The association
does not identify the process responsible or prove a hook caused it.

### Trace and changes

**Measured.** A separate instrumented build of the old routes ran in
VR in `20261221-101910-slot1` with the child index on. It is excluded
from timings. Havok compared 1,809,367 point addresses with the game
with zero mismatches. A bounded trace (up to 65,536 lookups per sample)
yielded 1,099,779 replayable queries. Of these, 1,097,328 used the same
mesh as the preceding query. The largest observed mesh had 308 triangles.

**Read and measured.** Only `RenEyeLeft:0` and `RenEyeRight:0` qualified
for StripJoin, both before the ready mark, with 37 strips each.
Neither joined data address appeared in the 9,944,714 draws counted at
0x007672F0 and 0x00769700. This checks identity, so copies or other draw
paths are **unverified**. No additional join occurred during either view.

**Read, `fb1a72c`.** The previous collision lookup acquired the bucket
and binary-searched strip ends even on a hit. For up to 512 triangles,
each worker now keeps offsets for its most recent mesh. The key
includes both array handles, the mesh, the revision and the two counts.
Invalidation still crosses workers. Larger meshes keep the shared path
with fallback to the game if busy. No allocation per lookup.
StripJoin reuses degenerate seams, keeps winding and writes directly
into the pending game buffer. The original arrays survive any refusal.
The two meshes went from 447 and 452 indices to 538 and 542 in the
old build and 522 and 518 now. That still adds 141 indices in total.

**Measured, offline.** The same queries matched every recorded offset
with both implementations. Both meshes passed the previous independent
ordered, oriented face comparison. Eleven alternating 32-bit Linux
replays with Clang `-O2` gave the following times. These include the
replay loop and use the vector wrapper for joining. They exclude engine
hooks and the in-game allocator.

| Work | Old median (range), ns | New median (range), ns | Change |
| --- | ---: | ---: | ---: |
| Collision lookup | 12.557 (12.450–12.764) | 7.756 (7.513–8.285) | −38.2% |
| Join per mesh | 1487.406 (1449.660–1546.959) | 1305.605 (1240.765–1391.187) | −12.2% |

**Derived.** The trace shows why the old lookup did extra work on
repeated queries. At the replay rate, even 1.81 million old lookups
would take about 23 ms across the entire run. This estimate excludes
plugin overhead. Neither this estimate nor two joins before ready
account for a sustained 0.828 ms per frame on their own.

### Comparison with the child index held on

**Measured.** The old DLL is the `d193b4e` build above. The new one
is `fb1a72c`, SHA-256
`cf28c51a16b81977a2e403561ac3078d392bb40e39cda3003741ba429c692639`.
The private mode 1 run `20261221-110132-slot4` completed both views.
HavokStripCache (class A) compared 1,956,409 results with no differences.
StripJoin (class C) checked both meshes with zero errors. It requires
the same ordered, oriented nondegenerate faces with zero tolerance.
The mode 2 runs then replaced both buffers on each of the two meshes.
Neither the trace nor the mode 1 timings enter the comparison.

**Measured, setup.** Same 107-entry profile, save, pinned OBVR,
camera checks, capture exclusion, 2560×1440 monitor and 90 Hz
4036×3376 per eye stand-in as above. Private slots ran exclusively.
No SteamVR or physical headset. Monitor reports have only the expected
missing VR headset assertion. The flat renderer and full MangoHud
window were checked separately. No in-window menu was accepted.
The executable, mod list, settings and other captured plugin files
matched within each display. `EnableChildIndex=2` was fixed throughout.
Every scored launch inserted 136,070 children with zero errors.
H means HavokStripCache, J means StripJoin. Listed routes ran at 2,
unlisted strip routes at 0. Child only used the old DLL.

**Measured.** Two complete launches per configuration and display.
Each table cell below is the arithmetic mean of the two FPS results
with the longest single frame in ms in parentheses. All 28 completed
runs count, including those under heavier load.

| Route | Monitor Anvil | Monitor Market | VR Anvil | VR Market |
| --- | ---: | ---: | ---: | ---: |
| Child only | 190.45 (15.233) | 152.35 (13.162) | 89.60 (22.224) | 89.00 (22.223) |
| H old | 192.05 (15.053) | 153.55 (11.984) | 89.35 (22.223) | 89.25 (22.224) |
| H new | 186.45 (8.914) | 133.90 (14.875) | 89.65 (22.224) | 88.70 (22.224) |
| J old | 186.25 (15.984) | 148.20 (18.887) | 89.85 (22.223) | 88.70 (22.224) |
| J new | 177.35 (17.282) | 150.60 (12.294) | 89.50 (22.224) | 89.40 (32.768) |
| H+J old | 178.95 (13.250) | 156.10 (12.022) | 89.60 (22.224) | 85.10 (33.333) |
| H+J new | 183.95 (18.239) | 144.15 (13.830) | 89.85 (22.223) | 86.90 (22.224) |

**Measured.** Detailed tables use milliseconds for frame and work
times. VR work is render plus the following update. Late means more
than 1.5 periods. CPU is whole-machine utilization sampled every two
seconds. Other estimates utilization outside the game process by
subtracting its user and kernel CPU ticks from whole-machine busy
ticks in complete samples in the scene. Both CPU columns include the
screenshot interval and their sampling boundaries differ. A dash
means no process sample was available. Policy records the observed
CPU governor, S for powersave and P for performance. No governor
was forced. Idle slots on the game harness do not imply an idle CPU.


#### Monitor runs

| Route | Run | Scene | FPS | Mean | P99 | Worst | CPU % | Other % | Policy |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| Child only | 20261221-113400-slot1 | Anvil | 192.2 | 5.203 | 6.678 | 15.233 | 13.97 | 3.6 | S |
| Child only | 20261221-113400-slot1 | Market | 148.6 | 6.729 | 8.796 | 12.952 | 14.73 | 4.64 | S |
| Child only | 20261221-132728-slot1 | Anvil | 188.7 | 5.3 | 6.825 | 12.835 | 12.36 | 1.76 | S |
| Child only | 20261221-132728-slot1 | Market | 156.1 | 6.407 | 8.956 | 13.162 | 12.32 | 2.43 | S |
| H old | 20261221-113135-slot1 | Anvil | 187.2 | 5.341 | 6.663 | 15.053 | 11.76 | 1.52 | S |
| H old | 20261221-113135-slot1 | Market | 162.4 | 6.157 | 8.0 | 9.208 | 11.66 | 2.03 | S |
| H old | 20261221-133326-slot1 | Anvil | 196.9 | 5.078 | 6.607 | 13.572 | 12.81 | 2.12 | S |
| H old | 20261221-133326-slot1 | Market | 144.7 | 6.909 | 9.199 | 11.984 | 12.34 | 3.04 | S |
| H new | 20261221-113624-slot1 | Anvil | 195.0 | 5.129 | 6.406 | 8.218 | 12.02 | 1.36 | S |
| H new | 20261221-113624-slot1 | Market | 124.8 | 8.012 | 10.727 | 14.875 | 33.56 | 23.88 | S |
| H new | 20261221-121653-slot1 | Anvil | 177.9 | 5.621 | 7.152 | 8.914 | 14.19 | 3.8 | S |
| H new | 20261221-121653-slot1 | Market | 143.0 | 6.994 | 8.836 | 10.818 | 11.46 | 1.69 | S |
| J old | 20261221-113850-slot1 | Anvil | 187.3 | 5.339 | 6.863 | 15.984 | 23.3 | 11.93 | P |
| J old | 20261221-113850-slot1 | Market | 141.4 | 7.074 | 9.469 | 18.887 | 17.31 | 7.89 | P |
| J old | 20261221-122014-slot1 | Anvil | 185.2 | 5.399 | 7.373 | 12.284 | 13.56 | 3.01 | P |
| J old | 20261221-122014-slot1 | Market | 155.0 | 6.45 | 8.439 | 9.96 | 12.8 | 2.87 | P |
| J new | 20261221-114515-slot1 | Anvil | 178.5 | 5.601 | 7.304 | 9.661 | 11.79 | 1.37 | S |
| J new | 20261221-114515-slot1 | Market | 146.3 | 6.834 | 9.481 | 12.294 | 12.7 | 3.43 | S |
| J new | 20261221-132958-slot1 | Anvil | 176.2 | 5.675 | 7.05 | 17.282 | 12.57 | 2.06 | S |
| J new | 20261221-132958-slot1 | Market | 154.9 | 6.454 | 8.507 | 9.727 | 12.23 | 2.77 | S |
| H+J old | 20261221-115819-slot1 | Anvil | 168.0 | 5.952 | 8.052 | 11.704 | 27.4 | 16.86 | P |
| H+J old | 20261221-115819-slot1 | Market | 149.5 | 6.689 | 8.752 | 12.022 | 13.07 | 3.77 | P |
| H+J old | 20261221-124450-slot2 | Anvil | 189.9 | 5.265 | 6.578 | 13.25 | 11.63 | 1.33 | S |
| H+J old | 20261221-124450-slot2 | Market | 162.7 | 6.148 | 8.155 | 10.813 | 11.13 | 1.62 | S |
| H+J new | 20261221-120543-slot1 | Anvil | 186.4 | 5.366 | 6.869 | 9.852 | 12.98 | 2.54 | S |
| H+J new | 20261221-120543-slot1 | Market | 147.8 | 6.767 | 9.218 | 12.615 | 12.59 | 3.08 | S |
| H+J new | 20261221-130218-slot2 | Anvil | 181.5 | 5.511 | 7.41 | 18.239 | 26.99 | 15.82 | P |
| H+J new | 20261221-130218-slot2 | Market | 140.5 | 7.116 | 9.876 | 13.83 | 18.14 | 8.91 | P |

#### OBVR runs

| Route | Run | Scene | FPS | Mean | P99 | Worst | Work | Max work | Late % | CPU % | Other % | Policy |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| Child only | 20261221-102428-slot2 | Anvil | 89.4 | 11.188 | 11.12 | 22.224 | 7.539 | 16.922 | 0.69 | 11.39 | – | S |
| Child only | 20261221-102428-slot2 | Market | 89.0 | 11.234 | 22.222 | 22.223 | 8.643 | 17.36 | 1.11 | 12.8 | – | S |
| Child only | 20261221-132144-slot2 | Anvil | 89.8 | 11.134 | 11.113 | 22.223 | 7.386 | 15.863 | 0.21 | 9.74 | 1.9 | S |
| Child only | 20261221-132144-slot2 | Market | 89.0 | 11.234 | 22.221 | 22.223 | 8.099 | 18.91 | 1.11 | 11.37 | 2.87 | S |
| H old | 20261221-101421-slot1 | Anvil | 88.8 | 11.258 | 22.222 | 22.223 | 7.679 | 14.666 | 1.32 | 13.78 | – | S |
| H old | 20261221-101421-slot1 | Market | 88.8 | 11.258 | 22.222 | 22.224 | 8.552 | 16.998 | 1.32 | 11.58 | – | S |
| H old | 20261221-133850-slot1 | Anvil | 89.9 | 11.126 | 11.113 | 22.222 | 7.315 | 19.428 | 0.14 | 8.83 | 1.05 | S |
| H old | 20261221-133850-slot1 | Market | 89.7 | 11.149 | 11.113 | 22.223 | 8.339 | 16.415 | 0.34 | 9.4 | 1.05 | S |
| H new | 20261221-112844-slot1 | Anvil | 89.4 | 11.188 | 11.113 | 22.224 | 7.327 | 18.547 | 0.69 | 9.4 | 1.51 | S |
| H new | 20261221-112844-slot1 | Market | 87.8 | 11.384 | 22.223 | 22.224 | 8.753 | 21.958 | 2.46 | 11.78 | 2.06 | S |
| H new | 20261221-133559-slot1 | Anvil | 89.9 | 11.126 | 11.113 | 22.223 | 6.734 | 15.008 | 0.14 | 8.39 | 0.8 | S |
| H new | 20261221-133559-slot1 | Market | 89.6 | 11.157 | 11.115 | 22.223 | 8.193 | 17.342 | 0.41 | 9.61 | 0.85 | S |
| J old | 20261221-105106-slot2 | Anvil | 89.8 | 11.134 | 11.113 | 22.222 | 6.827 | 18.312 | 0.21 | 8.57 | – | S |
| J old | 20261221-105106-slot2 | Market | 88.7 | 11.274 | 22.222 | 22.223 | 8.535 | 16.293 | 1.46 | 10.72 | – | S |
| J old | 20261221-134136-slot1 | Anvil | 89.9 | 11.126 | 11.113 | 22.223 | 6.935 | 16.498 | 0.14 | 8.56 | 0.86 | S |
| J old | 20261221-134136-slot1 | Market | 88.7 | 11.274 | 22.222 | 22.224 | 8.176 | 16.687 | 1.46 | 10.81 | 1.75 | S |
| J new | 20261221-112326-slot1 | Anvil | 89.6 | 11.165 | 11.113 | 22.223 | 7.4 | 15.483 | 0.48 | 9.02 | 1.07 | S |
| J new | 20261221-112326-slot1 | Market | 89.9 | 11.126 | 11.113 | 22.222 | 7.634 | 19.396 | 0.14 | 9.37 | 1.0 | S |
| J new | 20261221-134422-slot1 | Anvil | 89.4 | 11.188 | 11.115 | 22.224 | 7.62 | 17.499 | 0.69 | 10.09 | 2.1 | S |
| J new | 20261221-134422-slot1 | Market | 88.9 | 11.25 | 22.221 | 32.768 | 8.417 | 25.086 | 1.18 | 10.91 | 1.77 | S |
| H+J old | 20261221-105553-slot2 | Anvil | 89.4 | 11.188 | 11.114 | 22.224 | 7.577 | 16.395 | 0.69 | 10.64 | – | S |
| H+J old | 20261221-105553-slot2 | Market | 80.4 | 12.442 | 22.223 | 33.333 | 9.395 | 29.298 | 11.9 | 20.07 | – | S |
| H+J old | 20261221-112603-slot1 | Anvil | 89.8 | 11.142 | 11.113 | 22.223 | 7.199 | 14.973 | 0.28 | 8.88 | 0.97 | S |
| H+J old | 20261221-112603-slot1 | Market | 89.8 | 11.142 | 11.114 | 22.223 | 7.945 | 16.62 | 0.28 | 9.16 | 1.01 | S |
| H+J new | 20261221-111055-slot1 | Anvil | 89.9 | 11.126 | 11.113 | 22.223 | 7.287 | 12.592 | 0.14 | 9.73 | 1.83 | S |
| H+J new | 20261221-111055-slot1 | Market | 89.3 | 11.203 | 11.114 | 22.224 | 8.542 | 18.79 | 0.83 | 11.59 | 1.85 | S |
| H+J new | 20261221-131138-slot2 | Anvil | 89.8 | 11.142 | 11.114 | 22.223 | 7.178 | 15.948 | 0.28 | 9.79 | 1.45 | P |
| H+J new | 20261221-131138-slot2 | Market | 84.5 | 11.834 | 22.223 | 22.224 | 8.574 | 17.525 | 6.51 | 13.16 | 5.41 | P |

### What slows down

**Measured.** With both old routes active the same VR Market test
scored 80.4 and 89.8 FPS. Total CPU usage averaged 20.07% and 9.16%.
In the slower run the update cost 4.491 ms versus 3.894 in the first
child-only run, rendering 4.904 versus 4.749, and GPU scene passes
4.985 versus 4.976. All 155 late beats exceeded 11.11 ms of work.

**Measured.** With both new routes the two Market runs had similar
mean work (8.542 and 8.574 ms), but 12 and 89 late beats respectively.
All exceeded 11.11 ms of work. On the second run, late beats averaged
6.615 ms of update and 6.084 of rendering versus 3.851 and 4.436
on time. The busiest game thread waited on the Linux run queue for
1.16 and 4.78 ms per complete two-second sample respectively. This
is much less than the accumulated missed periods. On the monitor,
the new H-only Market runs scored 124.8 and 143.0 FPS with 23.88%
and 1.69% utilization outside the process. In Anvil the combined
monitor comparison reversed between light and heavy background load.

**Derived.** The rate loss is sensitive to slow updates and renders
at the 90 Hz boundary. Neither single route consistently reproduces
the combined slowdown. The data do not isolate the effect of CPU
contention, governor, game state or an interaction between hooks.
The exact underlying cause is **unverified**. The offline gains did
not produce a reliable in-game gain. Prefer `EnableChildIndex=2`,
`HavokStripCache=0`, `StripJoin=0` for this profile. Keep the two
strip routes available for experiments. The local `strips-startup-preview`
uses the recommended switches. The `strips-preview` enables all three.
Both packages retain the player template's `AssetOptimizer=1`. All timing
runs used `AssetOptimizer=0` to isolate the strip routes.

**Measured, exclusions.** Queue timeouts, an interrupted monitor run
at 123847 and two failed starts (VR H old, monitor H+J new at 125306)
provided no complete pair of views. The monitor H old attempt
`20261221-133231-slot1` crashed before the script started. The last
H counter was zero. The same setup finished on retry at 133326.
**Read.** The EXE at 0x004016B0 writes to EDX+8 in the routine
at 0x00401690 (inferred MemoryHeap::RemoveBlockFromFreeList).
**Measured.** EDX was 0xFFFFFFFF, fault address 7. The source of
that invalid link is **unverified**.

**Measured, validation.** 117 engine tests and 77 plugin tests passed,
as did the strict native build, ASan and UBSan on NativeCacheTest,
the packaging checks and 14 asset tests. The rebuilt DLL matched
the timed version. Both installed OBNG DLLs and INIs, the Linux EXE
and the Better Cities resources BSA matched their initial SHA-256
values. Private copies only. Nothing deployed.

## Merging shapes in every mod's meshes (2026-12-22)

`[Route] MeshMerge` 0 off, 1 count only, 2 on. `MeshMergeRadius` (512) limits
a joined shape. `[Probe] MeshMergeTrace=1` names each merged model.

**Read.** `BSStream::Load` 0x006F9980 loads every model, loose or from an
archive, through the one call at 0x006F99D4. A compressed archive file only
skips forward (Seek 0x0042BB30), so its bytes, once read, are loaded from
memory (0x00712070), merged or not. BetterCitiesShapes patches the same call:
with MeshMerge on it finds other bytes there and stays out.

**Rule.** Shapes join when their properties have the same content, their
vertex data the same layout, and every node on the way is fixed scenery.
Refused: animation, skins, alpha blending, moving bodies, `Prn` attachments,
arrows and quivers, and the folders of armour, clothes, weapons, creatures,
characters, effects, menus, sky and lockpicking. Nodes all stay.

**Measured, offline** over the Windows mod list (101 plugins, 39 archives,
25,206 NIFs, 79,032 shapes), each result checked for its triangles and its
vertex places:

| limit (radius / growth) | shapes fewer | files |
|---|---:|---:|
| old rule (same node, same property blocks) | 588 | |
| 512 / 1.25 (used) | 5,741 | 1,670 |
| 1024 / 1.5 | 6,281 | 1,689 |
| none | 6,384 | 1,692 |

Better Cities 2,193, the game's own meshes 1,449, xxsnusdungeons 663, Unique
Landscapes 400. A model costs 9 us in the median, 330 us at the 99th
percentile, 15 to 28 ms in the one worst case.

**Measured, in the game** (harness, no SteamVR, Linux mod list, not
exclusive): 219 models read, 9 merged, 140 shapes fewer, 132 of them in
BruMagesGuild01, no retries, short reads or errors. 25.3 ms in all, longest
7.68 ms. Eye pictures at four marks in that hall: at most 0.04 % of the pixels
differ from a run without it. Two runs without it differ by up to 2.68 %.
Scenario `tools/hand-scripts/obng-mesh-merge-pictures.txt`.

**Measured, frame time** (commit 6b61d82, DLL 72a19140, runs 0 2 0 2 of
`tools/hand-scripts/obng-profile-mesh-merge.txt`, the Windows mod list,
exclusive, 90 Hz stand-in headset, no SteamVR, AI off). The median of a
frame's work (render and update) in ms over four headings of 2.9 s each:

| place | off | on | off | on | change |
|---|---:|---:|---:|---:|---:|
| Bruma guild hall | 2.88 | 2.75 | 2.84 | 2.69 | -0.14 (5 %) |
| Market District | 6.20 | 5.83 | 6.23 | 5.84 | -0.38 (6 %) |
| Anvil, Better Cities | 5.33 | 5.18 | 5.20 | 4.96 | -0.20 (4 %) |

Both runs with it are below both without it at every place. By heading, the
guild hall's first two (-0.26, -0.20) and the Market's last (-0.57) stand clear
of the noise. Anvil's four do not, so its gain is weak evidence. The 99th
percentile in the guild hall fell from 6.26 and 6.12 to 5.15 and 5.48, in the
Market and Anvil it did not fall (Market 9.14 / 9.42 to 9.40 / 10.43). Late
frames 0 to 0.52 % on both sides. The delivered rate is 89.3 to 90.0 fps
either way, as the headset's rate caps it.
Loading: 736 models read, 41 merged, 285 shapes fewer, 41 to 43 ms in all
over the run, the longest 7 to 9.5 ms. No retry, short read or error.
Other sessions' runs lay between the pairs, none beside a run.
**Unverified:** the look of Better Cities and the other mods, the native
Windows game.

## PyFFI's optimize, at load, for every mod (2026-12-22)

`[Route] MeshTidy` and `[Route] MeshCollision` (0 off, 1 count, 2 on) do what
PyFFI's `optimize` does to a NIF, in memory, each time the engine loads a
model. The files stay as they are. Code: `NifTidy.h`, `NifTriangles.h`,
`NifSkinParts.h`, `NifCollide.h`, `NifDocument.h`, `NifAnimation.h`,
`NifParticles.h` in `src/engine/io`, `plugin/src/CollisionTree.cpp`; tests
`tests/NifTidyTest.cpp`.

**Why strips matter. Read:** the engine makes one `DrawIndexedPrimitive` for
every triangle strip, for rigid shapes and for each part of a skinned one
(0x00767520). A triangle list is one call. Some mods ship thousands of strips
a model.

| PyFFI step | here |
|---|---|
| OptimizeGeometry: equal vertices, triangle order | yes; always one triangle list, never strips. Equality in steps of 0.001 (UV 1e-5) |
| OptimizeGeometry: skin partitions | each part's strips become one list; vertices, weights and bones keep their places, so .egm and .tri files still fit |
| MergeDuplicates | yes, equal properties, textures, geometry, tangents |
| OptimizeCollisionBox | yes, twelve triangles wound outwards |
| OptimizeCollisionGeometry | equal points joined. No packed shape: the engine builds a search tree over the strips instead (0x008C3A10) |
| CleanFarNif | yes, but alpha and vertex colours stay, as they show |
| CleanRefLists, DetachHavokTriStripsData, FixTexturePath, ClampMaterialAlpha, FixBhkSubShapes | yes |
| DelUnusedRoots | roots that name properties or skins; other extra roots leave the file alone |
| FixEmptySkeletonRoots | no: the game loads such files today, and nothing measured asks for it |

Which steps a model gets (`KindOf`): menus, sky, lock picking and land LOD
none; creatures, characters, effects, worn armour and clothes, and every model
with a controller, particles, a ragdoll or lights only the order of their
triangles; `_far.nif` the far steps; all others everything.

**Measured** over the 25,206 models of the Windows mod list (every changed
model read back, its triangles compared with the original's, and tidied a
second time to see that nothing changes any more): 24,215 are read, 641 are of
older formats, 184 are left out by folder, 166 hold something unknown. 15,175
change. 898,781 strips become 72,382 draws (all models once each; not a
frame). 578,050 vertices fewer in 6,228 models, vertex transforms 39.4 to
35.5 million, 5,470 equal blocks joined, 302 boxes, 94 trees, 652,102
collision points fewer. In 68 the triangles could not be compared (values that
are no numbers, for one). One model differs only by an entry that was listed
twice. Time a model: median 0.1 ms, 99th percentile 2.6 ms, worst 25 ms, with
six at once.
Most strips: xxsnusdungeons 488,076 fewer, Maskar's Oblivion Overhaul 262,259,
loose creatures 39,955, Better Dungeons 18,384. Better Cities 3,319.

**Measured, frame time** (DLL e8638b09, runs off on off on of
`tools/hand-scripts/obng-profile-mesh-tidy-caves.txt`: MeshMerge, MeshTidy and
MeshCollision together, 0 against 2; the Windows mod list, exclusive, 90 Hz
stand-in headset, no SteamVR, AI off). Three caves chosen because their plants
and floors have the most strips, so this is the best case, not the usual one.
The median of a frame's work in ms:

| place, heading | off | on | off | on | change |
|---|---:|---:|---:|---:|---:|
| FieldhouseCave02, 0 | 6.95 | 4.20 | 7.77 | 4.75 | -2.9 |
| 90 | 3.76 | 3.05 | 4.17 | 3.33 | -0.8 |
| 180 | 8.04 | 4.71 | 8.85 | 5.16 | -3.5 |
| -90 | 15.80 | 7.01 | 18.92 | 7.46 | -10.1 |
| RedwaterSlough, 0 | 10.75 | 5.82 | 10.66 | 4.01 | -5.8 |
| 90 | 12.45 | 9.21 | 12.53 | 5.19 | -5.3 |
| 180 | 6.47 | 7.83 | 7.70 | 6.20 | -0.1 |
| -90 | 4.00 | 4.03 | 3.80 | 3.50 | -0.1 |
| BloodRunCave, 0 | 16.92 | 7.39 | 15.94 | 7.49 | -9.0 |
| 90 | 7.79 | 4.33 | 7.00 | 4.59 | -2.9 |

Over the four headings, late frames fell from 26 and 27 % to 0.2 % in
Fieldhouse and from 26 and 29 % to 0.2 and 0.5 % in Redwater, the rate rose
from 74 - 77 to 90 fps, the headset's cap. The gain is in the render half
(Fieldhouse 5.6 and 6.4 to 2.2 and 2.4 ms). Redwater's first run with the steps
had a slower update than all others (3.8 against 2.2 to 2.8 ms), cause unknown.
The capture ended before BloodRunCave's last two headings. 43,817 strips fewer
in the 522 models changed over a run; 257 ms of work at load, longest 5.6 ms.

**Eye pictures** (off against on, clear weather): the guild hall at most 0.2 %
of the pixels, Anvil 0 to 2.2 %, apart from its first mark, where the weather
was still changing. The Market says nothing by number: the crowd pushes the
player about. By eye its buildings are the same. BloodRunCave is equal at a
threshold of 4 of 255 too. In the other two caves water and a figure differ.
The caves are dark (median 1 to 6 of 255), so that check is weaker.

**A search tree that came out empty.** In one of the first two runs with
MeshCollision one of six trees had no code, and nothing would have collided
with that model. **Read:** the builder's table of 13 directions is shared and
written anew for every tree (0x009554E0), so building is now one at a time.
Whether that was the cause is **unverified**: in the runs since then no thread
had to wait for another and all six trees were good. Whatever the cause, an
empty tree now makes OBNG load the original model. `[Probe]
MeshCollisionFail=1` forces that: all six trees refused, the four models loaded
as they were, no crash.

**Unverified:** native Windows, and long play.

## Packed archives unpacked in one go (2026-12-22)

Guides tell players to repack the game's BSA archives without compression.
`[Route] ArchiveInflate` makes that less needed: 0 off, 1 compare, 2 on.

**Read.** The game has zlib 1.2.1. Its inflate 0x007425A0 is called at two
places: 0x0042C798 in CompressedArchiveFile::ReadF 0x0042C6F0 and 0x0045068B in
TESFile's 0x00450550 (packed records). The archive files' buffers
(0x00B04360) are 2 MB, and 128 KB once 0x0042BA50 has run. From then on every
larger file is read and unpacked in pieces.

**Built.** `src/engine/io/Inflate.h`, OBNG's own code, unpacks a whole stream
at once. It accepts only a stream that ends well, fills its room exactly and has
the right checksum. Anything else goes to the game's zlib. Class A. A file
larger than the buffers is read whole at its first read, straight to where the
caller wants it if that read takes all of it. Limits: 32 MB, 4 MB when it has to
wait in the file's buffer.

**Measured, outside the game.** The EXE's own inflate, mapped into a test
process, against ours. All 41,418 packed files of four archives gave the same
bytes, none was refused:

| archive | the game's | ours | longest file |
|---|---:|---:|---:|
| Oblivion - Textures - Compressed (18,005 files) | 5,202 ms | 3,598 ms | 18.2 / 13.3 ms |
| Oblivion - Meshes (20,182) | 2,814 ms | 2,048 ms | 18.5 / 12.1 ms |
| DLCShiveringIsles - Meshes (3,014) | 510 ms | 371 ms | 4.3 / 3.0 ms |
| Knights (217) | 124 ms | 83 ms | 5.7 / 4.0 ms |

A further 122,295 random streams agreed with zlib-ng, broken ones included.
libdeflate, built for 64 bits, needs 0.74 of our time. BMI2, larger tables and
-O3 changed ours by 7 % at most.

**Measured in the game, mode 1** (the fight of the tutorial, the Linux mod
list, other runs beside it, so the times are rough): 11,021 records 199 to
151 ms, 233 big files 261 to 193 ms, 1,444 small files, 0 different. The gain is
about a tenth of a second at a start, and none in the frame rate.

**In the game, mode 2** (f5362cc, DLL b3a285a66af99d24, slot runs
places 20261222-210900 and fight 20261222-211059, both PASS): 435 and 233 big
files, 1,642 and 1,446 small ones, 11,079 and 11,021 records, 0 refused. The
longest on the main thread took 5.1 ms. Windows is **unverified**.

**The stall in the fight** (docs/performance-backlog.md row 13: 23 to 25 ms on
the main thread, November) did not show: no texture of 3 ms or more was loaded on the main
thread during the fight. **Unverified** with the Windows mod list.

## Textures: what the optimizer covers (2026-12-22)

**Measured** over the same list: 40,597 textures, 32,529 outside the menu
folders with mipmaps already. Of 286 without, 64 pixels or more a side, 275
were covered. The other 11 were 24-bit. No 16-bit file and none with a side
that is no power of two. 24-bit and the 16-bit formats (565, X1555, 1555,
4444) now get their mipmaps from `BoxTail` in OBNG, as texconv cannot write
them back in their own format.

## Uncompressed textures, counted (2026-12-22)

**Measured** with `tools/count/count_textures.py` over the Windows game's Data
folder, archives included, a loose file hiding the archives': 35,340 textures,
34,369 of them DXT. Outside the menus 822 are uncompressed: 140 normal maps
(294 MB) and 682 others (374 MB). 447 have 256 pixels or more a side and hold
657 MB of it. They come from few mods: a dungeon mod (xxsnusdungeons), Maskar's
Oblivion Overhaul's armour, one lich texture. The largest are three of
2048x2048, 22 MB each. Only those near the player are in memory.

The 8-bit ones among them are small already. **Measured**: 160 textures of 24 or
32 bits have 256 pixels or more a side, 91 of them in xxsnusdungeons, 30 in
Maskar's. Copies written by the pinned texconv (`-dx9 -sepalpha -nogpu`, DXT1
without alpha, DXT5 with) and compared with the original's top level:

| | textures | MB with mipmaps | loss |
|---|---:|---:|---|
| colour | 81 | 266 to 46 | median 40 dB, worst 26.6 dB |
| normal maps | 78 | 294 to 63 | median 2.7 degrees mean error, worst 11.8 |
| colour, 36 dB or better | 61 | 185 to 35 | |
| normal maps, 2 degrees or less | 22 | 69 to 16 | |

With those two limits 83 textures would shrink from 254 to 51 MB. They are never
all in memory at once. **Unverified**: what a load of one costs and gains.

### The route: CompressTextures

Built in 805926d on the branch `claude/texture-compress`, off, not yet run in the game
([handoff](../docs/subsystems/mod-assets.md)).

Class C: another picture on purpose, within a tolerance. `[Route] CompressTextures`
(src/engine/io/DdsCompress.h, plugin/src/PackedTextures.cpp) takes textures of
24 or 32 bits with 256 pixels or more a side when the game creates them. A
thread of its own has the pinned texconv write a DXT1 copy, or DXT5 where the
alpha is used. OBNG decodes the copy's top level and keeps it only at 36 dB or
more, for the colours that can be seen and for the alpha. A copy that is kept is
used from the texture's next load on; one that is not leaves a mark, so it is
not tried again. The copies are read from the disk when needed, none stays in
memory.

**Measured** outside the game with the real converter
(plugin/tests/PackedTexturesWindowsTest.cpp under Wine, copies of the textures
counted above, 157 of 159 eligible): 81 copies used, 231 to 50 MB; 76 keep their
original. A second session found all 81 again, none wrong. The longest key and
read took 15.2 ms, with three such tests side by side on a busy machine. The key
alone takes 5.8 ms for 22 MB (32-bit build, Linux).

**Measured**, twelve textures with mipmaps of their own: the copy's next two
levels follow the original's own, not a plain average of the top level (27.7 dB
against the original where the average is at 15.2). Only the top level is held to
the 36 dB. In one of the four with a top level above 36 dB a lower level fell
just under it (35.7).

Normal maps are judged by the same 36 dB, not by an angle. **Unverified**: the
look in the game, the load time in the game, memory saved in play.

## Records to clean, counted (2026-12-22)

**Measured** with `tools/count/count_dirty_plugins.py` over the 101 active
plugins of the Windows list: 589 deleted references in 11 plugins, 424 records
the same as their masters'. Checked against LOOT's masterlist, which holds
TES4Edit's numbers by checksum: the deleted references agree for each of the
eight plugins listed there with some (Knights 255, Thieves Den 135, Frostcrag 94,
Battlehorn 72, Mehrunes Razor 15, Quest Of The Week 7, Orrery 2, Vile Lair 1).
The same records are counted too low (Frostcrag 64 of 73, Knights 33 of 121):
cells with children are counted apart, sorted fields are not sorted.

**Measured**: 587 of the 589 records are empty. 585 are objects (REFR), 3 people
(ACHR), 1 a creature (ACRE). Four have no record in a master.
In the masters, 6 have an enable parent and 3 a door's other side.

### The route: DeletedReferences

Built in ad82ee9 on the branches `claude/deleted-references` and
`claude/texture-compress`, off, not yet run in the game
([handoff](../docs/subsystems/mod-assets.md)). Class C: hidden instead of deleted.

What the game does (**read**, in the shipped bytes and in tes4decomp):

- `TESDataHandler::ConstructObject(TESFile*, bool)` 0x0044DCF0 (`__thiscall`, `ret 8`)
  makes an object from a record. Its calls: 0x0044F21C all plugins at the start,
  0x004D14EE a cell's temporary references, 0x0045BFD7 an object put back for a
  savegame, 0x00461479 the savegame's own objects. The route takes the first three.
- At the start only the temporary references of ESPs are read. Those of masters come
  with their cell (LoadTempDataFromFile 0x004D1340), and one whose form exists
  already is skipped.
- A deleted record whose object does not exist makes a reference without a base
  object. The master's record is then skipped, because the form exists.
- Where the object exists, `TESObjectREFR::Load` 0x004D9D00 takes all its extra data
  away, a door's other side included. That is what other mods trip over.
- `InitItem` 0x004DF820 sets the disabled flag from the enable parent. The
  route therefore takes the link away (SetEnableStateParent 0x00420280 with null).
- `Load` must not run on an empty record: the chunk reader would go on into the next record.
- Offsets in TESFile: tag 0x23C, length 0x240, flags 0x244, form id 0x248. In a form,
  flags at 8: deleted 0x20, disabled 0x800, persistent 0x400. A reference's extra list is at 0x44.

**Derived**: whatever hangs on a hidden object as its enable parent is hidden too. TES4Edit's
cleaning does the same.

Places to look at (**read** from the plugins): Tamriel cells (-4,-5) 90 objects of
Knights, (-21,18) 45, (33,-29) 24; Frostcrag (15,35) 12; Battlehorn (-22,24) 27,
(-23,24) 23. Test rooms: TestShrine 70, TestBrumaHouseInt 57, TestParadiseCave 48.

## Body parts joined at load (2026-12-27)

`[Route] JoinBodies` (0 off, 1 made and counted, 2 on; 2 in both INIs since 2026-12-27, an INI
without the key keeps it off). A creature is a skeleton and
a list of body part files; every shape of every part is drawn on its own. The
parts that share a look (texture, material, shape transform, skin transform)
become one skinned model in memory while they load. No file is changed. Code:
`src/engine/io/NifJoin.h`, `src/engine/loading/BodyJoinLogic.h`,
`plugin/src/BodyJoin.cpp`; tests `NifJoinTest`, `BodyJoinLogicTest`. It needs
MeshMerge's hook, which hands over the bytes the engine got.

**Read.** Four facts decide the design:

- A skinned shape is drawn once per skin partition (0x00767520), and a
  partition holds at most 18 bones. Joining the parts alone would leave
  as many draws; partitions that share bones are packed together as well.
- ModelLoader::QueueCreatureParts 0x0043CDE0 queues the list, the joined model
  is queued behind it with the same priority and parent, so the creature waits
  for it as for its parts. The model has no file: its name
  `obng\joined\<hash>.nif` is answered at QueuedModel::Run's read (0x00439517)
  from the parts' kept bytes (16 MB at most).
- BipedAnim::AttachToSkeleton 0x00478EC0 goes through the root's children in
  order, binds a shape's bones to the skeleton by name, and takes every plain node
  off the root and frees it (0x00478F9D, 0x00478FCF). A skin holds its bones as bare
  pointers. **A shape that stands behind its bone nodes therefore reads freed
  memory**: the first run crashed at 0x00479094. In all 19 skinned zombie files and
  666 of 670 skinned files of the base game's meshes looked at, the shapes come first (the four others are
  `_gnd.nif`, never attached). `NifJoinTest` plays the engine's walk.
- TESCreature::UnClone3D 0x0051C8C0 gives the parts back by the names in the record. All parts
  are still asked for, so the counts stay even; the joined model is given back
  beside them (0x0051C95E).

**Measured outside the game** (CREA records of Oblivion.esm, 226 different
lists, 143 with every file in the base archive): 20 lists join, all of them
zombies. 230 shapes become 40, 230 draws 96. Every drawn corner is the original's
bit for bit: vertex streams, weights, bone names, bind matrices. The head keeps its own shape (other
transforms), the hair too (blended).

**Measured in the game** (Steam Deck on battery, Classic Deck harness, flat 1280x800,
save OBVRHarnessTall, OBNG.dll `9d4e35a1730f2256`, each run `--exclusive`,
`tools/hand-scripts/obng-profile-join-bodies.txt`, in the order off on off on).
Fifty CreatureZombie1 stand in view, combat AI off. MangoHud frame times in ms, 4 to 17 s
after the mark "still", the harness's picture left out:

| JoinBodies | Frames | Mean | Median | p99 | Worst | Mean without zombies |
|---|---:|---:|---:|---:|---:|---:|
| 0 | 781 | 16.65 | 16.32 | 21.40 | 24.86 | 7.71 |
| 2 | 896 | 14.50 | 14.26 | 18.35 | 21.18 | 7.71 |
| 0 | 785 | 16.54 | 16.21 | 20.74 | 23.91 | 7.80 |
| 2 | 916 | 14.20 | 13.92 | 17.85 | 22.85 | 7.67 |

2.2 ms less at the mean, 3.0 at p99. OBNG's own count of skinned records fell from 761 and 790 a frame
to 214 and 208. The zombies walk about, so the views are alike, not equal. The
model is made once (3.9 and 4.0 ms on the loader's thread) and given to all fifty.

**Measured, a fight** (same setup; the `zombies` plan of `codex/zombie-combat-deck`: five legion soldiers, then
10, 25 and 50 zombies; order off on on off). Mean frame time in ms, 4 to 15 s after each wave's mark
(11 s for none, 19 s for the fifty):

| Zombies | off | on |
|---|---|---|
| none | 8.76, 8.72 | 8.79, 8.75 |
| 10 | 11.54, 11.70 | 10.99, 11.02 |
| 25 | 13.89, 15.08 | 14.17, 14.18 |
| 50 | 18.54, 21.18 | 17.69, 17.84 |
| 50, turned round | 15.24, 15.01 | 14.09, 14.91 |

Every wave is faster on average (0.3 to 2.1 ms), but no two fights are alike: at 25 one run without is
faster than both with, and at 50 the two runs without lie 2.6 ms apart. The size of the gain is the standing
scene's; the fight shows that it is still there and that nothing breaks. The
worst frames do not differ beyond their spread. All fifty got the model, no crash.

**Measured, the picture.** Six different zombies side by side with the originals:
complete, textures and light alike (looked at, not compared by pixel; they
move).

**Measured, OBVR's cuts** (`tools/hand-scripts/obng-join-bodies-cuts.txt`, OBVR of
622233d0): forearm, arm, lower leg and head come off a joined zombie, each with
its wound caps, no stretched triangle in the eye pictures (320x200). OBVR draws the
whole body shape again for a limb, as it does for a troll, so each cut limb
costs a joined zombie up to its five body draws once more. One difference: OBVR
gives a cut head the body's vertices only from 1/40 of the shape up. In the parts 23 of
613 and of 650 were enough, in the joined shape 46 of 3,763 are not, so the bit of neck
skin on the cut head is missing.

`JoinBodies=1` made the six models and gave none of them out (one run).

**Limits.** Lists with parts that share no look keep them; in the base game only zombies join. A creature
put together without having been queued keeps its parts, and the
next one of its look gets the model (not seen in any run: "asked late" 0).
**Measured, in VR** (2026-12-27, `tools/hand-scripts/obng-profile-join-bodies-vr.txt`: fifty of OblivionWalkers'
walkers in ten looks, both eyes in the single pass for the stand-in headset at 72 Hz, 1280x800 an eye, Deck
charging, exclusive, off/on/off/on; OBNG 7d513a1, OBVR 622233d0). The frame's work is render + update of OBVR's
capture, from 4 to 17 s after the mark `still`; "empty" is the same place before, from 7 s after the arrival on.

| | off | on | off | on |
|---|---|---|---|---|
| work, mean ms | 22.34 | 20.27 | 22.27 | 20.69 |
| work, p99 ms | 28.38 | 26.05 | 27.54 | 26.87 |
| work, worst ms | 31.32 | 28.85 | 30.27 | 29.85 |
| render / update, mean ms | 13.29 / 9.05 | 11.26 / 9.01 | 13.18 / 9.09 | 11.44 / 9.25 |
| GPU scene pass, mean ms | 12.26 | 11.37 | 11.73 | 11.01 |
| empty, work mean ms | 14.74 | 15.06 | 15.49 | 15.11 |
| frames a second, with walkers | 35.8 | 36.0 | 35.8 | 35.9 |

**Derived.** 1.8 ms a frame less (8 %), all of it in render; the walkers' own share falls from 7.2 to 5.4 ms.
The headset shows no more frames for it here: the place takes more than the 13.9 ms of 72 Hz even without
walkers, so both sides run at half the rate.

**Measured, a crowd appearing** (2026-12-27, `tools/hand-scripts/obng-join-bodies-appear.txt`, the VR setup above, the
harness's pictures off, off/on/off/on): the longest frame's work in the 3 s after ten walkers are placed at once, ms.

| | off | on | off | on |
|---|---|---|---|---|
| nothing placed (two marks) | 20.7, 20.1 | 19.2, 18.6 | 20.6, 20.9 | 17.7, 19.3 |
| ten in five new looks (three times) | 26.7, 26.1, 30.9 | 22.1, 25.6, 29.9 | 21.9, 27.1, 33.0 | 23.3, 26.1, 31.4 |
| ten in known looks (three times) | 35.5, 39.5, 43.5 | 28.3, 36.5, 33.6 | 35.6, 35.6, 37.4 | 28.8, 32.8, 33.2 |

Joining adds no long frame: it is done on the loading thread (15 looks in 71 to 74 ms, the longest 5.6 to 6.6 ms).
The numbers rise from row to row because the crowd stays and grows to sixty.

**Measured, OblivionWalkers** (its ESP written without Maskar's Oblivion Overhaul, one run each with `JoinBodies=2`, no crash):

- `obng-join-bodies-walkers-reload.txt`: all twenty vanilla looks join (230 draws become 96). Saved, another place
  loaded: of 20 models held none is left; the save loaded again: twenty made and given anew. The walkers are whole
  before and after (pictures).
- `obng-join-bodies-walkers-rise.txt`, the apocalypse on: the 69 walkers the spawn points rolled all got a joined
  body, and so did the three dead who rose. The mod takes its far dead walkers out of the world; the models went
  with them. With `JoinBodies=0` the same scene rolled 14 walkers, taken out the same way.
- `obng-join-bodies-walkers-cuts.txt`: forearm, arm, lower leg and head come off as they do off a zombie; the
  beheaded walker stays down, the other one gets up again.

**Unverified.** A real headset with SteamVR, Windows, mods that change zombies, OblivionWalkers' 44 looks on Maskar's Oblivion Overhaul's skeleton (that mod is not
on the Deck).

## A crash that is not OBNG's (2026-12-22)

**Measured.** One of four runs of `obng-mesh-merge.txt` ended at
OBVR.dll+1F2129 reading C3800088 (MeshMerge off). **Read.** OBVR's
`SayAtMark` (src/game/AlchemyBench.cpp) reads `b.candidates.refs[0]`'s and
`b.lastSeenRef`'s 3D at a hand script's mark after a cell change freed them.
The other three runs, one with the OBNG build from before this work, logged
garbage from the same line. Only a hand script's mark reaches it. Scenarios
that change cells set `Alchemy Enabled=0`. For OBVR to fix.
