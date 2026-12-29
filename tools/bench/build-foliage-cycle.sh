#!/usr/bin/env bash
# Slot-only diagnostic. Link the isolated probe before its normal archive member.
set -euo pipefail

if [[ ( $# != 2 && ( $# != 3 || "${3:-}" != --coverage ) ) || ! "${2:-}" =~ ^[a-zA-Z0-9_-]+$ ]]; then
    echo "Usage: $0 STOCK_SHADER_DIRECTORY FRESH_BUILD_NAME [--coverage]" >&2
    exit 2
fi
root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root"
build="$root/build-plugin"
out="$root/build-engine/$2"
src="$root/plugin/src"
sdk="${XWIN_ROOT:-$HOME/tools/xwin}"
entry="$build/CMakeFiles/OBNG.dir/src/Plugin.cpp.obj"
for obj in "$entry" "$build"/{plugin_entry,shadow,detour}.lib; do
    test -s "$obj" || { echo "Missing non-deployed build input $obj" >&2; exit 1; }
done
mkdir -p "$root/build-engine"
git check-ignore -q "$out/OBNG.dll" && git check-ignore -q "$out/FoliageWords.h" || {
    echo 'Only use an ignored private output directory' >&2
    exit 1
}
python3 -B tools/bench/foliage_cycle.py "$1" "$out" "${@:3}"

clang-cl --target=i686-pc-windows-msvc /nologo -TP -DNOMINMAX -DWIN32_LEAN_AND_MEAN \
    -D_CRT_SECURE_NO_WARNINGS "-I$src" "-I$root/src" "-I$root/tools/viblivion" /winsysroot "$sdk" \
    -fms-compatibility-version=19.44 /DWIN32 /D_WINDOWS /EHsc /O2 /Ob2 /DNDEBUG -std:c++20 -MT \
    /W4 /WX /permissive- /utf-8 "/Fo$out/UnroutedDrawProbe.obj" -c -- "$out/UnroutedDrawProbe.cpp"
lld-link /nologo "$entry" "$out/UnroutedDrawProbe.obj" \
    "/out:$out/OBNG.dll" "/implib:$out/OBNG.lib" /dll /version:0.0 "/winsysroot:$sdk" \
    /manifest:no /machine:X86 /INCREMENTAL:NO "$build/plugin_entry.lib" "$build/shadow.lib" \
    "$build/detour.lib" kernel32.lib user32.lib gdi32.lib winspool.lib shell32.lib ole32.lib \
    oleaut32.lib uuid.lib comdlg32.lib advapi32.lib bcrypt.lib
sha256sum "$out/OBNG.dll"
