# GitHub release 0.1.5

Released on Nexus and [GitHub](https://github.com/Naragorn/OBNG/releases/tag/v0.1.5).
On 2026-12-20 the GitHub tag `v0.1.5` was verified at `62f3728`.
The uploaded ZIP, map and checksum file matched the local SHA-256 digests.
Build from `release-0.1.5` (62f3728), based on `v0.1.4` (4ad7183). This release
omits the new combat optimizations and DDS and NIF work. The player INI is
byte-for-byte identical to 0.1.4. The following fixes are included.

| Change | Release | Main | Evidence |
| --- | --- | --- | --- |
| Vilverin gate sound keys | 93449e2 | b1fa4cb | [Vilverin regression](../knowledge/voice-lines.md#vilverin-gate-sound-keys-2026-12-20) |
| Face stretching with Reloaded E3 | 4eed031 | cb56145 | [Vilverin fire](../knowledge/other-plugins-code-patches.md#stretched-faces-at-the-vilverin-fire-with-reloaded-e3-2026-12-20) |
| Lighting30 shadows in reflections | 07a007a | 543d0d5 | [Bawn](../knowledge/water-reflections.md) |
| Partial XML copies and read failures in the optional menu cache | 8ff5988 | 19a47bd | [Menu cache](../knowledge/menu-open.md) |

## Package checks

Built on Linux with clang-cl 23.1.7 and xwin using `tools/build-plugin.sh --no-deploy`,
then `python3 tools/release/package.py`. The release passed 94 engine tests, 74 plugin
tests and the package checks. The ZIP contains the 32-bit DLL, player INI and license
under `OBSE/Plugins`. Keep the map for crash reports.

Local files are in `artifacts/release/upload-0.1.5/` on the Linux machine.

| File | SHA-256 |
| --- | --- |
| OBNG-0.1.5.zip | `5252f584e8ca58d5785c561dbd788e7f476ed62328dada0dfe6c81547ed7aad3` |
| OBNG.dll | `75457489b06cf933f537aab0b4f0765647473f6bbbfd833a11e8cc364967e9e3` |
| OBNG.ini | `57f2f10b94718d7c0f6c90f78bb1a0467d3cc5d6c7bc0d78d582a46d820641d0` |

**Measured.** The extracted DLL and unmodified INI passed the Vilverin scene on Linux
in OBVR's stand-in runtime (20261220-210428-slot2). With timing probes, the published
0.1.4 DLL produced 9 early play calls in 12 activations. The packaged 0.1.5 DLL produced
12 in 12. The earlier tests for the three other fixes used separate builds.

**Unverified.** Listening to the sounds, running the package on native Windows and
testing it in a physical headset.

## The text

## OBNG 0.1.5

If you're updating from 0.1.4, replace `OBSE/Plugins/OBNG.dll`. You can keep your existing `OBNG.ini`.

- Fixed missing sounds when opening and closing gates in quick succession. Thanks to TheDragonborn99 for pointing us to the iron gates in Vilverin.
- Fixed faces stretching across the screen with Oblivion Reloaded E3.
- Fixed dark or missing reflections along the shore near Bawn when turning the camera.
- Fixed a memory leak if the optional menu cache runs out of memory while copying a menu. The cache remains off by default.

For a new installation, use Oblivion 1.2.0.416 with [xOBSE](https://www.nexusmods.com/oblivion/mods/37952) 22.13 or newer. Install `OBNG-0.1.5.zip` with your mod manager or extract it into Oblivion's `Data` folder. Launch through xOBSE.

Please include `OBNG.log` from the Oblivion folder when [reporting a problem](https://github.com/Naragorn/OBNG/issues).
