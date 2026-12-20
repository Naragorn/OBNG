#!/usr/bin/env bash
# Run from Linux. Classic uses OBNG.dll and OBNG.ini in artifacts/combat/.
# classic-player retains the slot's load order and Walkers settings.
# Native uses the fork's current Linux build or VIBLIVION_EXE. Neither deploys.
set -euo pipefail
cd "$(dirname "$0")/../.."
engine=${1:?classic, classic-player or native}
mode=${2:?default, stress or idle}
[[ "$engine" == classic || "$engine" == classic-player || "$engine" == native ]] || exit 2
overrides=()
if [[ -n ${DETECTION_CACHE:-} ]]; then
    [[ $engine == native && $DETECTION_CACHE =~ ^[012]$ ]] || exit 2
    overrides+=("General:iDetectionCache=$DETECTION_CACHE")
fi
if [[ -n ${PERIODIC_ALLIES:-} ]]; then
    [[ $engine == native && $PERIODIC_ALLIES =~ ^[01234]$ ]] || exit 2
    overrides+=("General:iPeriodicAllies=$PERIODIC_ALLIES")
fi
if [[ -n ${COMBAT_RHI_WORKERS:-} ]]; then
    [[ $engine == native && $COMBAT_RHI_WORKERS =~ ^[01]$ ]] || exit 2
    overrides+=("Display:iRHIWorkerThreads=$COMBAT_RHI_WORKERS")
fi
plan=$(python3 -B tools/viblivion/combat.py "${engine%-player}" "$mode")
pair=${COMBAT_PLUGIN_DIR:-"$PWD/artifacts/combat"}
if [[ ${3:-} == --plan ]]; then
    if ((${#overrides[@]})); then printf '%s\n' "${overrides[@]}" >&2; fi
    if [[ "$engine" != native ]]; then printf '%s\n' "$pair/OBNG.dll" "$pair/OBNG.ini" >&2; fi
    printf '%s\n' "$plan"
    exit
fi
[[ $# == 2 ]] || exit 2
name="combat-road-$mode-$(date +%Y%m%d-%H%M%S)"
if [[ "$engine" == classic-player ]]; then name="$name-player"; fi
list="$PWD/tools/viblivion/official-plugins.txt"
slots="$HOME/.local/share/obvr-harness"
export SAVE=OBVRHarnessTall
mkdir -p "$slots"

run_native() {
    # Use the same exclusive locks as the OBVR harness.
    exec 8>>"$slots/exclusive-gate.lock"
    flock -w 1800 8
    exec 9>>"$slots/runs.lock"
    flock -w 1800 9
    if tools/game-running.sh || pgrep -x Oblivion; then echo "Game already running" >&2; exit 3; fi
    export VIBLIVION_PLUGINS="$list"
    local shots
    shots=$(python3 -B tools/viblivion/combat.py shots "$mode")
    powerprofilesctl launch -p performance -- tools/viblivion-run.sh "$name" 144 "$plan" \
        General:bDisplayMissingContentDialogue=0 General:bProfilePhases=1 General:iHarnessShotMethod=1 \
        "General:sHarnessShots=$shots" Audio:bSoundEnabled=0 "${overrides[@]}"
    local result="artifacts/viblivion/$name" capture="$HOME/.local/share/viblivion-run/bin/perf.data"
    if [[ ! -s "$result/Harness.log" || ! -s "$result/FPSFrames.csv" || ! -s "$result/stdout.log" ]]; then
        echo "Missing native capture, check $result/stdout.log" >&2
        return 1
    fi
    if grep -Fq VK_ERROR_DEVICE_LOST "$result/stdout.log"; then
        echo "Discarding capture after Vulkan device loss in $result" >&2
        return 1
    fi
    if [[ -n ${PERF:-} ]]; then
        [[ -s "$capture" ]] || { echo "Empty recording in $capture" >&2; return 1; }
        cp "$capture" "$result/"
    fi
}

official_only() {
    local plugins line section
    local -n options=$1
    plugins="$HOME/.local/share/Steam/steamapps/compatdata/22330/pfx/drive_c/users/steamuser/AppData/Local/Oblivion/Plugins.txt"
    while IFS= read -r line || [[ -n "$line" ]]; do
        line=${line%$'\r'}
        [[ -z "$line" || "$line" == '#'* ]] && continue
        grep -Fxiq -- "$line" <(tr -d '\r' < "$list") || options+=(--plugin-off "$line")
    done < "$plugins"
    while IFS= read -r line || [[ -n "$line" ]]; do
        line=${line%$'\r'}
        grep -Fxiq -- "$line" <(tr -d '\r' < "$plugins") || { echo "Missing $line" >&2; exit 2; }
    done < "$list"
    for section in Rise Replace Horde Guards Safeguard; do
        options+=(--plugin-set "OblivionWalkers.ini:$section:Enabled=0")
    done
}

run_classic() {
    local d="$PWD/artifacts/combat" m out rc=0 val played
    local -a opts=() settings
    [[ -f "$pair/OBNG.dll" && -f "$pair/OBNG.ini" ]] || { echo "Missing Classic build in $pair" >&2; exit 2; }
    if [[ "$engine" == classic ]]; then official_only opts; fi
    printf '%s\n' "$plan" > "$d/$name.txt"
    m="$HOME/.cache/obng-mangohud/$name"
    mkdir -p "$HOME/.cache/obng-mangohud"
    mkdir "$m"
    played=$(python3 tools/as-played-game-ini.py)
    read -r -a settings <<< "$played"
    for val in "${settings[@]}" Display:bDoSpecularPass=1 Display:iPresentInterval=0 \
        'Display:iSize W=2560' 'Display:iSize H=1440' Audio:bSoundEnabled=0 General:bDisplayMissingContentDialogue=0; do
        opts+=(--game-ini "$val")
    done
    powerprofilesctl launch -p performance -- python3 ../OBVR/tools/hand-script-run.py "$d/$name.txt" \
        --artifact-root "$d" --parallel --headless --exclusive --no-steamvr --save "$SAVE" --run-timeout 320 \
        --plugin "$pair/OBNG.dll" --plugin "$pair/OBNG.ini" "${opts[@]}" --env MANGOHUD=1 \
        --env "MANGOHUD_CONFIG=cpu_stats=0,gpu_stats=0,frame_timing=0,font_size=20,autostart_log=5,log_duration=900,log_interval=0,output_folder=$m" \
        > "$d/$name.log" 2>&1 || rc=$?
    # Preserve the measurements even if OBVR rejects a flat run for missing eye textures.
    local -a runs=("$d/$name"/*/)
    out=${runs[0]}
    if [[ -d "$out" ]]; then
        cp -R "$m" "${out}mangohud"
        python3 -c 'import time; print(time.time()-time.monotonic())' > "${out}clock.txt"
        local -a logs=("$m"/Oblivion_*[0-9].csv)
        if [[ ${#logs[@]} == 1 && -f "${logs[0]}" ]]; then
            date -d "$(stat -c %w "${logs[0]}")" +%s.%N > "${out}mangohud-start.txt"
        fi
    fi
    echo "$d/$name.log (status $rc)"
    return "$rc"
}

echo "$name"
if [[ "$engine" == native ]]; then run_native; else run_classic; fi
