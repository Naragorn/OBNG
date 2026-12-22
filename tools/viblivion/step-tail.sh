#!/usr/bin/env bash
# Relink a plugin build with the combat census. Nothing is deployed.
#   step-tail.sh <new output directory> <plugin build directory>            timers of every step, for step_tail.py
#   step-tail.sh <new output directory> <plugin build directory> --census   the player INI as it is, for package_ab.py
# The sources, the engine headers and the player INI are those the build directory was configured with.
set -euo pipefail
cd "$(dirname "$0")/../.."
out="${1:?new absolute private output directory}"
build="${2:?absolute path to the plugin build directory}"
census="${3:-}"
[[ -z "$census" || "$census" == --census ]]
[[ "$out" == /* && "$build" == /* && ! -e "$out" ]]
sdk="$HOME/tools/xwin"
plugin="$(sed -n 's/^CMAKE_HOME_DIRECTORY:INTERNAL=//p' "$build/CMakeCache.txt")"
src="$plugin/src"
exe="$HOME/.local/share/Steam/steamapps/common/Oblivion/Oblivion.exe"
# A release's build directory stays as it was shipped. Only this checkout's own build is brought up to date.
if [[ $(realpath "$plugin") == "$PWD/plugin" ]]; then cmake --build "$build" --target OBNG; fi
mkdir -p "$out"
sed -e '/^void __fastcall Step/i #include "CombatCensus.inc"' \
    -e '/reinterpret_cast<StepFn>(kUpdateStep)(main);/a\    RecordCrowd();' \
    -e '/^bool Patch(LogFn log) {/a\    censusLog = log;' "$src/StepHooks.cpp" > "$out/StepHooks.cpp"
grep -q 'RecordCrowd();$' "$out/StepHooks.cpp"
clang-cl --target=i686-pc-windows-msvc /nologo -TP -DNOMINMAX -DWIN32_LEAN_AND_MEAN \
    -D_CRT_SECURE_NO_WARNINGS "-I$src" "-I$plugin/../src" "-I$PWD/tools/viblivion" /winsysroot "$sdk" \
    -fms-compatibility-version=19.44 /DWIN32 /D_WINDOWS /EHsc /O2 /Ob2 /DNDEBUG -std:c++20 -MT \
    /W4 /WX /permissive- /utf-8 "/Fo$out/StepHooks.obj" -c -- "$out/StepHooks.cpp"
lld-link /nologo "$build/CMakeFiles/OBNG.dir/src/Plugin.cpp.obj" "$out/StepHooks.obj" \
    "/out:$out/OBNG.dll" "/implib:$out/OBNG.lib" /dll /version:0.0 "/winsysroot:$sdk" \
    /manifest:no /machine:X86 /INCREMENTAL:NO "$build/plugin_entry.lib" "$build/shadow.lib" \
    "$build/detour.lib" kernel32.lib user32.lib gdi32.lib winspool.lib shell32.lib ole32.lib \
    oleaut32.lib uuid.lib comdlg32.lib advapi32.lib
if [[ -n "$census" ]]; then
    tr -d '\r' < "$plugin/OBNG-player.ini" > "$out/OBNG.ini"
    sha256sum "$out"/OBNG.{dll,ini}
    exit
fi
{
    sed -e 's/^SummaryEverySeconds=.*/SummaryEverySeconds=2/' -e 's/^SummaryTimer=.*/SummaryTimer=1/' "$plugin/OBNG-player.ini"
    printf '\n[Timed]\nSpikeName=step\nSpikeMs=1\nSpikeLines=1000\nSpikeLeastPercent=0\n'
    python3 tools/re/timed-spec.py "$exe" 0040D800=step 0040D4D0=swap 00678510=process 00677EC0=high \
        006245B0=combat 006411E0=detect 00440400=anim 00471F20=skeleton 004402F0=scripts 006AE860=sound \
        0067ACA0=effects 004424D0=cellanim 0070C0B0=draw 00471C00=move 00769340=present
} > "$out/OBNG.ini"
grep -q '^SummaryTimer=1' "$out/OBNG.ini"
sha256sum "$out"/OBNG.{dll,ini}
