#!/bin/bash
# xr.sh <name> [mods.sh arguments]: mods.sh with the fork's OpenXR headset ([VR] iHeadset=1) on the fork's stand-in
# OpenXR runtime (tests/vr/standin-runtime: no VR runtime, no headset; the lenses of the fork's own stand-in headset).
#   HZ=90     the runtime's pace (default 0: none, as the fork's own stand-in headset)
#   CHECK=1   the Khronos validation layer between the game and the runtime (xr-validation.txt), and the runtime
#             writes the pictures it was handed every 10 s (xr_<second>_left.png / _right.png)
# The run folder also gets RHI.log (the game's OpenXR lines) and standin-xr.log (the runtime's, with its refusals).
cd /home/nadi/Projects/OBNG || exit 2
fork="${VIBLIVION_FORK:-/home/nadi/Projects/viblivion}"; run="$HOME/.local/share/viblivion-run"; xr="$run/xr"
n="${1:?name}"; shift
"$fork/tests/vr/standin-runtime/build.sh" "$xr" > /dev/null || exit 2
rm -rf "$xr/out"; mkdir -p "$xr/out"
export XR_RUNTIME_JSON="$xr/standin-xr.json" STANDIN_XR_OUT="$xr/out" STANDIN_XR_HZ="${HZ:-0}"
if [ -n "${CHECK:-}" ]; then
	export XR_ENABLE_API_LAYERS=XR_APILAYER_LUNARG_core_validation XR_CORE_VALIDATION_EXPORT_TYPE=text
	export XR_CORE_VALIDATION_FILE_NAME="$xr/out/xr-validation.txt" STANDIN_XR_SHOT_EVERY=10
fi
VIBLIVION_BUILD="$fork/build/linux" tools/viblivion/mods.sh "$n" VR:bEnabled=1 VR:iHeadset=1 "Display:bFull Screen=1" "$@"
status=$?
out="artifacts/viblivion/$n"
for f in "$xr/out/"*.ppm; do [ -f "$f" ] && magick "$f" "$out/$(basename "${f%.ppm}").png" && rm "$f"; done
cp "$xr/out/"*.log "$xr/out/"*.txt "$out/" 2>/dev/null
exit "$status"
