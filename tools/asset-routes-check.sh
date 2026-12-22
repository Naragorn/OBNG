#!/usr/bin/env bash
# The outstanding game check of [Route] DeletedReferences and CompressTextures, in slots of their own:
#   0 1 2  DeletedReferences off, counting, on, the same places   3  CompressTextures on, the same crystals twice
# Usage: tools/asset-routes-check.sh <empty output folder> [0 1 2 3]     About 4 minutes; no timing is measured.
#        tools/asset-routes-check.sh --ini-only <folder> [...]           Only writes the INIs, starts no game.
# Needs a build (tools/build-plugin.sh --no-deploy), Steam running, and the other sessions' consent.
set -euo pipefail
only=0; [ "${1:-}" = --ini-only ] && { only=1; shift; }
W=$(cd "$(dirname "$0")/.." && pwd); mkdir -p "$1"; O=$(cd "$1" && pwd); shift
OBVR=${OBVR:-$HOME/Projects/OBVR}; modes=("$@"); [ $# -gt 0 ] || modes=(0 1 2 3)

prepare() {
	local d=$1 c=0; [ "$1" = 3 ] && d=0 && c=1
	mkdir -p "$O/$1"
	python3 "$W/tools/as-played-ini.py" "$O/$1/OBNG.ini" Route.AssetOptimizer=1 Route.DeletedReferences=$d \
		Route.CompressTextures=$c Log.SummaryTimer=1 Log.SummaryEverySeconds=10
}

run() {
	local scenario=$W/tools/hand-scripts/obng-deleted-references.txt
	[ "$1" = 3 ] && scenario=$W/tools/hand-scripts/obng-compress-textures.txt
	cp "$W/build-plugin/OBNG.dll" "$O/$1/"
	sleep $(($1 * 3))
	cd "$OBVR" && nice -n 5 python3 tools/hand-script-run.py --headless --no-steamvr --parallel --hz 90 \
		--plugin "$O/$1/OBNG.dll" --plugin "$O/$1/OBNG.ini" "$scenario" >"$O/$1/run.txt" 2>&1
}

for m in "${modes[@]}"; do prepare "$m"; done
[ $only = 1 ] && exit 0
for m in "${modes[@]}"; do run "$m" & done
wait
for m in "${modes[@]}"; do
	folder=$(sed -n 's/^Run: //p' "$O/$m/run.txt")
	echo "== $m: $(grep -m1 '^# ' "$O/$m/run.txt" || echo 'no verdict, see run.txt') $folder"
	[ -z "$folder" ] || grep -E 'DeletedReferences|CompressTextures' "$folder/plugin-logs/OBNG.log" | tail -9 || true
done
