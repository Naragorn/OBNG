#!/usr/bin/env bash
# Optional stereo scheduling trial, after the guarded build.
set -euo pipefail
cd "$(dirname "$0")/../.."
q="$PWD/build-engine/xr31"
tools="$PWD/tools/viblivion"
test ! -L build-engine && test ! -L "$q" && test -f "$q/Oblivion.reference"
export TMPDIR="$PWD/build-engine" PYTHONDONTWRITEBYTECODE=1
clang++ -O2 -Wall -Wextra -std=c++17 "$tools/test_stereo_release.cpp" -o "$q/test_stereo_release"
"$q/test_stereo_release"
if [[ ! -e "$q/Oblivion.guarded" ]]; then
    python3 "$tools/stereo_overlay.py"
    cp "$q/build/Oblivion" "$q/Oblivion.guarded"
fi
cmp "$tools/BenchStereoRelease.h" "$q/fork/src/Oblivion/Misc/BenchStereoRelease.h"
ninja -C "$q/build" -j4 Oblivion
patchelf --set-interpreter /usr/lib/ld-linux-x86-64.so.2 --remove-rpath "$q/build/Oblivion"
/usr/lib/ld-linux-x86-64.so.2 --list "$q/build/Oblivion" >/dev/null
sha256sum "$q/Oblivion.guarded" "$q/build/Oblivion"
