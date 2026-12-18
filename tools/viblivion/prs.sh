#!/bin/bash
# prs.sh <prefix>: the modded market and wild (mods.sh), one run after the other, with our branch (base), with
# upstream's pull request 113 (its switches on, then the render thread alone off), with pull request 115 (the game
# stepped at a fixed 60 Hz) and with our branch again. Each run keeps machine-load.txt for tools/foreign-load.py.
# The checkouts are the local merge branches: ../viblivion (vr-prototype), ../viblivion-pr113, ../viblivion-pr115.
cd /home/nadi/Projects/OBNG || exit 2
p=${1:?prefix}
src=/home/nadi/Projects

one() {  # one <name> <checkout> [VIBLIVION_OPT]
	local out=artifacts/viblivion/$p-$1 load
	mkdir -p "$out"
	( sleep 20; tools/machine-speed.sh
	while true; do
		printf '%s load %s | %s\n' "$(date +%H:%M:%S)" "$(cut -d' ' -f1-3 /proc/loadavg)" \
			"$(ps -eo pcpu,comm --sort=-pcpu --no-headers | head -6 | awk '{printf "%s %s; ", $1, $2}')"
		sleep 10
	done ) > "$out/machine-load.txt" 2>/dev/null &
	load=$!
	VIBLIVION_BUILD="$src/$2/build/linux" VIBLIVION_OPT="${3:-}" tools/viblivion/mods.sh "$p-$1" > "$out/run.log" 2>&1
	kill "$load" 2>/dev/null
	echo "== $1 $(git -C "$src/$2" log --format=%h -1) ${3:-}"
	grep -a "^opt " "$out/stdout.log" | tr '\n' ' '
	python3 tools/viblivion/stats.py "$out/FPSFrames.csv" 2>&1
	python3 tools/foreign-load.py "$out" 2>&1 | tail -2
}

one base viblivion
one pr113 viblivion-pr113
one pr113-nothread viblivion-pr113 RenderThread=0
one pr115 viblivion-pr115
one base2 viblivion
