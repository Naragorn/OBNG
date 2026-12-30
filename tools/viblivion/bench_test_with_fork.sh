#!/usr/bin/env bash
# Give legacy sibling-relative tests their reviewed source tree privately.
# Does not require a separate working copy outside this worktree.
set -euo pipefail
cd "$(dirname "$0")/../.."
test ! -L build-engine && test -d build-engine/native30/source.git
export TMPDIR="$PWD/build-engine" PYTHONDONTWRITEBYTECODE=1
stage=$(mktemp -d "$TMPDIR/paired-tests.XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
mkdir -p "$stage/OBNG/tools" "$stage/viblivion"
cp -R tools/viblivion "$stage/OBNG/tools/"
for dependency in bench release re viblivion-run.sh; do
    ln -s "$PWD/tools/$dependency" "$stage/OBNG/tools/$dependency"
done
ln -s "$PWD/plugin" "$stage/OBNG/plugin"
rev=$(cd tools/viblivion && python3 -B -c 'from combat_probe import REVISION; print(REVISION)')
git -C build-engine/native30/source.git archive "$rev" src | tar -x -C "$stage/viblivion"
python3 -B -m unittest discover -s "$stage/OBNG/tools/viblivion"
