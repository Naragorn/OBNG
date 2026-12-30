#!/usr/bin/env bash
# Deck only. Requires access to the private fork and a local retail installation.
set -euo pipefail
cd "$(dirname "$0")/../.."
work="$PWD/build-engine/native30"
tools="$PWD/tools/viblivion"
if ! command -v patchelf >/dev/null; then
    candidates=(/nix/store/*-patchelf-0.19.3/bin/patchelf)
    if [[ ${#candidates[@]} == 1 && -x ${candidates[0]} ]]; then
        export PATH="${candidates[0]%/*}:$PATH"
    fi
fi
for tool in clang++ clang cmake ninja pkg-config patchelf git curl bsdtar python3; do
    command -v "$tool" >/dev/null || { echo "Missing $tool" >&2; exit 1; }
done
test ! -L build-engine
mkdir -p build-engine
mkdir "$work"
export TMPDIR="$PWD/build-engine" PYTHONDONTWRITEBYTECODE=1
python3 "$tools/bench_assets.py" "$work/input"
rev=$(cd "$tools" && python3 -c 'from combat_probe import REVISION; print(REVISION)')
git init -q --bare "$work/source.git"
git -C "$work/source.git" fetch --no-tags --depth=1 https://github.com/Naragorn/viblivion.git "$rev"
mkdir "$work/fork"
git -C "$work/source.git" archive "$rev" | tar -x -C "$work/fork"
python3 "$tools/bench_overlay.py" "$work/fork"
bash "$work/fork/tests/vr/standin-runtime/build.sh" "$work/xr"

(
    target="$work/fork/toolchain/deps/minimp3-48e3a08"
    mkdir -p "$target"
    cd "$target"
    for name in minimp3.h LICENSE; do
        curl -fsSL --retry 2 --max-time 60 -o "$name" \
            "https://raw.githubusercontent.com/lieff/minimp3/48e3a085f0e1a99446b34614e1e7f17f09dc2e82/$name"
    done
    echo 'eb4b44812cfe77a358aa1820462cc877473a8d97206009ebecd18b60a123875a  minimp3.h' | sha256sum --check
    echo '6a1ee543e5282cd9061881edf462e6fdab181f328da71fc2c9a6950a80e94d01  LICENSE' | sha256sum --check
)

# Only the headers and pkg-config data are missing on the reference SteamOS image.
# No pacman transaction or host changes.
mkdir "$work/deps"
(
    cd "$work/deps"
    base=https://steamdeck-packages.steamos.cloud/archlinux-mirror/extra-3.9/os/x86_64
    while read -r sha pkg; do
        curl -fsSL --retry 2 --max-time 95 "$base/$pkg" -o "$pkg"
        echo "$sha  $pkg" | sha256sum --check
        bsdtar -xf "$pkg" usr/include usr/lib/pkgconfig
    done < "$tools/bench_deps.sha256"
)
p="$work"
dep="$p/deps"
cat > "$dep/SDL2Config.cmake" <<'EOT'
set(SDL2_INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/usr/include/SDL2")
set(SDL2_LIBRARIES "/usr/lib/libSDL2.so")
EOT
export PKG_CONFIG_PATH="$dep/usr/lib/pkgconfig"
sed -i "s|^includedir=/usr/include|includedir=$dep/usr/include|" "$PKG_CONFIG_PATH"/*.pc
# The fork's post-link glob otherwise expands an empty FFMPEG_DIR to /lib/*.so.*.
# Limit packaging to its four FFmpeg libraries. Runtime loading uses /usr/lib.
mkdir -p "$dep/ffmpeg/lib"
for library in avformat avcodec avutil swscale; do
    library_path=$(realpath -e "/usr/lib/lib$library.so")
    ln -s "$library_path" "$dep/ffmpeg/lib/"
done
cmake -S "$p/fork" -B "$p/build" -G Ninja \
    -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_FLAGS_RELEASE="-O2 -DNDEBUG" -DCMAKE_C_FLAGS_RELEASE="-O2 -DNDEBUG" \
    -DSDL2_DIR="$dep" -DOPENAL_INCLUDE_DIR="$dep/usr/include/AL" -DOPENAL_LIBRARY=/usr/lib/libopenal.so \
    -DFFMPEG_DIR="$dep/ffmpeg" -DVIBLIVION_GAME_DIR= -DCMAKE_EXPORT_COMPILE_COMMANDS=ON > "$p/config.log" 2>&1 || { tail -32 "$p/config.log";exit 1; }
ninja -C "$work/build" -j5
# Resolve the wrapped toolchain's binaries against the SteamOS graphics and media stack.
for binary in "$work/build/Oblivion" "$work/build/shader_precompile"; do
    patchelf --set-interpreter /usr/lib/ld-linux-x86-64.so.2 --remove-rpath "$binary"
    /usr/lib/ld-linux-x86-64.so.2 --list "$binary" >/dev/null
done
patchelf --remove-rpath "$work/xr/libstandin-xr.so"
mkdir -p "$work/build/VkShaders"
"$work/build/shader_precompile" "$work/input/Data/Shaders" "$work/build/VkShaders" >"$work/shaders.log" 2>&1 || {
    tail -10 "$work/shaders.log"
    exit 1
}
tail -1 "$work/shaders.log"
sha256sum "$work/build/Oblivion" "$work/xr/libstandin-xr.so"
