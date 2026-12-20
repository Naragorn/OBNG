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
