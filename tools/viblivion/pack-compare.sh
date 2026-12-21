#!/usr/bin/env bash
# Relink two objects against a fresh build of the current plugin. No deployment.
set -euo pipefail
cd "$(dirname "$0")/../.."
out="${1:?new absolute private output directory}"
build="${2:?absolute path to the plugin build directory}"
[[ "$out" == /* && "$build" == /* && ! -e "$out" ]]
sdk="$HOME/tools/xwin"
src="$PWD/plugin/src"
testdir="$PWD/tools/viblivion"
[[ $(realpath "$src/..") == "$(sed -n 's/^CMAKE_HOME_DIRECTORY:INTERNAL=//p' "$build/CMakeCache.txt")" ]]
cmake --build "$build" --target OBNG
mkdir -p "$out"
sed -e '/^namespace obng::plugin {/a void PackCompareStep();' \
    -e '/^void __fastcall Step/i #include "CombatCensus.inc"' \
    -e '/reinterpret_cast<StepFn>(kUpdateStep)(main);/a\    RecordCrowd(); PackCompareStep();' \
    -e '/^bool Patch(LogFn log) {/a\    censusLog = log;' "$src/StepHooks.cpp" > "$out/StepHooks.cpp"
# The reference can overwrite a stream. Discard its old layout on a full pack.
sed '/kept.declaration = packed;/a\        if (!g_layouts) kept.head.buffer = 0;' \
    "$src/FastVolatilePack.cpp" > "$out/FastVolatilePack.cpp"
printf '\n#include "PackCompare.inc"\n' >> "$out/FastVolatilePack.cpp"
grep -q 'if (!g_layouts) kept.head.buffer = 0' "$out/FastVolatilePack.cpp"
grep -q 'RecordCrowd(); PackCompareStep();' "$out/StepHooks.cpp"
for unit in StepHooks FastVolatilePack; do
    clang-cl --target=i686-pc-windows-msvc /nologo -TP -DNOMINMAX -DWIN32_LEAN_AND_MEAN \
        -D_CRT_SECURE_NO_WARNINGS "-I$src" "-I$PWD/src" "-I$testdir" /winsysroot "$sdk" \
        -fms-compatibility-version=19.44 /DWIN32 /D_WINDOWS /EHsc /O2 /Ob2 /DNDEBUG -std:c++20 -MT \
        /W4 /WX /permissive- /utf-8 "/Fo$out/$unit.obj" -c -- "$out/$unit.cpp"
done
lld-link /nologo "$build/CMakeFiles/OBNG.dir/src/Plugin.cpp.obj" "$out/StepHooks.obj" "$out/FastVolatilePack.obj" \
    "/out:$out/OBNG.dll" "/implib:$out/OBNG.lib" /dll /version:0.0 "/winsysroot:$sdk" \
    /manifest:no /machine:X86 /INCREMENTAL:NO "$build/plugin_entry.lib" "$build/shadow.lib" \
    "$build/detour.lib" kernel32.lib user32.lib gdi32.lib winspool.lib shell32.lib ole32.lib \
    oleaut32.lib uuid.lib comdlg32.lib advapi32.lib
sed 's/^VolatilePack=1$/VolatilePack=2/' plugin/OBNG-player.ini > "$out/OBNG.ini"
grep -q '^VolatilePack=2$' "$out/OBNG.ini"
grep -q '^SummaryTimer=0$' "$out/OBNG.ini"
sha256sum "$out"/OBNG.{dll,ini}
