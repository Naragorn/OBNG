#!/usr/bin/env bash
# Build the isolated observers. Never put either binary in an installed game.
set -euo pipefail
cd "$(dirname "$0")/../.."
q="$PWD/build-engine/xr31"
test ! -L build-engine && test ! -L "$q" && test -f "$q/Oblivion.dual"
export TMPDIR="$PWD/build-engine" PYTHONDONTWRITEBYTECODE=1
cmake -S tools/bench/frames -B "$q/grass-frames" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    --toolchain "$PWD/plugin/cmake/toolchain-linux-clang-cl.cmake" -DOBNG_FRAME_GRASS=ON
cmake --build "$q/grass-frames" --target OBNGFrames -j2
if [[ ! -e "$q/Oblivion.pre-survey" ]]; then
    test ! -e "$q/VkFront.pre-survey"
    cp "$q/build/Oblivion" "$q/Oblivion.pre-survey"
fi
python3 -B tools/viblivion/survey_overlay.py
ninja -C "$q/build" -j2 Oblivion
patchelf --set-interpreter /usr/lib/ld-linux-x86-64.so.2 --remove-rpath "$q/build/Oblivion"
/usr/lib/ld-linux-x86-64.so.2 --list "$q/build/Oblivion" >/dev/null
sha256sum "$q/grass-frames/OBNGFrames.dll" "$q/build/Oblivion"
