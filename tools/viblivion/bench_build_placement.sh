#!/usr/bin/env bash
# Private shader and harness probes only. Run after the mixed tile and survey build.
set -euo pipefail
cd "$(dirname "$0")/../.."
q="$PWD/build-engine/xr31"
test ! -L build-engine && test ! -L "$q" && test -f "$q/Oblivion.pre-survey"
export TMPDIR="$PWD/build-engine" PYTHONDONTWRITEBYTECODE=1
clang++ -O2 -Wall -Wextra -Werror -std=c++17 -I"$q/fork/src/RHI/Vulkan" tools/viblivion/test_placement.cpp \
    "$q/build/CMakeFiles/RHI.dir/src/RHI/Vulkan/DxsoTranslator.cpp.o" -o "$q/test_placement"
"$q/test_placement" "$q/input/Data/Shaders/shaderpackage017.sdp"
extra=()
if [[ ${1:-} == --opaque ]]; then extra+=(--opaque); shift; fi
if [[ ${1:-} == --gradients ]]; then extra+=(--gradients); shift; fi
if [[ ${1:-} == --post-trace ]]; then extra+=(--post-trace); shift; fi
if [[ ${1:-} == --fold-clear ]]; then extra+=(--fold-clear); shift; fi
if [[ ${1:-} == --mirror-proof ]]; then extra+=(--mirror-proof); shift; fi
python3 -B tools/viblivion/vegetation_overlay.py --mixed-proof --repeat-proof --tiles "${extra[@]}"
python3 -B tools/viblivion/survey_overlay.py "$@"
ninja -C "$q/build" -j2 Oblivion
patchelf --set-interpreter /usr/lib/ld-linux-x86-64.so.2 --remove-rpath "$q/build/Oblivion"
/usr/lib/ld-linux-x86-64.so.2 --list "$q/build/Oblivion" >/dev/null
sha256sum "$q/build/Oblivion"
