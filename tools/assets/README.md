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

The engine plugin does not link the offline inspector. No geometry, collision or BSA
replacement is enabled by these tools. See [measurements](../../knowledge/asset-optimizer.md).
