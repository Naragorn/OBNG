# AssetOptimizer and missing DDS mipmaps

## Operation

**Read, OBNG `9dd1bf2`.** The player INI enables `AssetOptimizer=1` under
`[Route]`. Set it to 0 to turn off the scanner, converter and hook. A missing
`OBNG-texconv.exe` next to OBNG.dll or an occupied call site leaves the original
path intact. No separate OBSE plugin, ESP or change of mod priority is required.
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
