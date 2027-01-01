#!/usr/bin/env bash
# Run after bench_build_fragments.sh in the isolated Linux worktree.
set -euo pipefail
cd "$(dirname "$0")/../.."
q="$PWD/build-engine/xr31"
test ! -L build-engine && test ! -L "$q" && test -f "$q/Oblivion.preport"
export TMPDIR="$PWD/build-engine" PYTHONDONTWRITEBYTECODE=1
if [[ ! -e "$q/Oblivion.fragments" ]]; then
    test ! -e "$q/fork/src/RHI/Vulkan/VegetationFlags.h"
    cp "$q/build/Oblivion" "$q/Oblivion.fragments"
fi
python3 tools/viblivion/vegetation_overlay.py "$@"
ninja -C "$q/build" -j2 Oblivion
patchelf --set-interpreter /usr/lib/ld-linux-x86-64.so.2 --remove-rpath "$q/build/Oblivion"
/usr/lib/ld-linux-x86-64.so.2 --list "$q/build/Oblivion" >/dev/null
sha256sum "$q/Oblivion.fragments" "$q/build/Oblivion"
clang++ -O2 -Wall -Wextra -std=c++17 -I"$q/fork/src/RHI/Vulkan" tools/viblivion/test_vegetation.cpp \
    "$q/build/CMakeFiles/RHI.dir/src/RHI/Vulkan/DxsoTranslator.cpp.o" -o "$q/test_vegetation"
"$q/test_vegetation" "$q/input/Data/Shaders/shaderpackage017.sdp"
for test in fog shader_pairs vegetation_bind; do
    clang++ -O2 -Wall -Wextra -Werror -std=c++17 "tools/viblivion/test_${test}.cpp" -o "$q/test_${test}"
    "$q/test_${test}"
done
clang++ -O2 -Wall -Wextra -Werror -Wno-missing-field-initializers -std=c++17 \
    -I"$q/fork/src/ThirdParty/vulkan-headers/include" tools/viblivion/test_quad_device.cpp -o "$q/test_quad_device"
"$q/test_quad_device"
