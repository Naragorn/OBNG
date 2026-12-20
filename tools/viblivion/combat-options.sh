#!/usr/bin/env bash
# Build slot-local overrides. Never edit the player's load order or plugin INIs.
classic_options() {
    local -n options=$1
    local mode=$2 plugins=$3 official=$4 line section selected=''
    case "$mode" in
        classic-player) return 0 ;;
        classic-walkers|classic-no-walkers) selected='OblivionWalkers.esp' ;;
        classic-moo|classic-no-moo) selected="Maskar's Oblivion Overhaul.esp" ;;
        classic) ;;
        *) return 2 ;;
    esac
    local -A present=() keep=()
    local -a entries=()
    while IFS= read -r line || [[ -n "$line" ]]; do
        line=${line%$'\r'}
        [[ -z "$line" || "$line" == '#'* ]] && continue
        present[${line,,}]=1
        entries+=("$line")
    done < "$plugins"
    while IFS= read -r line || [[ -n "$line" ]]; do
        line=${line%$'\r'}
        [[ -z "$line" || "$line" == '#'* ]] && continue
        [[ ${present[${line,,}]:-} ]] || { echo "Missing $line" >&2; return 2; }
        keep[${line,,}]=1
    done < "$official"
    if [[ -n "$selected" && ! ${present[${selected,,}]:-} ]]; then
        echo "Missing $selected" >&2
        return 2
    fi
    for line in "${entries[@]}"; do
        if [[ "$mode" == classic-no-* ]]; then
            [[ ${line,,} == "${selected,,}" ]] || continue
        elif [[ ${keep[${line,,}]:-} || ${line,,} == "${selected,,}" ]]; then
            continue
        fi
        options+=(--plugin-off "$line")
    done
    [[ "$mode" == classic-walkers || "$mode" == classic-no-moo ]] && return 0
    for section in Rise Replace Horde Guards Safeguard; do
        options+=(--plugin-set "OblivionWalkers.ini:$section:Enabled=0")
    done
}
