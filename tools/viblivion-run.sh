#!/usr/bin/env bash
# Runs the local build of Viblivion (../viblivion, build/linux/Oblivion) by itself for a measurement against the flat
# game: its own INI, saves and plugin list under ~/.local/share/viblivion-run, the game's Data read only, no network,
# nothing else of the home folder visible (bubblewrap), in gamescope's headless backend at 2560x1440.
#
#   python3 tools/run-with-windows-mods.py -- tools/viblivion-run.sh <name> <seconds in the world> <console lines> [Section:Key=Value ...]
#
# The console lines are Viblivion's own harness format, "seconds:command;seconds:command" from the arrival in the world.
# The run goes to artifacts/viblivion/<name>/: Harness.log, FPSFrames.csv (every frame), FPSUnlock.log, the pictures.
set -uo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
name="${1:?name}"; seconds="${2:?seconds}"; console="${3:?console lines}"; shift 3
save="${SAVE:-OBVRHarnessMOO}"
build="$(realpath "$root/../viblivion")/build/linux"
game="$HOME/.local/share/Steam/steamapps/common/Oblivion"
prefix="$HOME/.local/share/Steam/steamapps/compatdata/22330/pfx/drive_c/users/steamuser"
saves="${OBNG_SAVES:-/run/media/nadi/Programs/Users/Nadi/Documents/My Games/Oblivion/Saves}"
run="$HOME/.local/share/viblivion-run"
out="$root/artifacts/viblivion/$name"
rm -rf "$run/bin"; mkdir -p "$run/bin" "$run/home" "$run/user/Local/Oblivion" "$run/user/My Games/Oblivion/Saves" "$out"
cp "${VIBLIVION_EXE:-$build/Oblivion}" "$run/bin/Oblivion"
cp -r "$build/VkShaders" "$build/Glyphs" "$run/bin/"
cp "$game/Oblivion_default.ini" "$run/bin/"
ln -s "$game/Data" "$run/bin/Data"
cp "$prefix/AppData/Local/Oblivion/Plugins.txt" "$run/user/Local/Oblivion/"
rm -f "$run/user/My Games/Oblivion/Saves/"*
cp "$saves/$save.ess" "$run/user/My Games/Oblivion/Saves/"  # not the .obse: its arrays and strings belong to plugins this engine does not load
ini="$run/user/My Games/Oblivion/Oblivion.ini"
cp "$prefix/Documents/My Games/Oblivion/Oblivion.ini" "$ini"
python3 -I - "$ini" "$save" "$seconds" "$console" "$@" $(python3 "$root/tools/as-played-game-ini.py") <<'PY'
import sys
path, save, seconds, console, *more = sys.argv[1:]
keys = [("General", "SIntroSequence", ""), ("General", "SMainMenuMovieIntro", ""), ("General", "sHarnessLoadSave", save),
        ("General", "fHarnessQuitAfter", seconds), ("General", "bHarnessAlwaysActive", "1"), ("General", "bFPSLog", "1"),
        ("General", "bFPSLogFrames", "1"), ("General", "bHarnessGodMode", "1"), ("General", "sHarnessConsole", console),
        ("General", "bHarnessConsoleLog", "1"), ("Display", "bFull Screen", "0"), ("Display", "iSize W", "2560"),
        ("Display", "iSize H", "1440"), ("Display", "iPresentInterval", "0"), ("Display", "iMaxFPS", "0"),
        ("Display", "bNativeResolution", "0"), ("Display", "bDoSpecularPass", "1")]
keys += [(s, *rest.split("=", 1)) for s, rest in (m.split(":", 1) for m in more)]
lines = open(path, "rb").read().decode("latin-1").replace("\r\n", "\n").split("\n")
for section, key, value in keys:
    inside = at = None
    for i, line in enumerate(lines):
        if line.strip().startswith("["):
            inside = line.strip().lower() == f"[{section.lower()}]"
            at = i if inside else at
        elif inside and line.split("=", 1)[0].strip().lower() == key.lower():
            lines[i] = f"{key}={value}"
            break
    else:
        lines.insert(at + 1, f"{key}={value}") if at is not None else lines.extend([f"[{section}]", f"{key}={value}"])
open(path, "wb").write("\r\n".join(lines).encode("latin-1"))
PY
cd "$run/bin" || exit 2
timeout "${LIMIT:-$((seconds + 240))}" gamescope --backend headless -W 2560 -H 1440 -w 2560 -h 1440 -r 1000 -- \
	bwrap --ro-bind / / --dev-bind /dev /dev --proc /proc --bind /tmp /tmp --tmpfs "$HOME" --ro-bind "$game" "$game" \
	--bind "$run" "$run" --unshare-net --die-with-parent --chdir "$run/bin" --setenv HOME "$run/home" \
	--setenv XDG_DATA_HOME "$run/home/.local/share" --setenv VIBLIVION_USER_DIR "$run/user" ./Oblivion > "$out/stdout.log" 2>&1
status=$?
for f in Harness.log FPSFrames.csv FPSUnlock.log FPSSections.csv Warnings.txt crash.log; do [[ -f "$f" ]] && cp "$f" "$out/"; done
find "$run/bin" "$run/user" -maxdepth 4 \( -iname '*.bmp' -o -iname '*.png' \) -newer "$ini" -exec cp {} "$out/" \;
cp "$ini" "$out/Oblivion.ini"
echo "viblivion: $name exit $status, $(ls "$out" | tr '\n' ' ')"
exit "$status"
