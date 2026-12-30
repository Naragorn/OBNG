#!/usr/bin/env bash
# Apply only after bench_build_stereo.sh. Preserve that exact binary for :reference.
set -euo pipefail
cd "$(dirname "$0")/../.."
q="$PWD/build-engine/xr31"
tools="$PWD/tools/viblivion"
test ! -L build-engine && test ! -L "$q" && test -f "$q/Oblivion.guarded"
export TMPDIR="$PWD/build-engine" PYTHONDONTWRITEBYTECODE=1
if [[ ! -e "$q/Oblivion.preport" ]]; then
    test ! -e "$q/fork/src/RHI/Vulkan/GeometryBuffers.h"
    cp "$q/build/Oblivion" "$q/Oblivion.preport"
fi
python3 "$tools/geometry_overlay.py"
clang++ -O2 -Wall -Wextra -std=c++17 -I"$PWD/src/engine/render" "$tools/test_geometry.cpp" -o "$q/test_geometry"
"$q/test_geometry"
ninja -C "$q/build" -j4 Oblivion
patchelf --set-interpreter /usr/lib/ld-linux-x86-64.so.2 --remove-rpath "$q/build/Oblivion"
/usr/lib/ld-linux-x86-64.so.2 --list "$q/build/Oblivion" >/dev/null
sha256sum "$q/Oblivion.preport" "$q/build/Oblivion"
