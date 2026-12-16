#!/usr/bin/env bash
# Runs a command with another plugin list in the Linux game (Plugins.txt), and puts the player's back afterwards.
#   tools/with-plugin-list.sh <file with one plugin a line> -- command [args...]
set -uo pipefail
list="${1:?list}"; [[ "${2:-}" == -- && -f "$list" ]] || { echo "usage: $0 <list> -- command ..." >&2; exit 2; }
shift 2
"$(dirname "$0")/game-running.sh" 2>/dev/null && { echo "Oblivion is running - Plugins.txt not touched" >&2; exit 3; }
plugins="$HOME/.local/share/Steam/steamapps/compatdata/22330/pfx/drive_c/users/steamuser/AppData/Local/Oblivion/Plugins.txt"
kept="$plugins.obng-list-backup"
[[ -e "$kept" ]] && { echo "$kept exists - an earlier run did not finish; put it back first" >&2; exit 2; }
cp -p "$plugins" "$kept" || exit 2
trap 'cp -p "$kept" "$plugins" && rm -f "$kept" && echo "Plugins.txt restored"' EXIT
cp "$list" "$plugins"
"$@"
