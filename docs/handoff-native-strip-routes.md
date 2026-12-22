# Handoff: native strip routes

**Branch:** `codex/obng-native-caches`
**Commits:** `fb1a72c` (implementation), `6310ff3` (benchmark findings)

## Decision

Keep `EnableChildIndex=2`. For the tested Better Cities profile, use
`HavokStripCache=0` and `StripJoin=0` by default. Both strip routes remain
available as switches. Their offline speedups did not turn into a repeatable
in-game FPS gain.

## Evidence

The two optimized routes averaged 89.85 FPS in Anvil and 86.90 in the Market
District in VR. Child index alone averaged 89.60 and 89.00 FPS. Monitor results
varied with background load. Two old combined-route VR Market runs were 80.4
and 89.8 FPS. The cause of the slow run is not isolated. A later new combined
run was 84.5 FPS and had 89 late beats. See
[`knowledge/asset-optimizer.md`](../knowledge/asset-optimizer.md#isolating-havokstripcache-and-stripjoin)
for per-run timings and caveats.

Havok's shadow comparison recorded 1,956,409 lookups with zero differences.
StripJoin checked two meshes with zero errors and reduced their combined
output from 1,080 to 1,040 indices. The native test/build checks passed, as did
ASan and UBSan. No game installation was changed. Original DLL, INI, EXE and
Better Cities archive hashes matched their saved values.

## Open point

The Market District stutter remains unexplained. CPU load and game update time
rose during slow runs, but the measurements do not identify whether the cause
is system contention, game state or an interaction between routes. Investigate
only with comparable exclusive runs and keep the original settings and
captures for reference.
