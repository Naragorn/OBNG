#!/usr/bin/env bash
# Build the private diagnostic against an existing beta 1 build. No deployment.
set -euo pipefail
cd "$(dirname "$0")/../.."
base="$PWD/artifacts/builds/release-0.2.0-beta1"
src="$base/plugin/src"
build="$base/build-plugin"
out="${1:?new absolute output directory for the private diagnostic}"
[[ $out == /* && ! -e $out ]]
[[ $# == 1 || ( $# == 2 && ( $2 == --render || $2 == --slots ) ) ]]
sdk="$HOME/tools/xwin"
exe="$HOME/.local/share/Steam/steamapps/common/Oblivion/Oblivion.exe"
verify() {
    [[ $(sha256sum "$1" | cut -d' ' -f1) == "$2" ]] || { echo "Unexpected input: $1" >&2; exit 1; }
}
verify "$build/OBNG.dll" 18666e95315c52bd0939115b9234fbcedf33480adb2aa888b9e4053610c6be08
verify "$src/StepHooks.cpp" ac616181840669350b7cfb34623cf9e7a337160eaa4e199b7f759790378d2cc7
[[ $(md5sum "$exe" | cut -d' ' -f1) == 12ce4840e11c64820943925f932d488f ]]
mkdir -p "$out/census" "$out/timed"
sed -e '/^void __fastcall Step/i #include "CombatCensus.inc"' \
    -e '/reinterpret_cast<StepFn>(kUpdateStep)(main);/a\    RecordCrowd();' \
    -e '/^bool Patch(LogFn log) {/a\    censusLog = log;' "$src/StepHooks.cpp" > "$out/StepHooks.cpp"
sources=(StepHooks)
headers=()
if [[ $# == 2 ]]; then
    flags=()
    if [[ $2 == --slots ]]; then
        flags+=(--slots)
        sources+=(FastVolatilePack)
    fi
    python3 -B tools/viblivion/render_probe.py "$out" --classic-source "$src" "${flags[@]}"
    sources+=(TimedCalls OcclusionCull AlphaGeometryIndex DrawInstancing RouteStereoDraw)
    headers+=("/FI$PWD/tools/viblivion/RenderPacks.h")
fi
objects=()
for unit in "${sources[@]}"; do
  objects+=("$out/$unit.obj")
  clang-cl --target=i686-pc-windows-msvc /nologo -TP -DNOMINMAX -DWIN32_LEAN_AND_MEAN \
  -D_CRT_SECURE_NO_WARNINGS "-I$src" "-I$base/src" "-I$PWD/tools/viblivion" /winsysroot "$sdk" \
  -fms-compatibility-version=19.44 /DWIN32 /D_WINDOWS /EHsc /O2 /Ob2 /DNDEBUG -std:c++20 -MT \
  /W4 /WX /permissive- /utf-8 "${headers[@]}" "/Fo$out/$unit.obj" -c -- "$out/$unit.cpp"
done
lld-link /nologo "$build/CMakeFiles/OBNG.dir/src/Plugin.cpp.obj" "${objects[@]}" \
  "/out:$out/census/OBNG.dll" "/implib:$out/OBNG.lib" /dll /version:0.0 "/winsysroot:$sdk" \
  /manifest:no /machine:X86 /INCREMENTAL:NO "$build/plugin_entry.lib" "$build/shadow.lib" \
  "$build/detour.lib" kernel32.lib user32.lib gdi32.lib winspool.lib shell32.lib ole32.lib \
  oleaut32.lib uuid.lib comdlg32.lib advapi32.lib
unzip -p "$base/dist/OBNG-0.2.0-beta1.zip" OBSE/Plugins/OBNG.ini > "$out/census/OBNG.ini"
cp "$out/census/OBNG.dll" "$out/timed/"
{
    sed -e 's/^SummaryEverySeconds=.*/SummaryEverySeconds=2/' -e 's/^SummaryTimer=.*/SummaryTimer=1/' "$out/census/OBNG.ini"
    printf '\n[Timed]\nSpikeName=step\nSpikeMs=1\nSpikeLines=1000\nSpikeLeastPercent=0\n'
    python3 tools/re/timed-spec.py "$exe" 0040D800=step 0040D4D0=swap 00678510=process 00677EC0=high \
      006245B0=combat 006411E0=detect 00440400=anim 00471F20=skeleton 004402F0=scripts 00898B70=havok \
      006AE860=sound 0067ACA0=effects 004424D0=cellanim 0070C0B0=draw 00683420=path 00471C00=move \
      0040C830=world 0070DFB0=cull 007AE070=finish 00769340=present
} > "$out/timed/OBNG.ini"
grep -q '^F20=' "$out/timed/OBNG.ini"
sha256sum "$out"/{census,timed}/OBNG.*
