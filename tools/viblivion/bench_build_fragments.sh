#!/usr/bin/env bash
# Run after bench_build_alpha.sh in the isolated Linux worktree.
set -euo pipefail
cd "$(dirname "$0")/../.."
q="$PWD/build-engine/xr31"
test ! -L build-engine && test ! -L "$q" && test -f "$q/Oblivion.preport"
export TMPDIR="$PWD/build-engine" PYTHONDONTWRITEBYTECODE=1
if [[ ! -e "$q/Oblivion.alpha" ]]; then
    test ! -e "$q/fork/src/RHI/Vulkan/FragmentProbe.h"
    cp "$q/build/Oblivion" "$q/Oblivion.alpha"
fi
python3 tools/viblivion/fragment_overlay.py
ninja -C "$q/build" -j4 Oblivion
patchelf --set-interpreter /usr/lib/ld-linux-x86-64.so.2 --remove-rpath "$q/build/Oblivion"
/usr/lib/ld-linux-x86-64.so.2 --list "$q/build/Oblivion" >/dev/null
sha256sum "$q/Oblivion.alpha" "$q/build/Oblivion"
