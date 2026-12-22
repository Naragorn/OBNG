#!/usr/bin/env bash
# Private build that alternates [Route] LightListIndex with the game's walk inside one fight, for light_compare.py.
#   light-compare.sh <new output directory> <this checkout's plugin build directory>      Nothing is deployed.
set -euo pipefail
cd "$(dirname "$0")/../.."
out="${1:?new absolute private output directory}"
build="${2:?absolute path to the plugin build directory}"
bash tools/viblivion/step-tail.sh "$out" "$build" --census
sdk="$HOME/tools/xwin"
src="$PWD/plugin/src"
sed -i -e '/^namespace obng::plugin {/a void LightCompareStep();' -e 's/RecordCrowd();$/RecordCrowd(); LightCompareStep();/' "$out/StepHooks.cpp"
sed -e '/^li::Mode g_mode = /a bool g_walkArm = false;' \
    -e 's/if (g_mode == li::Mode::Route) {$/if (g_mode == li::Mode::Route \&\& !g_walkArm) {/' \
    -e 's/if (found.byIndex) {$/if (found.byIndex \&\& !g_walkArm) {/' \
    "$src/LightListIndex.cpp" > "$out/LightListIndex.cpp"
printf '\n#include "LightCompare.inc"\n' >> "$out/LightListIndex.cpp"
grep -q 'RecordCrowd(); LightCompareStep();' "$out/StepHooks.cpp"
grep -q 'Route && !g_walkArm' "$out/LightListIndex.cpp"
grep -q 'byIndex && !g_walkArm' "$out/LightListIndex.cpp"
for unit in StepHooks LightListIndex; do
    clang-cl --target=i686-pc-windows-msvc /nologo -TP -DNOMINMAX -DWIN32_LEAN_AND_MEAN \
        -D_CRT_SECURE_NO_WARNINGS "-I$src" "-I$PWD/src" "-I$PWD/tools/viblivion" /winsysroot "$sdk" \
        -fms-compatibility-version=19.44 /DWIN32 /D_WINDOWS /EHsc /O2 /Ob2 /DNDEBUG -std:c++20 -MT \
        /W4 /WX /permissive- /utf-8 "/Fo$out/$unit.obj" -c -- "$out/$unit.cpp"
done
lld-link /nologo "$build/CMakeFiles/OBNG.dir/src/Plugin.cpp.obj" "$out/StepHooks.obj" "$out/LightListIndex.obj" \
    "/out:$out/OBNG.dll" "/implib:$out/OBNG.lib" /dll /version:0.0 "/winsysroot:$sdk" \
    /manifest:no /machine:X86 /INCREMENTAL:NO "$build/plugin_entry.lib" "$build/shadow.lib" \
    "$build/detour.lib" kernel32.lib user32.lib gdi32.lib winspool.lib shell32.lib ole32.lib \
    oleaut32.lib uuid.lib comdlg32.lib advapi32.lib bcrypt.lib
grep -q '^LightListIndex=' "$out/OBNG.ini" || sed -i 's/^\[Route\]$/[Route]\nLightListIndex=1/' "$out/OBNG.ini"
sed -i 's/^LightListIndex=.*/LightListIndex=1/' "$out/OBNG.ini"
grep -n '^LightListIndex=1' "$out/OBNG.ini"
sha256sum "$out"/OBNG.{dll,ini}
