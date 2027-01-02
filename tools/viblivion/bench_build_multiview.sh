#!/usr/bin/env bash
# Apply after bench_build_placement.sh with the mirror proof overlay.
set -euo pipefail
cd "$(dirname "$0")/../.."
q="$PWD/build-engine/xr31"
test ! -L build-engine && test ! -L "$q" && test ! -L "$q/build"
test ! -L "$q/Oblivion.clear" && test ! -L "$q/build/Oblivion"
if [[ ! -f "$q/Oblivion.clear" ]]; then
    test ! -e "$q/mv_base" && test -x "$q/build/Oblivion" || exit 1
    cp --no-clobber "$q/build/Oblivion" "$q/Oblivion.clear"
fi
export TMPDIR="$PWD/build-engine" PYTHONDONTWRITEBYTECODE=1
python3 -B tools/viblivion/multiview_overlay.py "$@"
ninja -C "$q/build" -j2 Oblivion
tool=$(command -v patchelf || true)
if [[ -z "$tool" ]]; then
    tools=(/nix/store/*-patchelf-0.19.3/bin/patchelf)
    test "${#tools[@]}" -eq 1
    tool=${tools[0]}
fi
"$tool" --set-interpreter /usr/lib/ld-linux-x86-64.so.2 --remove-rpath "$q/build/Oblivion"
/usr/lib/ld-linux-x86-64.so.2 --list "$q/build/Oblivion" >/dev/null
sha256sum "$q/Oblivion.clear" "$q/build/Oblivion"
if [[ "$#" -eq 1 && "$1" == --depth-count ]]; then
    test ! -L "$q/mv_base/depth-count.sha256"
    sha256sum "$q/build/Oblivion" | cut -d' ' -f1 > "$q/mv_base/depth-count.sha256"
fi
