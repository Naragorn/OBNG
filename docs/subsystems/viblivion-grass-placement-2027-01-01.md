# Grass position three on the native renderer, 2027-01-01

[Cross-engine camera and raster controls](viblivion-raster-2027-01-01.md) · [GPU costs](viblivion-gpu-paired-2027-01-01.md)

## A register collision

**Read.** Package 017 GRASS2030.vso (2,248 bytes, FNV-1a32
`63fe1fdc`) indexes locations starting at vertex register c20. Its
third group addresses c22. The program also defines a local constant
at c22. The [earlier compaction study](grass-compact-2026-12-29.md)
kept both possibilities. At the pinned merge, `DxsoTranslator.cpp`
emits a relative-read helper checking local constants before the
uniform block. That substitutes a constant near zero for the third
placement. Direct references and other constants have separate uses.

**Read.** Microsoft's [vertex shader constant documentation](https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/def---vs)
gives shader-defined constants priority over values set through the
API. The [address register documentation](https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/dx9-graphics-reference-asm-vs-registers-address)
describes the indexed form. The reference for this narrow compatibility
trial is the observed Classic path through DXVK on this machine.
There is no general change to D3D9 constant semantics.

## Same position with two different indices

**Read.** Diagnostic `5a2c395` selects commands whose original range
includes the third group. It replays this group alone, then uses the
fourth group with the same position in c23. It leaves c22 unchanged
in the second control. The shader, diffuse binding, mesh pair,
view, remaining inputs, and disabled colour and depth writes are
those of the frozen replay. The main effect tested here is raw
coverage before alpha and depth. Alpha-only samples are not visible
screen pixels. Each backend has its own mip chain.

**Measured.** The Classic controls at indices 2 and 3 matched on
every tested raw and alpha-only count. On the old native build,
index 2 produced zero of both for **all 216** tested placements.
Index 3 yielded nonzero raw coverage in 119 of them. The 216
observations include both eyes and both source layouts. The remaining
28 draws in the source comparison did not address this group.

| Source layout | Full draws | Tested | Nonzero raw | Nonzero alpha | Native raw at index 3 | Native alpha at index 3 |
|---|---:|---:|---:|---:|---:|---:|
| sg3cx | 86 | 66 | 46 | 46 | 7,247,993 | 1,904,111 |
| sg3nx | 92 | 92 | 39 | 38 | 3,036,597 | 766,164 |
| sg3cd | 32 | 24 | 17 | 16 | 490,408 | 86,774 |
| sg3nd | 34 | 34 | 17 | 17 | 248,149 | 67,893 |

**Derived.** These missing placements account for almost the entire
raw-sample gap in this packet. They work in the opposite direction
to the performance gap. Suppressing them cannot count as an optimization.
The observation does not establish a missing plant at every third
position in every scene.

## Bounded compatibility route

**Read.** Class C. The reference for each isolated position is the
unmodified neighboring selector with the original placement. Required
tolerance on this device is zero raw and zero alpha-only sample
difference. In the complete draw the change must equal that same
contribution exactly. Draws excluding the group must not change.
Cross-engine totals are an independent diagnostic and do not replace
these per-draw checks.

The private Linux renderer reads `[Display] bBenchGrassPlacement=1`
at shader compilation. The route requires the exact reviewed vertex
program and an independently checked 64-bit fingerprint of the
generated source. It removes only the c22 branch in the relative
helper, rechecks the resulting source fingerprint and keeps the
original translation as fallback. No new per-draw work or additional
draw call. No modded shader is opted in by filename. The switch is
off by default. No installed game or player settings were changed.

**Measured.** The observer build at `f13c0f5` (SHA-256 prefix
`2cc66cdcfb42f5e2`) met the zero tolerance for every tested group
and every full draw. In the 28 unaffected commands both counts were
unchanged. The matched native controls with the new route produced
the counts in the last two columns above, for both positions.
The sum of absolute per-draw raw differences to Classic changed as
follows. Residuals are retained. The corrected draws are not claimed
to be bit-identical across drivers.

| Layout | Original gap | Corrected gap |
|---|---:|---:|
| sg3cx | 7,247,996 | 5 |
| sg3nx | 3,037,011 | 488 |
| sg3cd | 490,408 | 0 |
| sg3nd | 248,137 | 42 |

**Unverified.** These diagnostic comparisons do not measure final
visibility after subsequent draws, every colour and depth byte, weather
or mod changes, other packages, a Windows driver or a physical headset.

## Reproduction

**Read.** Start with the [material-aware source and replay captures](viblivion-raster-2027-01-01.md).
The first four controls used the unmodified observer. Use new run names
and a private tree for each replication. The extra draws and readbacks
are excluded from the following timing build.

```sh
cd tools/viblivion
python3 -B selector_run.py --exclusive sg3cx sg3nx sg5nx:native sg5cx:classic
python3 -B selector_run.py --exclusive sg3cd sg3nd sg5cd:classic sg5nd:native
python3 -B selector_run.py --report sg3cx,sg3nx,sg4cx,sg4nx,sg5cx,sg5nx sg3cd,sg3nd,sg4cd,sg4nd,sg5cd,sg5nd
bash bench_build_placement.sh
python3 -B placement_report.py --exclusive sg3cx sg3nx sg6sx sg6nx
python3 -B placement_report.py --exclusive sg3cd sg3nd sg6sd sg6nd
python3 -B placement_report.py --report sg3cx,sg3nx,sg4cx,sg4nx,sg5cx,sg5nx,sg6nx,sg6sx sg3cd,sg3nd,sg4cd,sg4nd,sg5cd,sg5nd,sg6nd,sg6sd
bash bench_build_placement.sh --no-observer
```
