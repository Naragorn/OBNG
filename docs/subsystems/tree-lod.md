# Missing tree billboards before launch

OBNG's existing LodLists handles distant placements. This optional tool adds
a missing DDS for each eligible tree model. Keep the final load order in
place, including any generated ESP or Bashed Patch. Run after the texture,
mesh and record tools. Landscape and tree generation use the same profile.
Neither changes that profile's plugins, saves or archives.

## Check the profile first

From the repository or extracted Deck kit root, use Python 3.11 or newer.

```sh
python3 tools/trees/billboards.py --data "$DATA" --plugins "$PLUGINS" --scan
```

Set DATA to the game's Data directory and PLUGINS to the active Plugins.txt.
The scan is read-only. An empty missing list means the profile already has
all eligible billboards. No capture, installation or launch option is needed.
The game can still hide trees through distance or display settings.

Use `--order FILE` for a resolved UTF-8 order instead of timestamp sorting.
For custom BSA stacks use repeated `--archive PATH` arguments including the
base files, last archive wins. The default stack is described in
[Landscape LOD](landscape-lod.md). Loose files win. Use a matching game
profile in the harness, including the same loose models and archive order.
The capture checks the resolved form type and model path. It cannot verify
which bytes the engine read from an archive of the same name.

## Build from source

The Deck kit includes both binaries. To rebuild them on Linux use a native
C++20 compiler and the i686 clang-cl toolchain described in
`plugin/cmake/toolchain-linux-clang-cl.cmake`.

```sh
cmake -S src/trees -B build-trees -DCMAKE_BUILD_TYPE=Release
cmake --build build-trees
ctest --test-dir build-trees --output-on-failure
cmake -S src/trees -B build-tree-dll -G Ninja -DCMAKE_BUILD_TYPE=Release \
  --toolchain "$PWD/plugin/cmake/toolchain-linux-clang-cl.cmake"
cmake --build build-tree-dll
```

## Fill gaps

Use a dedicated cache outside the game. For the Steam wrapper use
`CACHE="$STEAM_COMPAT_DATA_PATH/obng-trees"`. Set RUNNER to the matching
OBVR hand-script-run.py or the local Deck runner. Steam must be running.
The stand-in runtime, OBVR and the harness save must already work. The
capture DLL belongs only in the isolated slot. Do not install it in Data.

```sh
python3 tools/trees/billboards.py --data "$DATA" --plugins "$PLUGINS" \
  --output "$CACHE" --side 256 --dll build-tree-dll/OBNGTreeCapture.dll \
  --runner "$RUNNER" --plugin "$OBVR_DLL"
python3 tools/trees/check_billboards.py "$CACHE/Data"
```

Put runner options last. On a cold miss the tool starts one headless,
exclusive parallel slot without SteamVR. It supplies both the request file
and the capture DLL. It collects LOD 0 branches and leaf cards at the main
menu, then the short scenario loads the harness save. All rendering of the
DDS happens outside the game. The checker expects generated files and
reports the number of visible pixels for each mip. Skip it on an empty cache.

- Use the resulting `$CACHE/Data` tree as a mod layer or use the Steam
  wrapper. Keep the input profile free of the generated layer during rebuilds.
- Captures are keyed by model contents, settings, form, model name and seed.
  Output also depends on the baker, DDS sources, billboard height and side
  (128, 256 or 512). Linux skips unchanged profiles after checking metadata
  and output hashes. Use `--verify-inputs` for coarse or synthetic metadata.
- A new authored billboard removes the corresponding generated file at the
  next build. Unknown files in the output tree and linked cache entries
  stop publication. Keep the cache private. An interruption during publication
  may require a new cache. The OTG files are local game-derived data.
- The capture requires the Steam 1.2.0416 game and xOBSE. It is restricted
  to OBVR harness processes. The matching player DLL needs LodLists enabled
  to build placements from the profile. No player DLL change is required.

## Optional Steam integration

Use the [same blocking Proton wrapper](landscape-lod.md#optional-steam-launch-on-linux)
as Landscape. Both sections default off and work independently.

```ini
[TreeLOD]
Enabled=1
Side=256
```

The wrapper uses the prefix's `obng-trees` cache and links its files for
the lifetime of the blocking command. Prebuild missing geometry before
starting Steam's game command. An uncached model stops that launch with a
message. The wrapper never starts a second game or capture slot. Rerun the
prebuild with the changed profile or disable this section. The same rules
about symlinks, overlapping loose files and interrupted launches apply as
for Landscape.

## Visual limits

One upright image represents all references to a model. The first positive
SNAM seed (otherwise 1), one camera direction, fixed lighting and 4 by 4
samples per pixel approximate the fully animated tree. Each seed is fitted
inside the square with its root at bottom centre. Some silhouettes can
therefore be smaller than the full tree. Small bushes below the game's
distant size test are skipped. There is no separate frond or wind pass.
The baker supports DXT1/3/5 and standard packed RGB24 and RGBA/XRGB32
textures. It requires a conventional leading backslash and a single .spt
extension in ASCII model paths. Conflicting definitions sharing one
missing billboard stop the build. See the [slot results](../../knowledge/distant-view.md#tree-billboards-before-launch-2026-12-28).
