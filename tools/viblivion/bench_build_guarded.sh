#!/usr/bin/env bash
# Build the harness-only follow-up after the reference series. Retain the
# exact original executable. Never run this concurrently with a measurement.
set -euo pipefail
cd "$(dirname "$0")/../.."
q="$PWD/build-engine/xr31"
tools="$PWD/tools/viblivion"
test ! -L build-engine && test ! -L "$q" && test -f "$q/build/Oblivion"
export TMPDIR="$PWD/build-engine" PYTHONDONTWRITEBYTECODE=1
clang++ -O2 -Wall -Wextra -std=c++17 -I "$q/fork/src/ThirdParty/vulkan-headers/include" \
    "$tools/test_vk_harness.cpp" -o "$q/test_vk_harness"
"$q/test_vk_harness"
if [[ ! -e "$q/Oblivion.reference" ]]; then
    python3 "$tools/guarded_overlay.py"
    cp "$q/build/Oblivion" "$q/Oblivion.reference"
fi
cmp "$tools/VkHarnessGuard.h" "$q/fork/src/RHI/Vulkan/VkHarnessGuard.h"
ninja -C "$q/build" -j4 Oblivion
patchelf --set-interpreter /usr/lib/ld-linux-x86-64.so.2 --remove-rpath "$q/build/Oblivion"
/usr/lib/ld-linux-x86-64.so.2 --list "$q/build/Oblivion" >/dev/null
sha256sum "$q/Oblivion.reference" "$q/build/Oblivion"
