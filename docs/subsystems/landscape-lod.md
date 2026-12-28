# Landscape LOD before launch

This optional tool builds distant terrain from the active Oblivion plugins.
The DLL's `LodLists` and `LodMerge` still handle distant objects such as
[JALOD – Oblivion Realm](https://www.nexusmods.com/oblivion/mods/56951).
Meshes and textures from JALOD remain separate downloads. The generator runs
outside the game. It changes no ESM, ESP, BSA, save or load order.

## Offline build

Use Python 3.11 or later and a native 64-bit C++20 compiler. From the repository root run

```sh
cmake -S src/landscape -B build-landscape -DCMAKE_BUILD_TYPE=Release
cmake --build build-landscape
ctest --test-dir build-landscape --output-on-failure
python3 tools/landscape/generate.py --engine build-landscape/obng-landscape \
  --data "$DATA" --order "$ORDER" --output "$CACHE" --world 60 --world 255242
python3 tools/landscape/check.py "$DATA" "$ORDER" "$CACHE" 60 255242
```

- `DATA` points to the game's Data directory. `ORDER` is the final resolved
  order, one plugin per line, including any generated patch. Alternatively,
  pass `--plugins /path/to/Plugins.txt` to generate.py for the master flag
  and timestamp ordering used by LodLists. Ties retain list order with a warning.
  Both lists are UTF-8. Include all masters.
- Use a new, private `CACHE` directory outside the game. The mod tree is
  `$CACHE/Data`. A later run replaces its managed outputs, removing tiles
  outside the new selection. Keep the directory exclusive to this tool.
- Repeat `--world` for resolved FormIDs (decimal or 0x-prefixed). Without
  it only Tamriel (60) is built. 255242 is OblivionRD001. Use `--tile -32 0`
  with one world and a separate cache for a single 32-cell tile.
- By default the base mesh and texture BSAs are followed by archives named
  for enabled plugins (exact stem or stem plus " - " suffix). For a different
  archive setup use repeated `--archive PATH` arguments for the entire stack,
  base files first. Last archive wins. Loose terrain materials in
  `Textures/Landscape` take priority. Missing materials stop the build.
  `--default-missing` substitutes default.dds with a warning per missing path.
- Unchanged Linux inputs use file identity, size, mtime and ctime in
  nanoseconds. Use `--verify-inputs` on coarse or synthetic filesystems.
  Windows always rereads sources. Rechecks hash the effective input for each
  tile including adjacent borders. A changed texture, land override or corrupt
  output causes the affected tiles to be baked again. The cache checks the
  baker and all three output hashes. It publishes only after all bakes finish
  and source metadata is rechecked. If interrupted during publication, rebuild
  in an empty private cache before using the output.

## Optional Steam launch on Linux

This is an experimental wrapper. An existing installation can keep its
current launch command. For a test profile with no loose LOD files at the
target paths, set the Steam launch option to
`python3 "/absolute/path/to/OBNG/tools/landscape/steam.py" %command%`.
Use the following optional section in `Data/OBSE/Plugins/OBNG.ini`.

```ini
[Landscape]
Enabled=1
Worlds=60,255242
DefaultMissing=0
```

With this section absent or `Enabled=0`, the wrapper skips terrain.
[Tree LOD](tree-lod.md) has its own independent switch. With both off,
the wrapper passes the command through. Only the wrapper reads these sections. It expects Steam app 22330,
a populated Proton prefix and its Plugins.txt. Put it after any tool that
activates a temporary patch, so it sees the final list. For a blocking custom
launcher, `generate.py --plugins ... --launch COMMAND ...` exposes the same
temporary links. Keep the command last, including Proton's own arguments.

The enabled wrapper holds the prefix's `obng-landscape` cache lock and links
each generated file into Data until the child exits. It refuses overlapping
loose files and symlinked destination directories. Use one profile at a time
per game installation. A forced kill can leave links behind. With the game
closed, remove only links pointing into that prefix's cache before retrying.
Manual offline output does not create links. No Steam settings are changed by
the build or tests.

## Limits

Only independent worldspaces with LAND are supported. Sparse tiles need
matching source terrain (two-block NiTriStrips or NiTriShape in local
coordinates and two 1024-square BC1 maps). Paint-only cells use that
fallback. Missing stock coverage, unsupported formats and excess strip
length stop the build. Archive redirection and third-party terrain naming
patches are outside the resolver. The baker uses representative DDS colours
with painted layer weights and vertex tint. It does not reproduce individual
near-field texels or compensate for custom terrain noise. The height tolerance
applies at sampled vertices and square centres, not every surface point.
See [the measurements and test boundaries](../../knowledge/distant-view.md#landscape-lod-before-launch-2026-12-28).
