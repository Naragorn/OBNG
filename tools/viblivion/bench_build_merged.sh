#!/usr/bin/env bash
# Deck only. Requires access to the private fork and a local retail installation.
set -euo pipefail
cd "$(dirname "$0")/../.."
p="$PWD/build-engine/native30"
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
q="$PWD/build-engine/xr31"
test -d "$p/deps/ffmpeg/lib" && test -d "$p/input" && test ! -L "$p" || {
    echo 'Stage the reference archive and dependencies with bench_build.sh first' >&2
    exit 1
}
mkdir "$q"
export TMPDIR="$PWD/build-engine" PYTHONDONTWRITEBYTECODE=1
g="$p/source.git"
read -r fork upstream < <(cd "$tools" && python3 -c 'from merge_xr import FORK, UPSTREAM; print(FORK, UPSTREAM)')
git -C "$g" fetch --no-tags --depth=200 https://github.com/Naragorn/viblivion.git "$fork"
git -C "$g" fetch --no-tags --depth=200 https://github.com/new-coke/viblivion.git "$upstream"
git -C "$g" merge-base "$fork" "$upstream"
python3 "$tools/merge_xr.py"
mkdir -p "$q/fork/toolchain/deps"
cp -r "$p/fork/toolchain/deps/minimp3-48e3a08" "$q/fork/toolchain/deps/"
bash "$q/fork/tests/vr/standin-runtime/build.sh" "$q/xr"
ln -s "$p/input" "$q/input"
cp "$p/assets.json" "$q/"
dep="$p/deps"
export PKG_CONFIG_PATH="$dep/usr/lib/pkgconfig"
cmake -S "$q/fork" -B "$q/build" -G Ninja \
    -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_FLAGS_RELEASE="-O2 -DNDEBUG" -DCMAKE_C_FLAGS_RELEASE="-O2 -DNDEBUG" \
    -DSDL2_DIR="$dep" -DOPENAL_INCLUDE_DIR="$dep/usr/include/AL" -DOPENAL_LIBRARY=/usr/lib/libopenal.so \
    -DFFMPEG_DIR="$dep/ffmpeg" -DVIBLIVION_GAME_DIR= -DCMAKE_EXPORT_COMPILE_COMMANDS=ON > "$q/config.log" 2>&1 || { tail -32 "$q/config.log";exit 1; }
ninja -C "$q/build" -j5
# Resolve the wrapped toolchain's binaries against the SteamOS graphics and media stack.
for binary in "$q/build/Oblivion" "$q/build/shader_precompile"; do
    patchelf --set-interpreter /usr/lib/ld-linux-x86-64.so.2 --remove-rpath "$binary"
    /usr/lib/ld-linux-x86-64.so.2 --list "$binary" >/dev/null
done
patchelf --remove-rpath "$q/xr/libstandin-xr.so"
mkdir -p "$q/build/VkShaders"
"$q/build/shader_precompile" "$q/input/Data/Shaders" "$q/build/VkShaders" >"$q/shaders.log" 2>&1 || {
    tail -10 "$q/shaders.log"
    exit 1
}
tail -1 "$q/shaders.log"
sha256sum "$q/build/Oblivion" "$q/xr/libstandin-xr.so"
