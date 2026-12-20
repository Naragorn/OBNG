# Oblivion asset inventory

Run from the root of the repository. The native inspector needs a little-endian C++20 host.
The Python driver uses the standard library. Choose an output path outside the game.

```sh
python3 -m unittest discover tools/assets
mkdir -p build-assets
clang++ -O2 -std=c++20 -Isrc tools/assets/inspect.cpp -o build-assets/inspect
python3 tools/assets/analyze.py /path/to/Data --inspector build-assets/inspect \
    --plugins /path/to/Plugins.txt --ini /path/to/Oblivion.ini --files > build-assets/assets.json
```

Omit both profile arguments to include every top-level BSA. Omit `--files` to keep only
totals and per-source results. The command exits unsuccessfully on archive, I/O or copy
verification errors and on missing configured master archives. Unknown NIF layouts are
reported separately by reason. The inspector receives bytes on stdin. Archive paths
are never extracted. Loose files and archives are only opened for reading.

## Interpreting a report

* `archives` records selected and excluded archives. For stock 1.2.0416 the estimate uses
  the explicit INI list and the case-sensitive `.esp` marker in Plugins.txt. Each matching
  line contributes a case-insensitive archive name prefix, including any space before
  the extension. One archive can match multiple entries. Each selected file is scanned once.
  Use the actual game's files and visible Data tree, including any mod manager overlay.
  External loaders, custom language encodings and virtual archives can change the result.
* `entries` includes each copy of each name, even if another mod could override it.
  `uncontested` includes paths seen once. `sources` groups loose files together and
  gives one row per archive containing matching assets. There is no assumed conflict winner.
* `eligible` and `mipBytes` use the DDS header and declared length. The inspector reads
  just the prefix of compressed DDS entries. Actual decoding, content matching, caching
  and residency depend on the texture seen by the game. A header scan cannot validate
  an entire compressed payload.
* `parsed` counts supported static NIF files. For an eligible mesh the remap compares
  positions, UVs, colors, normals and tangent streams exactly. `duplicates` counts
  redundant referenced vertices separately from `unused`. `compacted` counts smaller
  in-memory copies after a second parse and per-index comparison. `bytesSaved` is the
  size difference before compression. The inspector discards these copies.
* `drawCandidates` counts extra compatible siblings in a group. The grouping requires
  a common parent, geometry type, property references, transforms, flags, stream layout
  and 16-bit count limits. It rejects local transparency, hidden shapes and shapes with
  attached collisions. Inherited render state, scripts, object identity, culling,
  draw order and actual visibility still require separate validation.
* `bare` and `bareTriangles` count directly attached triangle strips on fixed rigid
  bodies without a bounding-volume tree between the body and the shape. `trees`
  counts existing MOPP blocks. These are inspection leads. No collision data is rebuilt.

## Better Cities preview

The optional OBNG route works on the archive stream already selected by the game.
Generate the inventory above with `--files` for the active profile, then run

```sh
python3 tools/assets/shapes.py /path/to/Data build-assets/assets.json > build-assets/OBNG-BetterCities.lst
```

Only use the output after both commands succeed. The list stores archive offsets,
lengths and SHA-256 digests for uncompressed, uncontested candidates in
`Better Cities - Resources.bsa`. It contains no meshes. Regenerate it after a change
to the archive or profile. The offline tools do not change the game or its files.

For an isolated test put the list beside the test copy of `OBNG.ini`. Under
`[Route]`, `BetterCitiesShapes=0` is the default and installs no hook. Set it
to `1` for a read-only match audit or `2` to let OBNG merge compatible siblings
in memory at model load. Neither mode requires Engine Refinements or the DDS
worker. The DDS switch is independent. Optional `[Probe]` setting
`BetterCitiesTrace=1` logs individual loads and preparation ticks.

Mode 2 further splits each compatible group by its local bounding spheres.
The loader considers at most eight open groups. The combined radius may not
exceed 1.5 times the smallest member radius. The squared radius times the
declared triangle count may grow by at most 25% relative to the sum of those
products for the original shapes. This estimates projected area at equal
depth. It cannot predict occlusion in a given camera view. An index match
can therefore log `plan unchanged` and use the original stream. No camera
queries or extra work per frame are required.

Missing or invalid lists, unfamiliar hook bytes, other archive layouts, loose
files and changed payloads leave the original load path in use. A rejected
copy falls back to the original stream. Restart with the switch at zero to
disable the route. Combining shapes can change culling, lighting, draw order
and references to individual shape names. See the [measurements and limits](../../knowledge/asset-optimizer.md).
