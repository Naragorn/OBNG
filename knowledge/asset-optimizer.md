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
